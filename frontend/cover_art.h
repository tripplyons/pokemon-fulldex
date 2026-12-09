// FIND ARTWORK ONLINE (Change Picture), with a SteamGridDB key: the game's covers from SteamGridDB
// (steamgriddb.com), found by its name, square ones first; each press the next one. The key is the
// player's own (free with an account there): set in Settings (COVER ART KEY) or kept in
// steamgriddb-key.txt beside FullDex. Nothing is sent but the game's name and the key.
#pragma once
#include "thread_release.h"
#include "bg_tasks.h"
#include "net_http.h"
#include <cctype>
#include <cstdio>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace CoverArt
{
inline std::string Trim(std::string s)
{
    while (!s.empty() && (unsigned char)s.back() <= ' ') s.pop_back();
    size_t i = 0;
    while (i < s.size() && (unsigned char)s[i] <= ' ') i++;
    return s.substr(i);
}
// The key: the setting, else the file beside FullDex (its first line).
inline std::string Key(const std::string& setting, const std::string& folder)
{
    std::string k = Trim(setting);
    if (!k.empty()) return k;
    FILE* f = fopen((folder + "/steamgriddb-key.txt").c_str(), "rb");
    if (!f) f = fopen((folder + "/SteamGridDB-key.txt").c_str(), "rb"); // (as the settings write it)
    if (f)
    {
        char buf[256] = {};
        const size_t n = fread(buf, 1, sizeof buf - 1, f);
        fclose(f);
        std::string s(buf, n);
        const size_t nl = s.find_first_of("\r\n");
        if (nl != std::string::npos) s.resize(nl);
        k = Trim(s);
    }
    return k;
}
inline std::string UrlPart(const std::string& s)
{
    std::string out;
    for (unsigned char c : s)
        if (isalnum(c) || c == '-' || c == '_' || c == '.') out += (char)c;
        else { char hex[4]; snprintf(hex, sizeof hex, "%%%02X", c); out += hex; }
    return out;
}
// The numbers after "id": and the texts after "url": in a reply, in order (enough of JSON for these two).
inline std::vector<long long> Ids(const std::string& json)
{
    std::vector<long long> out;
    for (size_t at = json.find("\"id\":"); at != std::string::npos; at = json.find("\"id\":", at + 5))
        out.push_back(atoll(json.c_str() + at + 5));
    return out;
}
inline std::vector<std::string> Urls(const std::string& json)
{
    std::vector<std::string> out;
    for (size_t at = json.find("\"url\":\""); at != std::string::npos; at = json.find("\"url\":\"", at + 7))
    {
        std::string u;
        for (size_t i = at + 7; i < json.size() && json[i] != '"'; i++)
        {
            if (json[i] == '\\' && i + 1 < json.size()) { i++; u += json[i]; continue; }
            u += json[i];
        }
        out.push_back(u);
    }
    return out;
}
inline bool Get(const std::string& url, const std::string& key, std::string& body, std::string& error, int& status)
{
    Achievements::HttpCall c;
    c.url = url;
    if (!key.empty()) c.headers.push_back("Authorization: Bearer " + key);
    c.timeout = 20;
    c.limit = 16u << 20;
    return Achievements::HttpRequest(c, status, body, error);
}
// The pick'th cover (counting round) for a game called name: its picture's bytes (PNG or JPG), and how
// many there are. False with a message for the player.
// The name to search with: without brackets ("(Full)") and version numbers ("1.3.0", "v2").
inline std::string SearchName(const std::string& in)
{
    std::string s, out;
    int depth = 0;
    for (char c : in)
    {
        if (c == '(' || c == '[') depth++;
        else if ((c == ')' || c == ']') && depth) depth--;
        else if (!depth) s += c;
    }
    size_t at = 0;
    while (at < s.size())
    {
        while (at < s.size() && s[at] == ' ') at++;
        size_t end = s.find(' ', at);
        if (end == std::string::npos) end = s.size();
        const std::string w = s.substr(at, end - at);
        bool version = !w.empty();
        for (size_t i = 0; i < w.size(); i++)
            if (!(isdigit((unsigned char)w[i]) || w[i] == '.' || (i == 0 && (w[i] == 'v' || w[i] == 'V') && w.size() > 1))) version = false;
        if (w.find('.') == std::string::npos && !(w.size() > 1 && (w[0] == 'v' || w[0] == 'V'))) version = false; // ("2" in "Volt White 2" is a name)
        if (!w.empty() && !version) out += (out.empty() ? "" : " ") + w;
        at = end;
    }
    return out.empty() ? Trim(in) : out;
}
inline bool Find(const std::string& rawName, const std::string& key, int pick, std::string& image, int& total, std::string& error)
{
    const std::string name = SearchName(rawName);
    const std::string api = "https://www.steamgriddb.com/api/v2";
    std::string body, err;
    int status = 0;
    std::vector<long long> games;
    for (const std::string& q : { name.find("Pok") == std::string::npos ? "Pokemon " + name : name, name })
    {
        if (!Get(api + "/search/autocomplete/" + UrlPart(q), key, body, err, status)) { error = "NO INTERNET CONNECTION"; return false; }
        if (status == 401 || status == 403) { error = "STEAMGRIDDB DID NOT TAKE THE KEY: CHECK COVER ART KEY"; return false; }
        if (status != 200) { error = "STEAMGRIDDB DID NOT ANSWER (" + std::to_string(status) + ")"; return false; }
        games = Ids(body);
        if (!games.empty()) break;
    }
    if (games.empty()) { error = "NO COVERS FOUND FOR THIS NAME: RENAME THE GAME AND TRY AGAIN"; return false; }
    std::vector<std::string> urls;
    for (const char* sizes : { "&dimensions=512x512,1024x1024", "" })
    {
        if (!Get(api + "/grids/game/" + std::to_string(games[0]) + "?types=static&mimes=image/png,image/jpeg&nsfw=false" + sizes, key, body, err, status)) { error = "NO INTERNET CONNECTION"; return false; }
        if (status == 200) urls = Urls(body);
        if (!urls.empty()) break;
    }
    if (urls.empty()) { error = "NO COVERS ON STEAMGRIDDB FOR THIS GAME YET"; return false; }
    total = (int)urls.size();
    const std::string& url = urls[(size_t)(pick % total)];
    if (!Get(url, "", image, err, status) || status != 200 || image.size() < 64) { error = "THE COVER COULD NOT BE DOWNLOADED"; return false; }
    return true;
}
// The search on its own thread (the list keeps drawing): Start it, then Take its answer once, each pass.
struct Answer { bool ok = false; std::string rom, image, error; int index = 0, total = 0; };
struct JobState { std::mutex m; bool busy = false, done = false; Answer a; std::map<std::string, int> next; };
inline JobState& Job() { static JobState j; return j; }
inline void Start(const std::string& rom, const std::string& name, const std::string& key)
{
    JobState& j = Job();
    std::lock_guard<std::mutex> lock(j.m);
    if (j.busy) return;
    j.busy = true; j.done = false;
    const int pick = j.next[rom]++;
    fprintf(stderr, "[cover] looking for %s (%d)\n", name.c_str(), pick);
    RunInBackground([rom, name, key, pick]() {
        BgTasks::Scope task("Finding a cover on SteamGridDB");
        Answer a;
        a.rom = rom;
        a.ok = Find(name, key, pick, a.image, a.total, a.error);
        a.index = a.total ? pick % a.total : 0;
        JobState& j = Job();
        std::lock_guard<std::mutex> lock(j.m);
        j.a = std::move(a); j.done = true;
    });
}
inline bool Take(Answer& out)
{
    JobState& j = Job();
    std::lock_guard<std::mutex> lock(j.m);
    if (!j.done) return false;
    out = std::move(j.a); j.a = Answer(); j.done = false; j.busy = false;
    return true;
}
} // namespace CoverArt
