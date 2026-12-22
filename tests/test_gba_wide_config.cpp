// The mGBA program's config.ini and the GBA player (tests/test_gba_wide_config.py): the settings each of
// the player's cores starts with, printed. The code under test is the player's own, cut from its sources.
// Built against the real mGBA when there is one (WITH_MGBA), else against the small model of its
// configuration below: values set, defaults, and a config.ini whose reading clears the values set.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#ifdef WITH_MGBA
extern "C" {
#include <mgba/core/config.h>
#include <mgba/core/core.h>
#include <mgba/core/log.h>
}
#else
#include <fstream>
#include <map>
typedef uint32_t mColor;
enum mPlatform { mPLATFORM_GBA, mPLATFORM_GB };
struct mCoreOptions { bool useBios, skipBios; int volume; unsigned sampleRate; size_t audioBuffers; int frameskip; bool mute; };
struct mCoreConfig { std::map<std::string, std::string> set, defaults; };
struct mCore
{
    mCoreConfig config;
    mCoreOptions opts;
    mPlatform platform;
    int extra;
    void (*currentVideoSize)(const mCore*, unsigned* w, unsigned* h);
    void (*deinit)(mCore*);
};
static const char* mCoreConfigGetValue(const mCoreConfig* c, const char* key)
{
    for (const auto* t : { &c->set, &c->defaults })
    {
        const auto i = t->find(key);
        if (i != t->end()) return i->second.c_str();
    }
    return nullptr;
}
static int Int(const mCoreConfig* c, const char* key, int none)
{
    const char* v = mCoreConfigGetValue(c, key);
    return v ? atoi(v) : none;
}
static void mCoreConfigSetIntValue(mCoreConfig* c, const char* k, int v) { c->set[k] = std::to_string(v); }
static void mCoreConfigSetDefaultValue(mCoreConfig* c, const char* k, const char* v) { c->defaults[k] = v; }
static void mCoreConfigSetDefaultIntValue(mCoreConfig* c, const char* k, int v) { c->defaults[k] = std::to_string(v); }
static void mCoreConfigLoadDefaults(mCoreConfig* c, const mCoreOptions* o)
{
    mCoreConfigSetDefaultIntValue(c, "useBios", o->useBios);
    mCoreConfigSetDefaultIntValue(c, "skipBios", o->skipBios);
    mCoreConfigSetDefaultIntValue(c, "volume", o->volume);
    mCoreConfigSetDefaultIntValue(c, "frameskip", o->frameskip);
}
static void Size(const mCore* c, unsigned* w, unsigned* h)
{
    *w = (c->platform == mPLATFORM_GB ? 160 : 240) + 2 * c->extra;
    *h = c->platform == mPLATFORM_GB ? 144 : 160;
}
static mCore* mCoreCreate(mPlatform p)
{
    mCore* c = new mCore();
    c->platform = p;
    c->currentVideoSize = Size;
    c->deinit = [](mCore* core) { delete core; };
    return c;
}
static void mCoreInitConfig(mCore*, const char*) {}
static void mCoreLoadForeignConfig(mCore* c, const mCoreConfig* config)
{
    c->opts.useBios = Int(config, "useBios", c->opts.useBios);
    c->opts.skipBios = Int(config, "skipBios", c->opts.skipBios);
    c->opts.volume = Int(config, "volume", c->opts.volume);
    c->opts.frameskip = Int(config, "frameskip", c->opts.frameskip);
    c->opts.mute = Int(config, "mute", c->opts.mute);
    c->extra = Int(config, c->platform == mPLATFORM_GB ? "gb.wideExtra" : "gba.wideExtra", c->extra);
}
// (Only what is under no [section]: the test's config.ini has nothing else that a core reads.)
[[maybe_unused]] static void mCoreLoadConfig(mCore* c)
{
    std::ifstream in(std::string(getenv("XDG_CONFIG_HOME")) + "/mgba/config.ini");
    if (in)
    {
        c->config.set.clear();
        bool top = true;
        for (std::string line; std::getline(in, line);)
        {
            if (!line.empty() && line[0] == '[') top = false;
            const size_t e = line.find('=');
            if (top && e != std::string::npos) c->config.set[line.substr(0, e)] = line.substr(e + 1);
        }
    }
    mCoreLoadForeignConfig(c, &c->config);
}
#endif

// What the player's code around the settings uses.
struct SDL_Renderer;
static void SDL_GetRendererOutputSize(SDL_Renderer*, int*, int*) {}
struct Settings { std::string Get(const char*) const { return "auto"; } };
enum { Wanted = 22 }; // (columns each side)

static mCore* Create(bool gb)
{
    mCore* core = mCoreCreate(gb ? mPLATFORM_GB : mPLATFORM_GBA);
#ifdef WITH_MGBA
    if (!core || !core->init(core)) { fprintf(stderr, "no core\n"); exit(2); }
#endif
    return core;
}

static mCore* PlayerCore(bool gb)
{
    mCore* core = Create(gb);
    SDL_Renderer* ren = nullptr;
    Settings set;
    [[maybe_unused]] const bool noPatch = false;
    int wideExtra = -1;
    auto WantedExtra = [] { return (int)Wanted; };
#include "player_config.h"
    return core;
}
static mCore* MusicCore(bool gb)
{
    struct { mCore* core; } copy{ Create(gb) }, *c = &copy;
#include "music_config.h"
    return copy.core;
}
static mCore* LinkCore()
{
    mCore* other = Create(false);
#include "link_config.h"
    return other;
}

static void Print(const char* name, mCore* core)
{
    unsigned w = 0, h = 0;
    core->currentVideoSize(core, &w, &h);
    auto text = [&](const char* key) { const char* v = mCoreConfigGetValue(&core->config, key); return v ? v : "-"; };
    printf("%s: width %u bios %d skip %d volume %d mute %d frameskip %d idle %s model %s colors %s border %s\n", name, w,
        core->opts.useBios, core->opts.skipBios, core->opts.volume, core->opts.mute, core->opts.frameskip,
        text("idleOptimization"), text("gb.model"), text("gb.colors"), text("sgb.borders"));
    core->deinit(core);
}

int main()
{
    Print("player gba", PlayerCore(false));
    Print("player gb", PlayerCore(true));
    Print("music gba", MusicCore(false));
    Print("music gb", MusicCore(true));
    Print("link", LinkCore());
    return 0;
}
