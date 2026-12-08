// Put On This Mac: a native DS game built on this Mac from the player's ROM, as Put On This PC does it on Windows
// (n3ds_setup.h kind 6) and Linux (native_pc_linux.h), with the same dialog (the launcher's dialog 21).
// Black and White: the game's code plays inside FullDex, whose program holds eidos's host (the native DS kit:
// SSR_MAC_NATIVE_DS, frontend/native_ios.h): the build makes ds/native/<fulldex-native-game>/<it>.bundle, linked
// against FullDex's own program, with <it>.roms.txt beside it (the ROMs it was made from).
// Platinum, HeartGold and SoulSilver: a program of their own, as on Linux (plat/plat_build_mac.py,
// hgss/hgss_build_mac.py, with the Mac kit's libntr: tools/mac/mac_ntr_kit.py), in ds/native/<it>/, which FullDex
// starts in that folder with FULLDEX_ROM, FULLDEX_SAVE and FULLDEX_LANG and waits for.
// The Mac Native Builder (FullDex-Native-Builder-<v>-mac.tar.xz: eidos, the builders, the Mac kit, Python, CMake and Ninja) is
// downloaded once into ds/builder/tools-mac; the rest of what the build needs (the games' source at their pins,
// the WebAssembly compilers, wasm2c, SDL3's headers) the builders download into the work folder. The C compiler and
// git are Apple's Command Line Tools, which macOS offers to install the first time (xcode-select); their Python is
// too old for the builders (3.9), so the builder has its own.
// Included by n3ds.h (a Mac with the kit), inside namespace N3ds.
#pragma once
// (its system headers are included by n3ds.h, before namespace N3ds)

inline const char* kNativeMacToolsUrl = "https://github.com/mamesj/fulldex/releases/download/fulldex-native-builder-1.9.1/FullDex-Native-Builder-1.9.1-mac.tar.xz";

// (as n3ds_setup.h: one game library per game, whatever the ROM's language)
inline std::string NativeFolder(const std::string& code)
{
    const std::string c = code.substr(0, 3);
    return c == "IPK" ? "fulldex-native-heartgold" : c == "IPG" ? "fulldex-native-soulsilver" : c == "CPU" ? "fulldex-native-platinum" : c == "IRA" ? "fulldex-native-white" : "fulldex-native-black";
}

// The Mac Native Builder's tools: downloaded once, again when FullDex names a newer download; FULLDEX_NATIVE_TOOLS
// names a folder to use instead (the tar.xz unpacked by hand).
inline std::string NativeToolsDir(const std::string& appDir)
{
    if (const char* t = getenv("FULLDEX_NATIVE_TOOLS")) if (*t) return t;
    return appDir + "/ds/builder/tools-mac";
}
inline bool NativeIsHgss(const std::string& code) { return !code.compare(0, 3, "IPK") || !code.compare(0, 3, "IPG"); }
inline bool NativeIsPlat(const std::string& code) { return !code.compare(0, 3, "CPU"); }
inline std::string NativeWorkDir(const std::string& appDir, const std::string& code) { return appDir + (NativeIsHgss(code) ? "/ds/builder/work-hgss" : NativeIsPlat(code) ? "/ds/builder/work-plat" : "/ds/builder/work"); }
inline std::string NativePcDir(const std::string& appDir, const std::string& code) { return appDir + "/ds/native/" + NativeFolder(code); }
inline bool NativeHaveTools(const std::string& appDir)
{
    std::error_code ec;
    const std::string t = NativeToolsDir(appDir);
    for (const char* f : { "/eidos/fulldex/native_build.py", "/plat/plat_build_mac.py", "/hgss/hgss_build_mac.py", "/mac-kit", "/python", "/bin/cmake", "/bin/ninja" })
        if (!std::filesystem::exists(t + f, ec)) return false;
    if (const char* e = getenv("FULLDEX_NATIVE_TOOLS")) if (*e) return true;
    std::ifstream f(t + "/fulldex-tools.txt");
    std::string got;
    std::getline(f, got);
    return got == kNativeMacToolsUrl;
}
// Apple's Command Line Tools (clang, Python 3, git): there, or macOS asked to install them (false).
inline bool NativeHaveCompiler()
{
    std::error_code ec;
    if (std::filesystem::exists("/Library/Developer/CommandLineTools/usr/bin/clang", ec)) return true;
    // (Xcode itself has them too: xcode-select names the one in use)
    if (FILE* p = popen("/usr/bin/xcode-select -p 2>/dev/null", "r"))
    {
        char dir[1024] = {};
        const bool got = fgets(dir, sizeof dir, p) != nullptr;
        pclose(p);
        std::string d = got ? dir : "";
        while (!d.empty() && (d.back() == '\n' || d.back() == '\r')) d.pop_back();
        if (!d.empty() && std::filesystem::exists(d + "/usr/bin/clang", ec)) return true;
    }
    // (macOS's own window offering them; the player installs them and chooses Put On This Mac again)
    if (system("/usr/bin/xcode-select --install >/dev/null 2>&1") != 0) {}
    return false;
}
// FullDex's own program, which the game's code is linked against (it holds eidos's host).
inline std::string NativeLoader()
{
    char path[PATH_MAX] = {};
    uint32_t size = sizeof path;
    if (_NSGetExecutablePath(path, &size) != 0) return "";
    char real[PATH_MAX] = {};
    return realpath(path, real) ? std::string(real) : std::string(path);
}

