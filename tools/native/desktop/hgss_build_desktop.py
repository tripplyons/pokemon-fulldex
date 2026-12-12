#!/usr/bin/env python3
"""hgss_build_desktop.py -- FullDex's native Pokemon HeartGold / SoulSilver (or a hack of one, such as Sacred Gold) for
a desktop computer, a standalone program linked with FullDex's own desktop kit (build_desktop_ntr_kit.py): the
Android kit's libsim, its wide overworld and battle and its bottom-screen view, on SDL2 and desktop OpenGL.

    python3 tools/native/desktop/hgss_build_desktop.py --rom ROM --work DIR --kit KIT --builder DIR [--hack]
        [--tgz FILE] [--jobs N] [--out DIR]

KIT: the folder holding hgss-heartgold/ (and hgss-soulsilver/), made by build_desktop_ntr_kit.py; its target.txt
names the system and processor, and the game is built for the same.
--builder: upstream's FullDex Native Builder 1.9 folder with hgss/ and plat/ (hgss_build.py, hgss_gen.py and the
source lists). It is copied into WORK/builder and imported from there, never changed in place.
--hack: the ROM is a hack of HeartGold or SoulSilver whose code is the clean game's but for its Poke Mart lists:
the clean check is left out and tools/native/hacks/hgss/hgss_hack.py takes the hack's lists from the ROM's ARM9.

The game's code gets the Android build's changes (hgss_build_android.py: the vblank repeat, FullDex's function watch
from hgss_watch.py, which FullDex's view picks its layouts by) and the shared 64-bit HGSS fixes
(tools/native/hgss_fixes.py: native-size WM buffers, NULL BG pointer guards, +0x80000 sound heap, word-rounded
MIi_CpuClearFast, and Fly cut-in sprite cleanup). The DS registers' layout is checked with nm after the link.

The result is WORK/out/fulldex-native-<game>/ (or OUT/...): the program, firmware.bin, roms.txt. Start it in that
folder with FULLDEX_ROM and FULLDEX_SAVE set; run_headless.py in this folder does that with no window.
Prints "done <folder>" and exits 0.
"""
import argparse, concurrent.futures, hashlib, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
ANDROID_DIR = os.path.join(REPO, "tools", "android", "native")
NATIVE_DIR = os.path.join(REPO, "tools", "native")
HACKS = os.path.join(NATIVE_DIR, "hacks", "hgss")
MAC_FRAMEWORKS = ["Cocoa", "IOKit", "CoreAudio", "AudioToolbox", "ForceFeedback", "Carbon", "Metal", "GameController",
                  "CoreHaptics", "CoreVideo", "QuartzCore", "OpenGL"]


def say(s):
    print(s, flush=True)


def read_target(K):
    t = {}
    for line in open(os.path.join(K, "target.txt")):
        if "=" in line:
            k, v = line.strip().split("=", 1)
            t[k] = v
    return t


def target_flags(t):
    if t["os"] == "macos":
        return ["-arch", t["arch"], "-mmacosx-version-min=11.0"]
    return ["-fPIC"]


