// frontend/scene_gen4_env.h -- what main.cpp's pickScene reads besides its probes, for a program with no melonDS and
// no recompiler (the native HeartGold and SoulSilver on libntr: frontend/scene_gen4.h, tools/native/ntr_view.h).
//
// main.cpp tells which of the game's applications and overlays are running by the recompiler's probes and sections;
// the native game tells it by name instead (tools/native/hgss_fixes.py puts FD_Watch at the top of the functions):
//   app:<Name>   an application's start, per-frame and end functions (its OverlayManagerTemplate)
//   sec:<Name>   any function of an overlay (main.lsf's Overlay <Name>)
//   <function>   the functions main.cpp's focus probes are on (tools/focus_symbols.txt)
// Gen4Frame::Update is main.cpp's work between two frames that pickScene relies on (which applications run, the
// overworld held through a fade or a save, the battle's Bag and party, AutoFocus).
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "funcwatch.h"
#include "merged.h"
#include "scene_settle.h"

// The Pokedex's cover and pages as last seen (main.cpp's, which the compositor shows as screens 2 to 5).
inline uint32_t g_dexCover[2][256 * 192];
inline bool g_dexCoverKept = false;
inline uint32_t g_dexPages[2][256 * 192];
inline bool g_dexPagesKept = false;
inline uint32_t g_dexPaper = 0xFBFBFB;
inline std::vector<uint32_t> g_dexRuling;
inline int g_dexShown = 0;

struct Gen4PickerEnv
{
    FuncWatch* watch = nullptr;
    uint32_t frame = 1;
    bool manualFlip = false, wantBottom = false;
    bool topOnEngineA = true;
    // (each engine's master brightness, for the Pokedex's opening: main.cpp reads it from melonDS)
    struct Engine { uint32_t MasterBrightness = 0; } engA, engB;

    int focusProbe(const char* name) const { return watch ? watch->Find(name) : -1; }
    unsigned ProbeLast(int probe) const { return watch ? watch->LastFrame(probe) : 0; }
    // (a function object, as main.cpp's lambda is handed to std::any_of)
    struct ProbeActive
    {
        const Gen4PickerEnv* env;
        bool operator()(int probe) const { const unsigned last = env->ProbeLast(probe); return last && last + 3 >= env->frame; }
    } probeActive { this };
    Gen4PickerEnv() = default;
    Gen4PickerEnv(const Gen4PickerEnv&) = delete;

    // (a single-screen build of the game, made for one screen: not the native games)
    bool singleView() const { return false; }
    const uint8_t* singleScreenFlag = nullptr;
    uint32_t singleFieldFrame = 0;
    int topUnitOf() const { return topOnEngineA ? 0 : 1; }
    const void* hackProbes = nullptr; // (ROM hacks with HeartGold's code moved: not the native games)
    bool fixHeartGoldWideEdges = false, UseDSGpu = false;

    bool sectionWithin(const char* name, unsigned frames) const
    {
        if (!watch) return false;
        return watch->Ran(watch->Find(std::string("sec:") + name), frames);
    }
    bool sectionActive(const char* name) const { return sectionWithin(name, 3); }

    int envProbeFieldMap = -1, probeStartMenuWaitEnv = -1; // (the picker's probes, as FindProbes finds them)
    bool fieldHeldBySave = false, fieldHeldByFade = false;
    bool fieldActive() const
    {
        const unsigned last = ProbeLast(envProbeFieldMap);
        return (last && last + 16 >= frame) || fieldHeldBySave || fieldHeldByFade;
    }

    // An application's start, per-frame or end function ran in the last 6 frames (main.cpp's appActive); opened from
    // the start menu, its overlay running for 8 frames while the menu waits for it counts too.
    struct App { std::string name, section; };
    std::vector<App> apps;
    std::vector<std::pair<std::string, unsigned>> sectionStreak;
    bool appRunning(const char* name) const { return watch && watch->Ran(watch->Find(std::string("appmain:") + name), 6); }
    bool appActive(const char* name) const
    {
        if (watch && watch->Ran(watch->Find(std::string("app:") + name), 6)) return true;
        const unsigned waitLast = ProbeLast(probeStartMenuWaitEnv);
        if (waitLast && waitLast + 3 >= frame)
            for (const App& a : apps)
                if (a.name == name && !a.section.empty())
                    for (const auto& s : sectionStreak)
                        if (s.first == a.section && s.second >= 8) return true;
        return false;
    }

    std::string stripNav;
    int stripSel = 0, stripPubSel = -1, stripPubMenu = 0;
    int menuReturn = 0;
    unsigned partyAt = 0; // the last frame the party ran (kept by the picker itself)
    unsigned lastFlyMapFrame = 0, lastMenuishFrame = 0;
    unsigned battleSubmenuLast = 0;
    bool athlonNow = false, appBottomNow = false;
    uint32_t battleStripUntil = 0, battleMovesUntil = 0;
    // (the Running Shoes button kept under the X menu: main.cpp keeps its picture; not here yet)
    bool shoesSeen = false;
    static constexpr int SHOES_X = 182, SHOES_Y = 89, SHOES_W = 74, SHOES_H = 42;
    static constexpr float SHOES_GAP = 4.5f, SHOES_LABEL = 8;

    std::function<Scene(float, const ScreenImage*)> gen4BattleInput;
    // (a hack whose battle input function was not found: the native games have it)
    bool gen4BattleIdleBlind(const ScreenImage*) const { return false; }
    bool gen4BattleBlind(float, const ScreenImage*, Scene&) const { return false; }
};