// The environment for what FullDex starts: its own, with these added. Made before fork: the child of a fork may
// only exec. (Apple's tools first in PATH, then the system's.)
inline std::vector<std::string> NativeEnv(const std::vector<std::pair<std::string, std::string>>& add)
{
    std::vector<std::string> env;
    for (char** e = environ; e && *e; e++)
    {
        const std::string s = *e, name = s.substr(0, s.find('='));
        if (name == "DYLD_LIBRARY_PATH" || name == "DYLD_INSERT_LIBRARIES" || name == "PYTHONHOME" || name == "PYTHONPATH") continue;
        bool replaced = false;
        for (const auto& a : add) replaced |= a.first == name;
        if (!replaced) env.push_back(s);
    }
    for (const auto& a : add) env.push_back(a.first + "=" + a.second);
    return env;
}

// A shell script run with its output line by line to take; its exit code (-1: could not start it). Its own process
// group (*group), so Stop ends everything it started.
inline int NativeRun(const std::string& script, const std::vector<std::pair<std::string, std::string>>& add, const std::string& dir,
                     const std::function<void(const std::string&)>& take, std::atomic<pid_t>* group = nullptr)
{
    const std::vector<std::string> env = NativeEnv(add);
    std::vector<char*> envp;
    for (const std::string& e : env) envp.push_back(const_cast<char*>(e.c_str()));
    envp.push_back(nullptr);
    int fd[2];
    if (pipe(fd) != 0) return -1;
    const pid_t pid = fork();
    if (pid == 0)
    {
        setpgid(0, 0);
        dup2(fd[1], 1);
        dup2(fd[1], 2);
        close(fd[0]);
        close(fd[1]);
        const int nul = open("/dev/null", O_RDONLY);
        if (nul >= 0) { dup2(nul, 0); close(nul); }
        if (!dir.empty() && chdir(dir.c_str()) != 0) _exit(127);
        execle("/bin/sh", "sh", "-c", script.c_str(), (char*)nullptr, envp.data());
        _exit(127);
    }
    close(fd[1]);
    if (pid < 0) { close(fd[0]); return -1; }
    setpgid(pid, pid);
    if (group) *group = pid;
    std::string line;
    char buf[512];
    for (;;)
    {
        const ssize_t got = read(fd[0], buf, sizeof buf);
        if (got < 0 && errno == EINTR) continue;
        if (got <= 0) break;
        for (ssize_t i = 0; i < got; i++)
        {
            if (buf[i] == '\n') { take(line); line.clear(); }
            else line += buf[i];
        }
    }
    if (!line.empty()) take(line);
    close(fd[0]);
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    if (group) *group = 0;
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

// The tools, downloaded once: false and why when they could not be.
inline bool NativeGetTools(const std::string& appDir, std::string& why, std::atomic<pid_t>* group)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    const std::string base = appDir + "/ds/builder", tar = base + "/tools-mac-download.tar.xz", unp = base + "/unpacked-mac";
    fs::create_directories(base, ec);
    fs::remove_all(unp, ec);
    auto log = [](const std::string& l) { fprintf(stderr, "[ds setup] %s\n", l.c_str()); };
    const std::vector<std::pair<std::string, std::string>> env = { { "FD_URL", kNativeMacToolsUrl }, { "FD_TAR", tar }, { "FD_UNP", unp } };
    int code = NativeRun("/usr/bin/curl -L --fail --silent --show-error -o \"$FD_TAR\" \"$FD_URL\"", env, base, log, group);
    if (code != 0) { fs::remove(tar, ec); why = "Couldn't download the tools. Check the internet connection and try again."; return false; }
    fs::create_directories(unp, ec);
    code = NativeRun("/usr/bin/tar -xJf \"$FD_TAR\" -C \"$FD_UNP\" && /usr/bin/xattr -dr com.apple.quarantine \"$FD_UNP\" 2>/dev/null; true", env, base, log, group);
    fs::remove(tar, ec);
    if (code != 0) { fs::remove_all(unp, ec); why = "Couldn't unpack the tools."; return false; }
    // (the tools folder is the one holding eidos/fulldex/native_build.py, wherever the archive put it)
    fs::path found;
    for (fs::recursive_directory_iterator it(unp, ec), end; !ec && it != end; it.increment(ec))
        if (it->path().filename() == "native_build.py" && it->path().parent_path().filename() == "fulldex" && it->path().parent_path().parent_path().filename() == "eidos")
        { found = it->path().parent_path().parent_path().parent_path(); break; }
    if (found.empty()) { fs::remove_all(unp, ec); why = "The tools download was not complete. Try again."; return false; }
    const std::string t = NativeToolsDir(appDir);
    fs::remove_all(t, ec);
    fs::rename(found, t, ec);
    fs::remove_all(unp, ec);
    if (ec) { why = "Couldn't put the tools in place."; return false; }
    { std::ofstream f(t + "/fulldex-tools.txt"); f << kNativeMacToolsUrl << "\n"; }
    return NativeHaveTools(appDir);
}

