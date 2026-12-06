#pragma once
// Another language's version of a game (Pokemon White in Spanish, IRAS) plays with the English
// version's layouts (IRAO): its game code differs only in the last letter, the language. Its own
// function table (tools/versions, tools/port_version.py) or shifts (tools/soulsilver/*.json) say
// where its functions are; what it is, for everything else, is the English version's code.
#include <cstring>
#include <string>
#include "regional_profiles.h"
#include "ds_hack_profiles.h"

// A ROM hack with a game code of its own, which no release has: Boundless Black 2 (IMWE) is Black
// 2's code kept in place with more on it (its functions start where Black 2's do), so it plays as a
// hack of Black 2 with Black 2's function table and layouts. nullptr: not one of those.
inline const char* OwnCodeHackBase(const std::string& code)
{
    const auto* profile = DsHackProfiles::Find(code);
    return profile ? profile->base : nullptr;
}

inline std::string BaseGameCode(const std::string& code)
{
    static const char* const aliases[][2] = {
        { "IRBS", "IRBO" }, { "IRAS", "IRAO" }, { "IRES", "IREO" }, { "IRDS", "IRDO" },
        { "CPUS", "CPUE" }, { "IPGS", "IPGE" }, { "IPKS", "IPKE" }, { "ADAS", "ADAE" },
        { "IRBF", "IRBO" }, { "IRAF", "IRAO" }, { "IREF", "IREO" }, { "IRDF", "IRDO" },
        { "IPGF", "IPGE" }, { "IPKF", "IPKE" }, { "CPUF", "CPUE" }, { "IPKI", "IPKE" },
        { "APAF", "APAE" }, { "APAS", "APAE" }, { "APAD", "APAE" }, { "ADAD", "ADAE" }, { "ADAI", "ADAE" }
    };
    for (const auto& alias : aliases) if (code == alias[0]) return alias[1];
    if (const char* base = OwnCodeHackBase(code)) return base;
    if (const auto* p = RegionalProfiles::Find(code.c_str())) return p->base;
    return code;
}
inline bool IsGame(const std::string& code, const char* english) { return BaseGameCode(code) == english; }
// The function table a game plays with (funcs/<code>.txt): its own; a hack's with a code of its own,
// its game's (Boundless Black 2: Black 2's).
inline std::string FuncsCode(const std::string& code)
{
    const char* base = OwnCodeHackBase(code);
    return base ? base : code;
}
// A DS game's save, in bytes: 512 KB, as every DS Pokemon game's; Boundless Black 2's 1 MB. Its code
// is a 1 MB flash cartridge's (melonDS's ROM list: IMWE, save type 7), and the hack keeps more of its
// own past Black 2's 512 KB.
inline size_t DsSaveBytes(const std::string& code) { return code == "IMWE" ? 0x100000 : 0x80000; }