def flags(tree, pin, K, game, t):
    """the flags of the tree's own Linux build (as upstream's hgss_build_mac.py has them), pointed at this tree and
    the desktop kit, with the kit's own defines (target.txt)"""
    S = os.path.join(K, "inc", "subprojects"); B = os.path.join(K, "inc", "build", "subprojects"); D = os.path.join(K, "inc", "deps")
    # (_FORTIFY_SOURCE off: Apple's headers make sprintf and the like macros, which the game's own declarations break)
    f = target_flags(t) + ["-O2", "-g0", "-Wno-everything", "-Werror=return-type", "-D_FORTIFY_SOURCE=0", "-I" + tree]
    for d in ("port", "port/shim", "gen", "src", "include", "include/library"):
        f.append("-I" + os.path.join(tree, d))
    f.append("-I" + os.path.join(pin, "files"))
    f.append("-I" + os.path.join(tree, "libinc"))
    f += ["-I" + os.path.join(B, "libntr", "gen"), "-I" + os.path.join(S, "libntr", "gen"),
          "-I" + os.path.join(S, "libntr", "include"), "-I" + os.path.join(S, "libntrsystem", "include"),
          "-I" + os.path.join(S, "libntrwifi", "include"), "-I" + os.path.join(S, "libntrdwc", "include"),
          "-I" + os.path.join(S, "libntrdwc", "include", "gs"), "-I" + os.path.join(S, "libntrdwc", "include", "base"),
          "-I" + os.path.join(S, "libvct", "include"), "-I" + os.path.join(B, "libntr", "gen", "nitro", "fx"),
          "-I" + D, "-I" + os.path.join(D, "SDL2")]
    f += ("-D_FILE_OFFSET_BITS=64 -D_REENTRANT -DLINK_PPWLOBBY -DSDK_CW_FORCE_EXPORT_SUPPORT -DSDK_TS -DSDK_4M "
          "-DSDK_FINALROM -DNNS_FINALROM -DSDK_VERSION_MAJOR=4UL -DPLATFORM_PC=1 -DFULLDEX_NTR=1 -DENGLISH "
          "-DGAME_REMASTER=0 -DPM_KEEP_ASSERTS -std=gnu11").split() + t["defs"].split()
    f.append("-DHEARTGOLD" if game == "heartgold" else "-DSOULSILVER")
    f += ["-include", os.path.join(tree, "port", "fd_hg_prefix.h"), "-fsigned-char", "-fms-extensions",
          "-fno-strict-aliasing", "-fwrapv"]
    return f


def kit_hash(K):
    kh = hashlib.sha1()
    inc = os.path.join(K, "inc")
    for d, dirs, files in sorted(os.walk(inc)):
        dirs.sort()
        for n in sorted(files):
            p = os.path.join(d, n)
            kh.update(os.path.relpath(p, inc).encode() + b"\0")
            with open(p, "rb") as fh:
                kh.update(fh.read())
    return kh.hexdigest()