// The build, as the Windows batch file: the old library first removed, the builder, then the work folder's generated
// game code and objects removed (its downloads kept for next time).
inline const char* kNativeBlackMacSh =
    "cd \"$FD_NTOOLS\" && [ -f eidos/fulldex/native_build.py ] || { echo 'error: tools'; exit 1; }\n"
    "export PATH=\"$FD_NTOOLS/bin:/Library/Developer/CommandLineTools/usr/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH\"\n"
    "mkdir -p \"$FD_OUT\" && rm -rf \"$FD_OUT/$FD_NAME.bundle\"\n"
    "A=$(uname -m); \"$FD_NTOOLS/python/$A/bin/python3\" -u eidos/fulldex/native_build.py --rom \"$FD_GAME\" --work \"$FD_WORK\" --target mac \\\n"
    "  --bundle-loader \"$FD_LOADER\" --jobs \"$FD_JOBS\" --out \"$FD_OUT/$FD_NAME.bundle\" || exit 1\n"
    "[ -f \"$FD_OUT/$FD_NAME.bundle\" ] || { echo 'error: build'; exit 1; }\n"
    "echo 'step: copy'\n"
    "for d in gen aletheia module mac; do rm -rf \"$FD_WORK/$d\"; done\n"
    "echo done\n";

// Platinum, HeartGold and SoulSilver: the program built with this Mac's processor's kit (mac-kit/<arm64|x86_64>).
inline const char* kNativePlatMacSh =
    "cd \"$FD_NTOOLS\" && [ -f plat/plat_build_mac.py ] || { echo 'error: tools'; exit 1; }\n"
    "export PATH=\"$FD_NTOOLS/bin:/Library/Developer/CommandLineTools/usr/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH\"\n"
    "A=$(uname -m); PY=\"$FD_NTOOLS/python/$A/bin/python3\"\n"
    "rm -f \"$FD_OUT/$FD_NAME\"\n"
    "\"$PY\" -u plat/plat_build_mac.py --rom \"$FD_GAME\" --work \"$FD_WORK\" --kit \"$FD_NTOOLS/mac-kit/$A/plat\" --jobs \"$FD_JOBS\" --out \"$FD_OUT/..\" || exit 1\n"
    "[ -x \"$FD_OUT/$FD_NAME\" ] || { echo 'error: build'; exit 1; }\n"
    "echo 'step: copy'\n"
    "for d in tree obj_mac out-mac; do rm -rf \"$FD_WORK/$d\"; done\n"
    "echo done\n";
