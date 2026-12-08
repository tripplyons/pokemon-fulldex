#pragma once
// BACKGROUND PROGRESS (from PokeDaisy 1.7.1's progress at the bottom of its pages): what the launcher is fetching in the
// background (a cover from SteamGridDB, the Theme Gallery, the Hub's cloud saves), shown as a slim strip at the bottom
// of the game list until it has finished. A job says it has begun (Begin, its words) and ended (End); Shown() is what the
// strip says now: the oldest job still going, and how many others.
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace BgTasks
{
struct Task { int id; std::string label; std::chrono::steady_clock::time_point since; };
struct State { std::mutex m; std::vector<Task> tasks; int next = 1; };
inline State& S() { static State s; return s; }
inline int Begin(const std::string& label)
{
    State& s = S();
    std::lock_guard<std::mutex> l(s.m);
    const int id = s.next++;
    s.tasks.push_back({ id, label, std::chrono::steady_clock::now() });
    return id;
}
inline void End(int id)
{
    State& s = S();
    std::lock_guard<std::mutex> l(s.m);
    for (size_t i = 0; i < s.tasks.size(); i++) if (s.tasks[i].id == id) { s.tasks.erase(s.tasks.begin() + (long)i); break; }
}
// (The strip's words, empty when nothing is going; seconds: how long the shown one has been going, for its bar.)
inline std::string Shown(int& others, float& seconds)
{
    State& s = S();
    std::lock_guard<std::mutex> l(s.m);
    others = 0; seconds = 0;
    if (s.tasks.empty()) return std::string();
    others = (int)s.tasks.size() - 1;
    seconds = std::chrono::duration<float>(std::chrono::steady_clock::now() - s.tasks[0].since).count();
    return s.tasks[0].label;
}
// (A job's begin and end around a scope.)
struct Scope { int id; explicit Scope(const std::string& label) : id(Begin(label)) {} ~Scope() { End(id); } };
}
