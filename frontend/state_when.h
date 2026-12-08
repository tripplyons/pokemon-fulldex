#pragma once
// A save state's time as the menus show it, in the menus' language: StateSlots::Friendly's
// "Today, 15:40", "Yesterday, 22:15" or "3 Nov, 19:47" (a year after it when not this year), made
// "Heute, 15:40", "昨天 22:15", "11月3日 19:47" and so on. English as it is.
#include <cstdio>
#include <string>
#include "ui_lang.h"
#include "state_slots.h"

namespace StateSlots
{
inline std::string Local(const std::string& en)
{
    if (en.empty() || UiLang::IsEnglish(UiLang::lang)) return en;
    const size_t comma = en.rfind(", ");
    if (comma == std::string::npos) return en;
    const std::string day = en.substr(0, comma), clock = en.substr(comma + 2);
    if (day == "Today") return UiLang::F("Today, {0}", { clock });
    if (day == "Yesterday") return UiLang::F("Yesterday, {0}", { clock });
    static const char* const months[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    int d = 0, y = 0;
    char mon[4] = {};
    const int got = std::sscanf(day.c_str(), "%d %3s %d", &d, mon, &y);
    int m = 0;
    for (int i = 0; i < 12; i++) if (std::string(months[i]) == mon) m = i + 1;
    if (got < 2 || m == 0) return en;
    const bool year = got == 3;
    char out[64];
    const int l = UiLang::lang;
    if (l == UiLang::Ja || l == UiLang::Zh)
        year ? std::snprintf(out, sizeof out, "%d\xE5\xB9\xB4%d\xE6\x9C\x88%d\xE6\x97\xA5 %s", y, m, d, clock.c_str())
             : std::snprintf(out, sizeof out, "%d\xE6\x9C\x88%d\xE6\x97\xA5 %s", m, d, clock.c_str()); // (年 月 日)
    else if (l == UiLang::Ko)
        year ? std::snprintf(out, sizeof out, "%d\xEB\x85\x84 %d\xEC\x9B\x94 %d\xEC\x9D\xBC %s", y, m, d, clock.c_str())
             : std::snprintf(out, sizeof out, "%d\xEC\x9B\x94 %d\xEC\x9D\xBC %s", m, d, clock.c_str()); // (년 월 일)
    else if (l == UiLang::De)
        year ? std::snprintf(out, sizeof out, "%d.%d.%d, %s", d, m, y, clock.c_str())
             : std::snprintf(out, sizeof out, "%d.%d., %s", d, m, clock.c_str());
    else
        year ? std::snprintf(out, sizeof out, "%d/%d/%d, %s", d, m, y, clock.c_str())
             : std::snprintf(out, sizeof out, "%d/%d, %s", d, m, clock.c_str());
    return out;
}
}