inline const char* kNativeHgssMacSh =
    "cd \"$FD_NTOOLS\" && [ -f hgss/hgss_build_mac.py ] || { echo 'error: tools'; exit 1; }\n"
    "export PATH=\"$FD_NTOOLS/bin:/Library/Developer/CommandLineTools/usr/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH\"\n"
    "A=$(uname -m); PY=\"$FD_NTOOLS/python/$A/bin/python3\"\n"
    "rm -f \"$FD_OUT/$FD_NAME\"\n"
    "\"$PY\" -u hgss/hgss_build_mac.py --rom \"$FD_GAME\" --work \"$FD_WORK\" --kit \"$FD_NTOOLS/mac-kit/$A\" --jobs \"$FD_JOBS\" --out \"$FD_OUT/..\" || exit 1\n"
    "[ -x \"$FD_OUT/$FD_NAME\" ] || { echo 'error: build'; exit 1; }\n"
    "echo 'step: copy'\n"
    "for d in tree pokeheartgold-pc obj_mac_heartgold obj_mac_soulsilver out-mac; do rm -rf \"$FD_WORK/$d\"; done\n"
    "echo done\n";

struct SetupJob
{
    std::mutex m;
    LooseThread th;
    std::atomic<bool> running { false };
    bool open = false;   // the dialog shown (Keep Using FullDex hides it while it works)
    bool told = true;    // the one note at its end given
    int kind = 6;        // (only Put On This Mac here)
    int screen = 1;      // 1 working, 2 done, 3 failed
    int step = 0;        // 0 tools, 1 the game's build, 2 the Mac's library, 3 tidying up
    bool needTools = false, stopped = false;
    int done = 0, total = 0; // (the build: the game's code compiled so far, of how many)
    std::string appDir, id, code, name, rom, out, error;
    std::chrono::steady_clock::time_point started {}, stepAt {};
    std::atomic<pid_t> group { 0 }; // (the process group working now, ended by Stop)
};
inline SetupJob& SJ() { static SetupJob j; return j; }

inline void SetupStart(const std::string& drive, bool toFolder);
// Black's or White's menu: Put On This Mac. Opens the dialog where it stands and starts.
inline void SetupOpen(const std::string& appDir, const Launcher::Game& g, int kind)
{
    SetupJob& j = SJ();
    std::lock_guard<std::mutex> l(j.m);
    j.open = true;
    if (j.running) return; // (working on one already: shown as it goes)
    j.kind = kind;
    j.screen = 1;
    j.appDir = appDir;
    j.id = IdOf(g);
    j.code = g.code;
    j.name = SetupName(g.name);
    j.rom = g.rom;
    j.error.clear();
}
inline void SetupOpenAndGo(const std::string& appDir, const Launcher::Game& g, int kind)
{
    SetupOpen(appDir, g, kind);
    if (!SJ().running) SetupStart("", false);
}
inline bool SetupOpenNow() { return SJ().open; }

