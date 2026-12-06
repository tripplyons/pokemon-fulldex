#include "web_companion.h"
#include "net_http.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET Sock;
static const Sock kBad = INVALID_SOCKET;
static void CloseSock(Sock s) { closesocket(s); }
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
typedef int Sock;
static const Sock kBad = -1;
static void CloseSock(Sock s) { close(s); }
#endif

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "thirdparty/stb_image_write.h"

namespace WebCompanion
{
namespace
{
std::mutex g_mutex;
std::string g_json = "{}";
std::map<std::string, std::vector<uint8_t>> g_files;
std::thread g_thread;
std::atomic<bool> g_stop{ false }, g_on{ false };
std::atomic<unsigned> g_answered{ 0 };
Sock g_listen = kBad;
int g_port = 0;

const char* const kPage = R"WEBPAGE(<!DOCTYPE html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>FullDex</title>
<style>
:root{--bg:#0f141c;--card:#1a2230;--line:#2a3446;--text:#eef2f7;--dim:#93a1b5;--accent:#f0b43c}
*{box-sizing:border-box}html,body{overflow-x:hidden}body{margin:0;background:var(--bg);color:var(--text);font:15px/1.4 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif}
header{padding:16px 16px 8px}h1{margin:0;font-size:22px}.sub{color:var(--dim);font-size:13px;margin-top:2px}
.chips{display:flex;flex-wrap:wrap;gap:8px;padding:4px 16px 8px}.chip{background:var(--card);border:1px solid var(--line);border-radius:999px;padding:4px 12px;font-size:13px}
.chip b{color:var(--accent);font-weight:600}
section{padding:8px 16px}h2{font-size:13px;letter-spacing:.06em;text-transform:uppercase;color:var(--dim);margin:12px 0 8px}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(min(260px,100%),1fr));gap:10px}
.card{background:var(--card);border:1px solid var(--line);border-radius:14px;padding:12px}
.mon{display:flex;gap:10px;align-items:flex-start}.mon img{width:64px;height:64px;image-rendering:pixelated;flex:none}
.mon .n{font-weight:600}.mon .l{color:var(--dim);font-size:13px}.hp{height:8px;background:#0b0f15;border-radius:4px;overflow:hidden;margin:6px 0 2px}
.hp i{display:block;height:100%;background:#4cc36a}.hp i.mid{background:#e5b73b}.hp i.low{background:#e5534b}
.types{display:flex;gap:4px;margin-top:4px}.t{font-size:11px;padding:1px 7px;border-radius:6px;color:#fff}
.moves{display:grid;grid-template-columns:1fr 1fr;gap:4px;margin-top:8px}.mv{font-size:12px;border-radius:6px;padding:3px 6px;background:#0b0f15;border-left:3px solid #666;display:flex;justify-content:space-between}
.mv span{color:var(--dim)}.status{font-size:11px;background:#e5534b;color:#fff;border-radius:5px;padding:0 5px;margin-left:6px}
.map{position:relative;display:block;width:min(100%,520px)}.map img{display:block;width:100%;image-rendering:pixelated;border-radius:10px}
.dot{position:absolute;width:14px;height:14px;margin:-7px 0 0 -7px;border-radius:50%;background:#e5534b;border:2px solid #fff;box-shadow:0 0 0 3px rgba(229,83,75,.35)}
.pocket{margin-bottom:8px}.pocket .pn{font-weight:600;margin-bottom:4px}.row{display:flex;justify-content:space-between;font-size:13px;padding:2px 0;border-bottom:1px solid var(--line)}
.row span{color:var(--dim)}.line{font-size:13px;padding:2px 0}#state{color:var(--dim);padding:0 16px;font-size:13px}
</style></head><body>
<header><h1 id="title">FullDex</h1><div class="sub" id="place"></div></header>
<div class="chips" id="chips"></div>
<div id="state"></div>
<section id="battleS" hidden><h2 id="battleH"></h2><div class="card" id="battle"></div></section>
<section><h2 id="partyH"></h2><div class="grid" id="party"></div></section>
<section id="mapS" hidden><h2 id="mapH"></h2><div class="map"><img id="map" alt=""><div class="dot" id="dot" hidden></div></div></section>
<section id="bagS" hidden><h2 id="bagH"></h2><div class="grid" id="bag"></div></section>
<script>
const TC={Normal:"#9a9a7a",Fire:"#e0703c",Water:"#5b8be0",Electric:"#e6c02a",Grass:"#62b549",Ice:"#82cfd0",Fighting:"#b53a2f",Poison:"#9a4a9a",Ground:"#d8b35e",Flying:"#9a8ae0",Psychic:"#e85a84",Bug:"#9aae22",Rock:"#b49a3a",Ghost:"#6a578f",Dragon:"#6a3ae6",Dark:"#6a574a",Steel:"#a8a8c0",Fairy:"#e094a8"};
const $=id=>document.getElementById(id);
function esc(s){return String(s==null?"":s).replace(/[&<>"]/g,c=>({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;"}[c]))}
function types(ts){return '<div class="types">'+(ts||[]).map(t=>'<span class="t" style="background:'+(TC[t.en]||"#666")+'">'+esc(t.name)+'</span>').join("")+'</div>'}
function hp(m){const p=m.maxHp?Math.max(0,Math.min(100,100*m.hp/m.maxHp)):0;return '<div class="hp"><i class="'+(p<20?"low":p<50?"mid":"")+'" style="width:'+p+'%"></i></div><div class="l">'+m.hp+' / '+m.maxHp+'</div>'}
function mon(m,v,T){let h='<div class="mon">'+(m.icon?'<img src="/f/'+m.icon+'?v='+v+'" alt="">':'')+'<div style="flex:1;min-width:0"><div class="n">'+esc(m.name)+(m.status?'<span class="status">'+esc(m.status)+'</span>':'')+'</div><div class="l">'+esc(T.lv)+' '+m.level+(m.item?' · '+esc(T.holding)+' '+esc(m.item):'')+'</div>'+types(m.types)+(m.egg?'':hp(m))+'</div></div>';
 if(m.moves&&m.moves.length)h+='<div class="moves">'+m.moves.map(x=>'<div class="mv" style="border-left-color:'+(TC[x.typeEn]||"#666")+'">'+esc(x.name)+'<span>'+x.pp+(x.maxPp?'/'+x.maxPp:'')+'</span></div>').join("")+'</div>';
 return '<div class="card">'+h+'</div>'}
let last="";
async function tick(){
 try{const r=await fetch("/data.json",{cache:"no-store"});const d=await r.json();const s=JSON.stringify(d);if(s===last){return}last=s;const T=d.t||{};
  $("title").textContent=d.title||"FullDex";$("place").textContent=[d.place,d.area].filter(Boolean).join(" · ");
  const chips=[];if(d.money>=0)chips.push('<span class="chip">'+esc(T.money)+' <b>'+esc(d.moneyText)+'</b></span>');if(d.badges>=0)chips.push('<span class="chip">'+esc(T.badges)+' <b>'+d.badges+'</b></span>');
  if(d.dexTotal>0)chips.push('<span class="chip">'+esc(T.dex)+' <b>'+d.caught+'</b> / '+d.seen+'</span>');$("chips").innerHTML=chips.join("");
  $("state").textContent=d.ready?"":(T.waiting||"");
  $("partyH").textContent=T.party||"";$("party").innerHTML=(d.party||[]).map(m=>mon(m,d.v,T)).join("");
  const b=d.battle;$("battleS").hidden=!b;if(b){$("battleH").textContent=T.battle;$("battle").innerHTML=(b.foe?mon(b.foe,d.v,T).replace('class="card"','class=""'):'')+(b.lines||[]).map(l=>'<div class="line">'+esc(l)+'</div>').join("")}
  const mp=d.map;$("mapS").hidden=!mp;if(mp){$("mapH").textContent=T.map;$("map").src="/f/"+mp.name+"?v="+d.v;const dot=$("dot");dot.hidden=!(mp.mx>=0);dot.style.left=(mp.mx*100)+"%";dot.style.top=(mp.my*100)+"%"}
  const pk=d.pockets||[];$("bagS").hidden=!pk.length;$("bagH").textContent=T.bag||"";$("bag").innerHTML=pk.map(p=>'<div class="card pocket"><div class="pn">'+esc(p.name)+'</div>'+p.items.map(i=>'<div class="row">'+esc(i.name)+'<span>× '+i.qty+'</span></div>').join("")+'</div>').join("");
 }catch(e){$("state").textContent=(JSON.parse(last||"{}").t||{}).gone||"FullDex is not answering"}
}
tick();setInterval(tick,2000);
</script></body></html>
)WEBPAGE";

void StartNet()
{
#ifdef _WIN32
    static bool once = false;
    if (!once) { WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); once = true; }
#elif defined(__SWITCH__)
    static bool once = false;
    if (!once) { Achievements::EnsureNetwork(); once = true; }
#endif
}
void SendAll(Sock s, const char* p, size_t n)
{
    while (n > 0)
    {
        const int sent = send(s, p, (int)std::min<size_t>(n, 1 << 16), 0);
        if (sent <= 0) return;
        p += sent; n -= (size_t)sent;
    }
}
void Answer(Sock c, const char* status, const char* type, const std::string& body)
{
    char head[256];
    snprintf(head, sizeof head, "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n",
             status, type, body.size());
    SendAll(c, head, strlen(head));
    SendAll(c, body.data(), body.size());
}
void Serve(Sock c)
{
    // (The request's first line is all it looks at: GET and a path.)
    char buf[2048];
    size_t have = 0;
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (have < sizeof buf - 1 && std::chrono::steady_clock::now() < until)
    {
        fd_set r; FD_ZERO(&r); FD_SET(c, &r);
        timeval tv{ 0, 200000 };
        if (select((int)c + 1, &r, nullptr, nullptr, &tv) <= 0) continue;
        const int got = recv(c, buf + have, (int)(sizeof buf - 1 - have), 0);
        if (got <= 0) break;
        have += (size_t)got;
        buf[have] = 0;
        if (strstr(buf, "\r\n\r\n") || strstr(buf, "\n\n")) break;
    }
    buf[have] = 0;
    char method[8] = {}, path[512] = {};
    if (sscanf(buf, "%7s %511s", method, path) != 2 || strcmp(method, "GET")) { Answer(c, "405 Method Not Allowed", "text/plain", "GET only"); return; }
    std::string p = path;
    const size_t q = p.find('?');
    if (q != std::string::npos) p.resize(q);
    g_answered++;
    if (p == "/" || p == "/index.html") { Answer(c, "200 OK", "text/html; charset=utf-8", kPage); return; }
    if (p == "/data.json")
    {
        std::string json;
        { std::lock_guard<std::mutex> l(g_mutex); json = g_json; }
        Answer(c, "200 OK", "application/json; charset=utf-8", json);
        return;
    }
    if (p.rfind("/f/", 0) == 0)
    {
        std::vector<uint8_t> png;
        {
            std::lock_guard<std::mutex> l(g_mutex);
            auto it = g_files.find(p.substr(3));
            if (it != g_files.end()) png = it->second;
        }
        if (!png.empty()) { Answer(c, "200 OK", "image/png", std::string(png.begin(), png.end())); return; }
    }
    Answer(c, "404 Not Found", "text/plain", "not here");
}
void Run()
{
    while (!g_stop)
    {
        fd_set r; FD_ZERO(&r); FD_SET(g_listen, &r);
        timeval tv{ 0, 250000 };
        if (select((int)g_listen + 1, &r, nullptr, nullptr, &tv) <= 0) continue;
        sockaddr_in from{};
        socklen_t fl = sizeof from;
        const Sock c = accept(g_listen, (sockaddr*)&from, &fl);
        if (c == kBad) continue;
        Serve(c);
        CloseSock(c);
    }
}
}

bool Start(int port, bool local)
{
    if (g_on) return true;
    StartNet();
    // (The port asked for, else the next free one of the nine after it: another program may have it. Windows
    // would let two programs share one (SO_REUSEADDR): this one asks to have it alone.)
    for (int p = port; p < port + 10 && g_listen == kBad; p++)
    {
        Sock s = socket(AF_INET, SOCK_STREAM, 0);
        if (s == kBad) return false;
        int yes = 1;
#ifdef _WIN32
        setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char*)&yes, sizeof yes);
#else
        setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char*)&yes, sizeof yes);
#endif
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons((uint16_t)p);
        a.sin_addr.s_addr = local ? htonl(INADDR_LOOPBACK) : htonl(INADDR_ANY);
        if (bind(s, (sockaddr*)&a, sizeof a) != 0 || listen(s, 8) != 0) { fprintf(stderr, "[web companion] port %d not free\n", p); CloseSock(s); continue; }
        g_listen = s;
        g_port = p;
    }
    if (g_listen == kBad) return false;
    g_stop = false;
    g_on = true;
    g_thread = std::thread(Run);
    fprintf(stderr, "[web companion] serving on %s\n", Address().c_str());
    return true;
}
void Stop()
{
    if (!g_on) return;
    g_stop = true;
    if (g_thread.joinable()) g_thread.join();
    CloseSock(g_listen);
    g_listen = kBad;
    g_on = false;
    fprintf(stderr, "[web companion] stopped\n");
}
bool On() { return g_on; }
std::string Address()
{
    if (!g_on) return "";
    // (This device's address on the home network: the one a connection out would use. Nothing is sent.)
    std::string ip;
    Sock s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s != kBad)
    {
        sockaddr_in a{};
        a.sin_family = AF_INET; a.sin_port = htons(53); a.sin_addr.s_addr = inet_addr("8.8.8.8");
        if (connect(s, (sockaddr*)&a, sizeof a) == 0)
        {
            sockaddr_in me{};
            socklen_t l = sizeof me;
            if (getsockname(s, (sockaddr*)&me, &l) == 0) ip = inet_ntoa(me.sin_addr);
        }
        CloseSock(s);
    }
    if (ip.empty() || ip == "0.0.0.0") ip = "127.0.0.1";
    return "http://" + ip + ":" + std::to_string(g_port);
}
void Publish(const std::string& json, std::map<std::string, std::vector<uint8_t>> files)
{
    std::lock_guard<std::mutex> l(g_mutex);
    g_json = json;
    for (auto& f : files) g_files[f.first] = std::move(f.second);
}
std::vector<uint8_t> Png(const std::vector<uint32_t>& argb, int w, int h)
{
    std::vector<uint8_t> out;
    if (w <= 0 || h <= 0 || argb.size() < (size_t)w * h) return out;
    std::vector<uint8_t> rgba((size_t)w * h * 4);
    for (size_t i = 0; i < (size_t)w * h; i++)
    {
        const uint32_t p = argb[i];
        rgba[i * 4] = (uint8_t)(p >> 16); rgba[i * 4 + 1] = (uint8_t)(p >> 8); rgba[i * 4 + 2] = (uint8_t)p; rgba[i * 4 + 3] = (uint8_t)(p >> 24);
    }
    stbi_write_png_to_func([](void* ctx, void* data, int size) {
        auto* o = (std::vector<uint8_t>*)ctx;
        o->insert(o->end(), (uint8_t*)data, (uint8_t*)data + size);
    }, &out, w, h, 4, rgba.data(), w * 4);
    return out;
}
unsigned Answered() { return g_answered; }
}
