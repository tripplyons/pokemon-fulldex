#pragma once
// PLAY TIME, for the one Support message after 20 hours: seconds played, all games together, in
// fulldex-playtime.txt beside the settings; asked=1 once the message has been shown (never again).
// Each game's own seconds too (Spotlight shows them), in fulldex-playtime-games.txt: the seconds, a tab,
// the ROM's file name, a line each.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>

namespace PlayTime
{
struct Data { long long seconds = 0; bool asked = false; };
inline Data Read(const std::string& dir)
{
    Data d;
    if (FILE* f = fopen((dir + "/fulldex-playtime.txt").c_str(), "rb"))
    {
        char line[128];
        while (fgets(line, sizeof line, f))
        {
            long long v = 0;
            int a = 0;
            if (sscanf(line, "seconds=%lld", &v) == 1) d.seconds = v;
            else if (sscanf(line, "asked=%d", &a) == 1) d.asked = a != 0;
        }
        fclose(f);
    }
    return d;
}
inline void Write(const std::string& dir, const Data& d)
{
    if (FILE* f = fopen((dir + "/fulldex-playtime.txt").c_str(), "wb"))
    {
        fprintf(f, "seconds=%lld\nasked=%d\n", d.seconds, d.asked ? 1 : 0);
        fclose(f);
    }
}
// (A game by its ROM's file name, wherever the folder is on this device.)
inline std::string GameKey(const std::string& rom)
{
    const size_t s = rom.find_last_of("/\\");
    return s == std::string::npos ? rom : rom.substr(s + 1);
}
inline std::map<std::string, long long> ReadGames(const std::string& dir)
{
    std::map<std::string, long long> m;
    if (FILE* f = fopen((dir + "/fulldex-playtime-games.txt").c_str(), "rb"))
    {
        char line[1024];
        while (fgets(line, sizeof line, f))
        {
            std::string l = line;
            while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
            const size_t t = l.find('\t');
            if (t == std::string::npos || t + 1 >= l.size()) continue;
            const long long v = atoll(l.substr(0, t).c_str());
            if (v > 0) m[l.substr(t + 1)] = v;
        }
        fclose(f);
    }
    return m;
}
inline void AddGame(const std::string& dir, const std::string& rom, long long seconds)
{
    if (seconds <= 0 || dir.empty() || rom.empty()) return;
    std::map<std::string, long long> m = ReadGames(dir);
    m[GameKey(rom)] += seconds;
    const std::string path = dir + "/fulldex-playtime-games.txt", tmp = path + ".tmp";
    if (FILE* f = fopen(tmp.c_str(), "wb"))
    {
        for (const auto& kv : m) fprintf(f, "%lld\t%s\n", kv.second, kv.first.c_str());
        if (fclose(f) == 0) { remove(path.c_str()); rename(tmp.c_str(), path.c_str()); }
    }
}
// A game's seconds played (read again at most every five seconds).
inline long long GameSeconds(const std::string& dir, const std::string& rom)
{
    static std::map<std::string, long long> m;
    static std::string from;
    static std::chrono::steady_clock::time_point at;
    const auto now = std::chrono::steady_clock::now();
    if (from != dir || now - at > std::chrono::seconds(5)) { m = ReadGames(dir); from = dir; at = now; }
    const auto it = m.find(GameKey(rom));
    return it == m.end() ? 0 : it->second;
}
// rom: the game played (its own seconds too), when known.
inline void Add(const std::string& dir, long long seconds, const std::string& rom = std::string())
{
    if (seconds <= 0 || dir.empty()) return;
    Data d = Read(dir);
    d.seconds += seconds;
    Write(dir, d);
    AddGame(dir, rom, seconds);
}
// True once: the first time 20 hours have been played on this device.
inline bool AskNow(const std::string& dir)
{
    Data d = Read(dir);
    if (d.asked || d.seconds < 20LL * 3600) return false;
    d.asked = true;
    Write(dir, d);
    return true;
}
}