inline void SetupStart(const std::string&, bool)
{
    SetupJob& j = SJ();
    if (j.running) return;
    if (j.th.joinable()) j.th.join();
    {
        std::lock_guard<std::mutex> l(j.m);
        j.screen = 1;
        j.step = 0;
        j.error.clear();
        j.done = j.total = 0;
        j.told = false;
        j.stopped = false;
        j.needTools = !NativeHaveTools(j.appDir);
        j.out = NativePcDir(j.appDir, j.code);
        j.started = j.stepAt = std::chrono::steady_clock::now();
    }
    j.running = true;
    j.th = std::thread([]() {
        SetupJob& j = SJ();
        std::string appDir, code, rom, out, name;
        bool needTools;
        {
            std::lock_guard<std::mutex> l(j.m);
            appDir = j.appDir; code = j.code; rom = j.rom; out = j.out; name = j.name; needTools = j.needTools;
        }
        auto fail = [&](const std::string& why) { std::lock_guard<std::mutex> l(j.m); if (j.error.empty()) j.error = why; };
        auto step = [&](int s) { std::lock_guard<std::mutex> l(j.m); j.step = s; j.stepAt = std::chrono::steady_clock::now(); };
        auto stopped = [&]() { std::lock_guard<std::mutex> l(j.m); return j.stopped; };
        namespace fs = std::filesystem;
        std::error_code ec;
        std::string why;
        if (!NativeHaveCompiler())
            fail("Put On This Mac needs Apple's Command Line Tools. Install them from the window that opened, then try again.");
        if (j.error.empty() && needTools && !NativeHaveTools(appDir) && !NativeGetTools(appDir, why, &j.group)) fail(stopped() ? "Stopped. Nothing was finished." : why);
        const std::string loader = NativeLoader();
        if (j.error.empty() && loader.empty()) fail("Building it didn't work. Try again; if it fails again, please report it with this Mac's log.");
        if (j.error.empty())
        {
            // (room for the build here: HeartGold, SoulSilver and Platinum about 1 GB, Black and White about 4 GB the first time)
            struct statvfs sv {};
            fs::create_directories(out, ec);
            if (statvfs(appDir.c_str(), &sv) == 0)
            {
                const bool decomp = NativeIsHgss(code) || NativeIsPlat(code);
                const bool cached = decomp ? fs::is_directory(NativeWorkDir(appDir, code), ec) : fs::is_directory(NativeWorkDir(appDir, code) + "/cache/wasm", ec);
                const double needGb = decomp ? (cached ? 1.0 : 1.5) : cached ? 2.0 : 4.5;
                const double haveGb = (double)sv.f_bavail * (double)sv.f_frsize / (1024.0 * 1024 * 1024);
                if (haveGb < needGb)
                {
                    char t[160];
                    snprintf(t, sizeof t, "Not enough space: it needs %.1f GB free and there is %.1f GB.", needGb, haveGb);
                    fail(t);
                }
            }
        }
        if (j.error.empty())
        {
            const long cpus = sysconf(_SC_NPROCESSORS_ONLN);
            const std::vector<std::pair<std::string, std::string>> env = {
                { "FD_NTOOLS", NativeToolsDir(appDir) }, { "FD_WORK", NativeWorkDir(appDir, code) }, { "FD_GAME", rom },
                { "FD_OUT", out }, { "FD_NAME", NativeFolder(code) }, { "FD_LOADER", loader }, { "FD_JOBS", std::to_string(cpus > 0 ? cpus : 2) } };
            fs::create_directories(NativeWorkDir(appDir, code), ec);
            step(1);
            const int rc = NativeRun(NativeIsHgss(code) ? kNativeHgssMacSh : NativeIsPlat(code) ? kNativePlatMacSh : kNativeBlackMacSh, env, appDir,
                [&](const std::string& l) {
                    fprintf(stderr, "[ds setup] %s\n", l.c_str());
                    int a = 0, b = 0;
                    if ((sscanf(l.c_str(), "compiled %d of %d", &a, &b) == 2 || sscanf(l.c_str(), "built %d of %d", &a, &b) == 2) && b > 0) { std::lock_guard<std::mutex> lk(j.m); j.done = a; j.total = b; }
                    if (l == "step: host" || l == "step: link") { step(2); std::lock_guard<std::mutex> lk(j.m); j.done = j.total = 0; }
                    else if (l == "step: copy") step(3);
                    else if (l.rfind("error: ", 0) == 0)
                    {
                        const std::string e = l.substr(7);
                        fail(e.rfind("this ROM", 0) == 0 || e.rfind("no ROM", 0) == 0 ? "This ROM can't be used: it needs a clean, unmodified dump of " + name + "."
                             : e == "tools" ? "The tools are missing. Try again to download them."
                             : "Building it didn't work. Try again; if it fails again, please report it with this Mac's log.");
                    }
                }, &j.group);
            if (stopped()) fail("Stopped. Nothing was finished.");
            if (rc != 0) fail("Building it didn't work. Try again; if it fails again, please report it with this Mac's log.");
        }
        {
            std::lock_guard<std::mutex> l(j.m);
            j.screen = j.error.empty() ? 2 : 3;
        }
        j.running = false;
    });
}