def compile_game(work, tree, pin, K, game, t, cc, jobs, hgss_build, hgss_watch):
    hgss_build.step("compile")
    watch_c = os.path.join(work, "fd_watch.c")
    names, sections, missing = hgss_watch.patch(tree, watch_c)
    say("function watch: %d entries%s" % (len(names), (", not in this tree: " + " ".join(missing)) if missing else ""))
    data = os.path.dirname(os.path.abspath(hgss_build.__file__))
    srcs = [l.strip() for l in open(os.path.join(data, "hgss_sources_%s.txt" % game)) if l.strip()]
    fl = flags(tree, pin, K, game, t)
    log = os.path.join(work, "compile_desktop_%s.log" % game)
    # (objects of other flags, another watch or other kit headers kept apart: the kit's headers hold code too)
    key = hashlib.sha1(("\0".join(fl) + "\0" + "\0".join(names) + hgss_watch.HOOK_H + kit_hash(K)).encode()).hexdigest()[:10]
    out = os.path.join(work, "obj_desktop_%s_%s_%s_%s" % (t["os"], t["arch"], game, key))
    os.makedirs(out, exist_ok=True)

    def one(rel):
        src = os.path.join(tree, rel); obj = os.path.join(out, rel.replace("/", "_") + ".o")
        if os.path.exists(obj) and os.path.getmtime(obj) > os.path.getmtime(src):
            return rel, 0, b"", obj
        extra = hgss_watch.watch_flags(work, names, sections, rel)
        r = subprocess.run([cc] + fl + extra + ["-c", src, "-o", obj], cwd=tree, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        return rel, r.returncode, r.stdout, obj
    bad, objs = [], []
    with concurrent.futures.ThreadPoolExecutor(max(1, jobs)) as ex, open(log, "wb") as lg:
        for n, (rel, rc, msg, obj) in enumerate(ex.map(one, srcs), 1):
            if msg:
                lg.write(("--- %s\n" % rel).encode() + msg)
            if rc:
                bad.append(rel)
            objs.append(obj)
            if n % 100 == 0 or n == len(srcs):
                say("compiled %d of %d" % (n, len(srcs)))
    if bad:
        hgss_build.fail("the game's code did not compile (%d files, first %s), see %s" % (len(bad), bad[0], log))
    watch_o = os.path.join(out, "fd_watch.o")
    r = subprocess.run([cc] + fl + ["-c", watch_c, "-o", watch_o], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if r.returncode:
        hgss_build.fail("fd_watch.c did not compile: %s" % r.stdout.decode(errors="replace"))
    objs.append(watch_o)
    # the GBA cartridge's header and save counter: named by the game, never defined (hgss_build_mac.py's stub).
    # (Weak: on Linux the generated main_menu_bss_typed.c defines both, and GNU ld refuses a second definition.)
    stub = os.path.join(out, "fd_agb_stub.c")
    with open(stub, "w") as f:
        f.write("__attribute__((weak)) unsigned char gPmAgbRomHeader[4096] __attribute__((aligned(16)));\n"
                "__attribute__((weak)) unsigned int gPmAgbSaveCounter;\n")
    subprocess.check_call([cc] + target_flags(t) + ["-c", stub, "-o", stub + ".o"])
    objs.append(stub + ".o")
    return objs


def link(work, objs, K, game, t, cxx, hgss_build):
    """the program. No dead stripping: libsim's DS registers (sim_vars.c, -fno-common) stay whole and in order."""
    hgss_build.step("link")
    name = "fulldex-native-" + game
    order = [n for n in open(os.path.join(K, "lib", "order.txt")).read().split() if not n.startswith("GAME:")]
    libs = [os.path.join(K, "lib", n) for n in order]
    out = os.path.join(work, "out-desktop", name)
    os.makedirs(out, exist_ok=True)
    rsp = os.path.join(work, "objs_desktop_%s.rsp" % game)
    with open(rsp, "w") as f:
        f.write("\n".join('"%s"' % o for o in objs) + "\n")
    exe = os.path.join(out, name)
    crt0 = os.path.join(K, "obj", "ntr_crt0.o")
    sdl, enet = os.path.join(K, "lib", "libSDL2.a"), os.path.join(K, "lib", "libenet.a")
    if t["os"] == "macos":
        fw = []
        for f in MAC_FRAMEWORKS:
            fw += ["-framework", f]
        # (The view's weak references, such as g_fdWatchGame that only Platinum's watch defines, may stay undefined:
        # ld64 wants each named with -U, where GNU ld leaves a weak undefined symbol at 0 by itself.)
        weak = []
        r = subprocess.run(["nm", "-m", os.path.join(K, "lib", "libfdview.a")], stdout=subprocess.PIPE,
                           stderr=subprocess.DEVNULL, universal_newlines=True).stdout
        for l in r.splitlines():
            if "(undefined) weak external" in l:
                weak += ["-Wl,-U," + l.split()[-1]]
        cmd = [cxx] + target_flags(t) + ["-o", exe, crt0, "@" + rsp] + libs + [sdl, enet] + fw + \
              ["-liconv", "-lm", "-lpthread"] + sorted(set(weak))
    else:
        cmd = [cxx, "-o", exe, crt0, "@" + rsp, "-Wl,--start-group"] + libs + [enet, "-Wl,--end-group", sdl] + \
              ["-ldl", "-lpthread", "-lm", "-lrt"]
    log = os.path.join(work, "link_desktop_%s.log" % game)
    with open(log, "w") as lg:
        r = subprocess.run(cmd, stdout=lg, stderr=subprocess.STDOUT, cwd=work)
    if r.returncode:
        hgss_build.fail("the link failed, see %s:\n%s" % (log, open(log).read()[-3000:]))
    if t["os"] == "macos":
        subprocess.check_call(["codesign", "--force", "--sign", "-", exe], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return out, exe


def check_layout(exe, K):
    """Verify the linked program's DS register and palette layout (shared with Android and Platinum builds)."""
    if HERE not in sys.path:
        sys.path.insert(0, HERE)
    import build_desktop_ntr_kit as dk
    libntr_dir = os.path.join(K, "inc", "subprojects", "libntr")
    bad = dk.check_hw_layout("nm", exe, libntr_dir, whole=True)
    if bad:
        return False, bad
    return True, ["palettes back to back, 3D tables whole, I/O blocks at their DS offsets, sub engine past the sound block, sub OBJ VRAM 0x40000"]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--rom", required=True)
    ap.add_argument("--work", required=True)
    ap.add_argument("--kit", required=True, help="build_desktop_ntr_kit.py's --out (holding hgss-<game>/)")
    ap.add_argument("--builder", help="upstream's FullDex Native Builder folder (hgss/, plat/); else downloaded")
    ap.add_argument("--tgz", help="pokeheartgold-pc at the builder's pin (else downloaded)")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 2)
    ap.add_argument("--out", help="the folder to put the game's folder in (default WORK/out)")
    ap.add_argument("--hack", action="store_true", help="the ROM is a hack: no clean check, its Poke Mart lists")
    ap.add_argument("--cc", default=os.environ.get("CC", "clang"))
    ap.add_argument("--cxx", default=os.environ.get("CXX", "clang++"))
    ap.add_argument("--no-layout-check", action="store_true", help="link even when the DS register check fails")
    a = ap.parse_args()
    work = os.path.abspath(a.work); os.makedirs(work, exist_ok=True)
    rom = os.path.abspath(a.rom)
    if HERE not in sys.path:
        sys.path.insert(0, HERE)
    import build_desktop_ntr_kit as dk
    src_b = dk.get_builder(work, a.builder)
    # upstream's builder, copied so nothing is written beside the original
    b = os.path.join(work, "builder")
    if os.path.abspath(src_b) != os.path.abspath(b):
        for part in ("hgss", "plat"):
            shutil.rmtree(os.path.join(b, part), ignore_errors=True)
            shutil.copytree(os.path.join(src_b, part), os.path.join(b, part), ignore=shutil.ignore_patterns("__pycache__"))
    sys.dont_write_bytecode = True
    for p in (os.path.join(b, "plat"), os.path.join(b, "hgss"), HACKS, NATIVE_DIR, ANDROID_DIR):
        sys.path.insert(0, p)
    import hgss_build, hgss_fixes, hgss_watch, hgss_hack
    import hgss_build_android as hga       # (the game's changes for FullDex's view: patch_game)

    if a.hack:
        game, code = hgss_hack.hack_rom(rom, hgss_build, hgss_build.fail)
        known, text = hgss_hack.code_check(rom)
        say("hack code check: %s%s" % (text, "" if known else " (warning: built anyway)"))
    else:
        game, code = hgss_build.check_rom(rom)
    K = os.path.join(os.path.abspath(a.kit), "hgss-" + game)
    if not os.path.exists(os.path.join(K, "lib", "order.txt")):
        hgss_build.fail("no desktop kit at %s" % K)
    t = read_target(K)
    say("kit: %s (%s %s)" % (K, t["os"], t["arch"]))
    tree, pin = hgss_build.source(work, os.path.abspath(a.tgz) if a.tgz else None)
    hga.patch_game(tree)
    hgss_hack.apply(tree, rom if a.hack else None, hgss_build.fail)
    hgss_fixes.apply_all(tree, kit_dir=K, fail=hgss_build.fail, watch=False)
    hgss_build.gen(work, tree, pin)
    objs = compile_game(work, tree, pin, K, game, t, a.cc, a.jobs, hgss_build, hgss_watch)
    made, exe = link(work, objs, K, game, t, a.cxx, hgss_build)
    ok, lines = check_layout(exe, K)
    for l in lines:
        say("layout: %s" % l)
    if not ok and not a.no_layout_check:
        hgss_build.fail("the DS registers are not laid out as on the DS (see above)")
    for src in (os.path.join(K, "firmware.bin"), os.path.join(tree, "res", "pc_port", "dwc_nv.bin")):
        if os.path.exists(src):
            shutil.copyfile(src, os.path.join(made, "firmware.bin"))
            break
    name = os.path.basename(made)
    dst = os.path.join(os.path.abspath(a.out) if a.out else os.path.join(work, "out"), name)
    if os.path.abspath(dst) != os.path.abspath(made):
        os.makedirs(dst, exist_ok=True)
        for f in os.listdir(made):
            shutil.copy2(os.path.join(made, f), os.path.join(dst, f))
        made = dst
    with open(os.path.join(made, "roms.txt"), "w") as f:
        f.write("%s %s\n" % (code, hgss_build.code_fingerprint(rom)))
    r = subprocess.run(["file", "-b", os.path.join(made, name)], stdout=subprocess.PIPE, universal_newlines=True)
    say("program: %s" % r.stdout.strip())
    say("done %s" % made)


if __name__ == "__main__":
    main()
