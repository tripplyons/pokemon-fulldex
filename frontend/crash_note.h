// crash.txt: when FullDex stops unexpectedly (a crash, not a QUIT), one short file beside game.log
// says what stopped it and where, so REPORT A BUG can include it and the game list can say so
// once on the next start. The handler only writes a few bytes with the system's own calls (no
// memory is allocated there), then lets the system end the program as it would have.
#pragma once
#include <cstdio>
#include <cstring>
#include <fstream>
#include <filesystem>
#include <string>
#include <ctime>
#ifdef _WIN32
#include <windows.h>
#else
#include <csignal>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace CrashNote
{
inline char g_head[192];
#ifdef _WIN32
inline wchar_t g_wpath[1024];
#else
inline char g_path[1024];
#endif

inline void AppendNum(char* buf, std::size_t cap, unsigned long long v, int base)
{
    char tmp[32];
    int n = 0;
    do { const int d = (int)(v % (unsigned)base); tmp[n++] = (char)(d < 10 ? '0' + d : 'a' + d - 10); v /= (unsigned)base; } while (v && n < 31);
    std::size_t len = std::strlen(buf);
    while (n > 0 && len + 1 < cap) buf[len++] = tmp[--n];
    buf[len] = 0;
}
inline void AppendText(char* buf, std::size_t cap, const char* s)
{
    std::size_t len = std::strlen(buf);
    while (*s && len + 1 < cap) buf[len++] = *s++;
    buf[len] = 0;
}

inline void Write(const char* reason)
{
    char line[512];
    line[0] = 0;
    AppendText(line, sizeof line, g_head);
    AppendText(line, sizeof line, "time ");
    AppendNum(line, sizeof line, (unsigned long long)std::time(nullptr), 10);
    AppendText(line, sizeof line, "\nreason ");
    AppendText(line, sizeof line, reason);
    AppendText(line, sizeof line, "\n");
#ifdef _WIN32
    HANDLE h = CreateFileW(g_wpath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD w = 0;
    WriteFile(h, line, (DWORD)std::strlen(line), &w, nullptr);
    CloseHandle(h);
#else
    const int fd = open(g_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return;
    ssize_t r = write(fd, line, std::strlen(line));
    (void)r;
    close(fd);
#endif
}

#ifdef _WIN32
inline LONG WINAPI Filter(EXCEPTION_POINTERS* e)
{
    char why[256];
    why[0] = 0;
    AppendText(why, sizeof why, "exception 0x");
    AppendNum(why, sizeof why, e && e->ExceptionRecord ? (unsigned long long)e->ExceptionRecord->ExceptionCode : 0ull, 16);
    if (e && e->ExceptionRecord)
    {
        // (Where: the module and the offset in it, which a build's map file turns into a function.)
        HMODULE mod = nullptr;
        const void* at = e->ExceptionRecord->ExceptionAddress;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)at, &mod) && mod)
        {
            char name[MAX_PATH];
            const DWORD n = GetModuleFileNameA(mod, name, MAX_PATH);
            const char* base = name;
            for (DWORD i = 0; i < n; i++) if (name[i] == '\\' || name[i] == '/') base = name + i + 1;
            AppendText(why, sizeof why, " at ");
            AppendText(why, sizeof why, n ? base : "?");
            AppendText(why, sizeof why, "+0x");
            AppendNum(why, sizeof why, (unsigned long long)((const char*)at - (const char*)mod), 16);
        }
    }
    Write(why);
    return EXCEPTION_CONTINUE_SEARCH;
}
#elif !defined(__SWITCH__)
inline void Handler(int sig)
{
    const char* name = sig == SIGSEGV ? "signal 11 (memory)" : sig == SIGABRT ? "signal 6 (abort)" : sig == SIGFPE ? "signal 8 (arithmetic)"
                     : sig == SIGILL ? "signal 4 (instruction)" : "signal 7 (bus)";
    Write(name);
    signal(sig, SIG_DFL);
    raise(sig);
}
#endif

// Called once the log is open. `path` is crash.txt beside game.log.
inline void Install(const std::string& path, const char* version)
{
#ifdef __SWITCH__
    (void)path; (void)version;
#else
    g_head[0] = 0;
    AppendText(g_head, sizeof g_head, "FullDex ");
    AppendText(g_head, sizeof g_head, version ? version : "?");
    AppendText(g_head, sizeof g_head, " closed unexpectedly\n");
#ifdef _WIN32
    if (!MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, g_wpath, 1024)) return;
    SetUnhandledExceptionFilter(Filter);
#else
    if (path.size() >= sizeof g_path) return;
    std::memcpy(g_path, path.c_str(), path.size() + 1);
    for (int sig : { SIGSEGV, SIGABRT, SIGFPE, SIGILL, SIGBUS }) signal(sig, Handler);
#endif
#endif
}

// True once for a new crash.txt: the game list's note on the next start. The file stays for
// REPORT A BUG; a "shown" line marks it as said.
inline bool TakeNote(const std::string& path)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::is_regular_file(fs::u8path(path), ec)) return false;
    std::string text;
    {
        std::ifstream in(fs::u8path(path), std::ios::binary);
        text.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    }
    if (text.empty() || text.find("\nshown\n") != std::string::npos) return false;
    std::ofstream out(fs::u8path(path), std::ios::binary | std::ios::app);
    out << "shown\n";
    return true;
}
} // namespace CrashNote