// Platinum, HeartGold and SoulSilver once built: the game's Mac program, when the player's ROM holds the code it was made
// from (FNV-1a over ARM9, ARM7, the overlay tables and every overlay, as on Windows, Linux and the Switch), from the
// clean games or the ROMs the builder checked (<program>.roms.txt beside it). "" otherwise (Black and White play inside
// FullDex: native_ios.h): the emulator plays it.
inline uint64_t NativePcFingerprint(const std::string& rom)
{
    FILE* f = fopen(rom.c_str(), "rb");
    if (!f) return 0;
    uint64_t h = 0xcbf29ce484222325ull;
    std::vector<uint8_t> buf;
    auto part = [&](uint32_t off, uint32_t size) {
        if (size > 64u * 1024 * 1024) return false;
        buf.resize(size);
        if (fseeko(f, (off_t)off, SEEK_SET) != 0 || fread(buf.data(), 1, size, f) != size) return false;
        for (uint8_t b : buf) { h ^= b; h *= 0x100000001b3ull; }
        return true;
    };
    uint8_t hd[0x60];
    bool ok = fread(hd, 1, sizeof hd, f) == sizeof hd;
    auto u32 = [&](int o) { return (uint32_t)hd[o] | (uint32_t)hd[o + 1] << 8 | (uint32_t)hd[o + 2] << 16 | (uint32_t)hd[o + 3] << 24; };
    ok = ok && part(u32(0x20), u32(0x2C)) && part(u32(0x30), u32(0x3C));
    const uint32_t fat = ok ? u32(0x48) : 0;
    for (int tab = 0x50; ok && tab <= 0x58; tab += 8)
    {
        const uint32_t o = u32(tab), sz = u32(tab + 4);
        if (!part(o, sz)) { ok = false; break; }
        std::vector<uint8_t> table(buf);
        for (uint32_t i = 0; ok && i + 32 <= sz; i += 32)
        {
            const uint32_t id = table[i + 0x18] | table[i + 0x19] << 8 | table[i + 0x1A] << 16 | (uint32_t)table[i + 0x1B] << 24;
            uint8_t e[8];
            ok = fseeko(f, (off_t)fat + (off_t)id * 8, SEEK_SET) == 0 && fread(e, 1, 8, f) == 8;
            if (!ok) break;
            const uint32_t fs = e[0] | e[1] << 8 | e[2] << 16 | (uint32_t)e[3] << 24, fe = e[4] | e[5] << 8 | e[6] << 16 | (uint32_t)e[7] << 24;
            ok = fe >= fs && part(fs, fe - fs);
        }
    }
    fclose(f);
    return ok ? h : 0;
}
inline std::string NativePcProgram(const std::string& appDir, const Launcher::Game& g)
{
    if (!Launcher::NativeDsBuildable(g) || !(NativeIsHgss(g.code) || NativeIsPlat(g.code))) return "";
    const std::string dir = NativePcDir(appDir, g.code), name = NativeFolder(g.code), exe = dir + "/" + name;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(exe, ec) || access(exe.c_str(), X_OK) != 0) return "";
    const uint64_t fp = NativePcFingerprint(g.rom);
    fprintf(stderr, "[native] %s: code fingerprint %016llx\n", g.rom.c_str(), (unsigned long long)fp);
    if (!fp) return "";
    // (the clean games, as the Switch's and Windows' lists: Platinum's two printings and Renegade Platinum 1.3.0,
    // HeartGold, SoulSilver)
    static const uint64_t known[] = { 0x6dc8045b90a8107bull, 0x43ded1ef0c4e2011ull, 0xc98477d767ebadb1ull, 0xa5f1e66c24f9bae2ull,
                                      0x91f66e58cc459dfaull };
    const std::string c = g.code.substr(0, 3);
    const int first = c == "CPU" ? 0 : c == "IPK" ? 3 : 4, count = c == "CPU" ? 3 : 1;
    for (int i = first; i < first + count; i++)
        if (fp == known[i]) return exe;
    if (FILE* rf = fopen((dir + "/" + name + ".roms.txt").c_str(), "r"))
    {
        char line[128], cc[16];
        unsigned long long v = 0;
        while (fgets(line, sizeof line, rf))
            if (sscanf(line, "%15s %llx", cc, &v) == 2 && v == fp) { fclose(rf); return exe; }
        fclose(rf);
    }
    return "";
}
// Plays it: the program started in its own folder (its settings there) with FullDex's ROM, save and language, what it
// prints in native.log beside it, FullDex waiting until it ends. false when it could not be started (the emulator
// plays it then).
inline bool NativePcPlay(const std::string& exe, const Launcher::Game& g, const std::string& save, const char* lang, const std::string& title)
{
    const std::string dir = std::filesystem::path(exe).parent_path().string(), logPath = dir + "/native.log";
    const std::vector<std::string> env = NativeEnv({ { "FULLDEX_ROM", g.rom }, { "FULLDEX_SAVE", save }, { "FULLDEX_LANG", lang }, { "FULLDEX_TITLE", title } });
    std::vector<char*> envp;
    for (const std::string& e : env) envp.push_back(const_cast<char*>(e.c_str()));
    envp.push_back(nullptr);
    int ex[2]; // (exec's errno back to here when it fails; closed by a successful exec)
    if (pipe(ex) != 0) return false;
    fcntl(ex[0], F_SETFD, FD_CLOEXEC);
    fcntl(ex[1], F_SETFD, FD_CLOEXEC);
    const pid_t pid = fork();
    if (pid == 0)
    {
        close(ex[0]);
        const int logFd = open(logPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (logFd >= 0) { dup2(logFd, 1); dup2(logFd, 2); close(logFd); }
        const int nul = open("/dev/null", O_RDONLY);
        if (nul >= 0) { dup2(nul, 0); close(nul); }
        int err = 0;
        if (chdir(dir.c_str()) == 0) execle(exe.c_str(), exe.c_str(), (char*)nullptr, envp.data());
        err = errno;
        (void)!write(ex[1], &err, sizeof err);
        _exit(127);
    }
    close(ex[1]);
    if (pid < 0) { close(ex[0]); fprintf(stderr, "[native] %s: could not start %s\n", g.name.c_str(), exe.c_str()); return false; }
    int err = 0;
    ssize_t got;
    while ((got = read(ex[0], &err, sizeof err)) < 0 && errno == EINTR) {}
    close(ex[0]);
    int st = 0;
    if (got > 0)
    {
        while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
        fprintf(stderr, "[native] %s: could not start %s (%s)\n", g.name.c_str(), exe.c_str(), strerror(err));
        return false;
    }
    fprintf(stderr, "[native] %s: playing with %s\n", g.name.c_str(), exe.c_str());
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    fprintf(stderr, "[native] %s ended (%d)\n", g.name.c_str(), WIFEXITED(st) ? WEXITSTATUS(st) : -1);
    return true;
}

// The note once, when it ends with the dialog hidden (Keep Using FullDex). "" otherwise.
inline std::string SetupNote()
{
    SetupJob& j = SJ();
    std::lock_guard<std::mutex> l(j.m);
    if (j.told || j.running || j.open) return "";
    j.told = true;
    std::string n = j.name;
    for (char& ch : n) ch = (char)toupper((unsigned char)ch);
    if (j.screen == 3) return "COULDN'T FINISH " + n + ": CHOOSE IT AGAIN IN THE GAME'S OPTIONS";
    return n + " IS READY ON THIS MAC";
}
inline std::string SetupBusyNote()
{
    SetupJob& j = SJ();
    std::lock_guard<std::mutex> l(j.m);
    if (!j.running || j.open) return "";
    std::string n = j.name;
    for (char& ch : n) ch = (char)toupper((unsigned char)ch);
    return "MAKING " + n + " FOR THIS MAC: THE GAME'S OPTIONS SHOW HOW IT IS GOING";
}
inline bool SetupDrop(const std::string&) { return false; } // (no HD texture packs for a native DS game)

// The dialog, as Windows' kind 6: building (with how far it is), ready, or couldn't finish.
inline void SetupFill(Launcher::GlassFocus& F)
{
    SetupJob& j = SJ();
    std::lock_guard<std::mutex> l(j.m);
    Launcher::SetupView& v = Launcher::SetupShown();
    v = Launcher::SetupView();
    F.dItems.clear();
    F.dPaths.clear();
    const std::string n = j.name;
    v.steps = { "Build", "Done" };
    if (j.screen == 1)
    {
        v.step = 0;
        F.dTitle = "Building " + n + " For This Mac";
        F.dMsg = "You can keep using FullDex: the game's options show how it is going.";
        auto row = [&](const std::string& t, int s) { v.list.push_back({ t, j.step > s ? 2 : j.step == s ? 1 : 0 }); };
        if (j.needTools) row("Getting the tools (once)", 0);
        row("Building the game from your ROM", 1);
        row("Making the Mac program", 2);
        // (how far: each step's usual minutes, the one under way by its time so far; the first build also makes
        // wasm2c and downloads the WebAssembly compilers)
        const bool decomp = NativeIsHgss(j.code) || NativeIsPlat(j.code);
        double est[4] = { j.needTools ? 1.0 : 0.0, decomp ? 3.0 : (j.needTools ? 9.0 : 5.0), decomp ? 0.3 : 1.5, 0.1 };
        double total = 0, doneMin = 0;
        for (int s = 0; s < 4; s++) total += est[s];
        for (int s = 0; s < j.step && s < 4; s++) doneMin += est[s];
        const double inStep = std::chrono::duration<double>(std::chrono::steady_clock::now() - j.stepAt).count() / 60.0;
        // (the game's build counts only its longest part, its last two thirds; the Mac's library's count is all of it)
        if (j.step == 1 && j.total > 0) doneMin += est[1] * std::max(std::min(inStep / est[1], 0.33), std::min(0.97, 0.33 + 0.64 * j.done / j.total));
        else if (j.step == 2 && j.total > 0) doneMin += est[2] * std::min(0.97, (double)j.done / j.total);
        else if (j.step < 4) doneMin += std::min(inStep, est[j.step] * 0.95);
        v.progress = total > 0 ? (float)std::min(0.99, doneMin / total) : 0.f;
        const int left = std::max(1, (int)std::lround(total - doneMin));
        v.under = left <= 1 ? "About a minute left" : "About " + std::to_string(left) + " minutes left";
        F.dItems = { "Keep Using FullDex", "Stop" };
        F.dPaths = { "#hide", "#stop" };
        return;
    }
    if (j.screen == 2)
    {
        v.step = 1;
        F.dTitle = n + " Is Ready On This Mac";
        F.dMsg = "Play " + n + " as usual: it now runs as a native Mac game.";
        F.dItems = { "Done" }; F.dPaths = { "#close" };
        return;
    }
    F.dTitle = "Couldn't Finish";
    F.dMsg = j.error;
    F.dItems = { "Try Again", "Close" };
    F.dPaths = { "#again", "#close" };
}

// A row chosen in the dialog: true while it stays open.
inline bool SetupPick(const std::string& pick)
{
    SetupJob& j = SJ();
    if (pick == "#hide") { std::lock_guard<std::mutex> l(j.m); j.open = false; return false; }
    if (pick == "#stop")
    {
        // (the build stopped: every process it started ended with it)
        std::lock_guard<std::mutex> l(j.m);
        if (j.running)
        {
            j.stopped = true;
            j.error = "Stopped. Nothing was finished.";
            if (const pid_t g = j.group) kill(-g, SIGKILL);
        }
        j.open = false;
        j.told = true;
        return false;
    }
    if (pick == "#again")
    {
        {
            std::lock_guard<std::mutex> l(j.m);
            j.screen = 1;
            j.error.clear();
        }
        SetupStart("", false);
        return true;
    }
    std::lock_guard<std::mutex> l(j.m);
    j.open = false;
    if (!j.running) j.told = true;
    return false;
}
