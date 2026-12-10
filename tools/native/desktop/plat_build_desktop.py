#!/usr/bin/env python3
"""plat_build_desktop.py -- FullDex's native Pokemon Platinum (or a hack of it, such as Renegade Platinum 1.3.0) for a
desktop computer, a standalone program linked with FullDex's own desktop kit (build_desktop_ntr_kit.py --games
platinum): the Android kit's libsim, FullDex's wide overworld and battle and its bottom-screen view (libfdview from
ntr_view.cpp, its Platinum branch), on SDL2 and desktop OpenGL.

    python3 tools/native/desktop/plat_build_desktop.py --rom ROM --work DIR --kit KIT [--builder DIR] [--hack]
        [--tgz FILE] [--metang-tgz FILE] [--jobs N] [--out DIR]

KIT: the folder holding plat/, made by build_desktop_ntr_kit.py; its target.txt names the system and processor, and
the game is built for the same.
--builder: upstream's FullDex Native Builder with plat/ and hgss/ (plat_build.py, plat_gen.py, plat-fulldex.patch,
plat_flags_linux.json, plat_sources_linux.txt, hgss_build.py): the Mac builder 1.9.1 or the Linux one 1.9. It is
copied into WORK/builder and imported from there, never changed in place. Without --builder, the Mac builder 1.9.1
is downloaded into WORK (with HTTP Range resume, its SHA-256 checked).
--hack: the ROM is a hack of Platinum. The clean check is left out; the hack's code changes come from
tools/native/hacks/plat, and the game reads the hack's other tables from the ROM as it starts (FD_HackDataInit).

What is target-neutral comes from tools/android/native/plat_build_android.py, imported, not copied: the hack's ROM
check (hack_rom) and code changes (apply_hack), the Wi-Fi Plaza stubs (ppw_glue), the kit header hash for the object
cache (kit_inc_hash); the function watch is plat_watch.py's (57 PtFuncs, g_fdWatchGame = "platinum"), which turns on
the view's Platinum branch (FULLDEX_RPV_VIEW in ntr_view.cpp). The compile flags are the Linux build's
(plat_flags_linux.json) for the kit's target; the trainer AI script is made local-label-clean for Apple's assembler as
upstream's plat_build_mac.py does. The DS registers' layout is checked with nm after the link
(hgss_build_desktop.check_layout).

The result is WORK/out/fulldex-native-platinum/ (or OUT/...): the program, header.bin, language.csv, firmware.bin,
roms.txt. Start it in that folder with FULLDEX_ROM and FULLDEX_SAVE set; run_headless.py in this folder does that with
no window. Prints "step: <name>" before each step and "done <folder>" at the end; exit 0.
"""
import argparse, concurrent.futures, hashlib, json, os, re, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
ANDROID_DIR = os.path.join(REPO, "tools", "android", "native")
NAME = "fulldex-native-platinum"

sys.dont_write_bytecode = True
sys.path.insert(0, HERE)
import build_desktop_ntr_kit as dk     # (download_resumable, get_builder)
import hgss_build_desktop as hgd       # (read_target, target_flags, check_layout, MAC_FRAMEWORKS)


def say(s):
    print(s, flush=True)


def die(s):
    say("error: %s" % s)
    sys.exit(1)


def resumable_fetch(plat_build):
    """Replace plat_build.fetch (single urlretrieve) with HTTP Range resume."""
    def fetch(url, dst):
        if os.path.exists(dst):
            return
        if not dk.download_resumable(url, dst + ".part"):
            die("the download of %s did not finish" % url)
        os.replace(dst + ".part", dst)
    plat_build.fetch = fetch


def flag_sets(tree, K, t, data):
    """the Linux build's compile flags (plat_flags_linux.json, tree-relative), pointed at this tree and the desktop
    kit, with the kit's target and defines; each set's archive (the game's lib/ parts) or None for the program's own"""
    P = os.path.join(K, "inc"); D = os.path.join(K, "inc", "deps")
    # (_FORTIFY_SOURCE off: Apple's headers make sprintf and the like macros, which the game's own declarations break)
    base = hgd.target_flags(t) + ["-w", "-g0", "-O2", "-D_FORTIFY_SOURCE=0"] + t["defs"].split()
    out = []
    for fs in json.load(open(os.path.join(data, "plat_flags_linux.json"))):
        f = list(base); archive = None
        for x in fs:
            if x in ("-g", "-DSDK_X86", "-DSDK_CODE_X86", "-fno-sanitize=undefined", "-fPIC") or x.startswith("-O"):
                continue
            if x.startswith("-I@T/"):
                rel = x[5:]
                if rel.startswith("build_nx/lib/") and rel.endswith(".a.p") and archive is None:
                    archive = os.path.basename(rel)[:-4]
                if rel.startswith("subprojects/"):
                    x = "-I" + os.path.join(P, rel)
                elif rel.startswith("build_nx/subprojects/"):
                    x = "-I" + os.path.join(P, "build", rel[len("build_nx/"):])
                else:
                    x = "-I" + os.path.join(tree, rel)
            elif x.startswith("-I@X/"):
                x = "-I" + (os.path.join(D, "SDL2") if x.rstrip("/").endswith("SDL2") else D)
            elif x == "@PCH":
                x = os.path.join(tree, "include", "pch", "global_pch.h")
            f.append(x)
        out.append((f, archive))
    return out


def apple_local_labels(t):
    """(upstream's plat_build_mac.py) the trainer AI script's labels made assembler-local (L_...), so that their
    differences, which the script's tables divide, are numbers in a Mach-O object; its global names stay"""
    glob = set(re.findall(r"^\s*\.glob(?:a)?l\s+([A-Za-z_][\w.]*)", t, re.M))
    names = [n for n in set(re.findall(r"^\s*([A-Za-z_][\w.]*):", t, re.M)) if n not in glob and not n.startswith("L")]
    if not names:
        return t
    pat = re.compile(r"(?<![\w.])(" + "|".join(re.escape(n) for n in sorted(names, key=len, reverse=True)) + r")(?![\w])")
    return pat.sub(lambda m: "L_" + m.group(1), t)


def compile_game(work, tree, K, t, cc, cxx, jobs, pba, plat_watch):
    # FullDex's function watch (plat_watch.py): turns on the view's Platinum branch (g_fdWatchGame = "platinum")
    watch_c = os.path.join(work, "fd_watch.c")
    names, missing = plat_watch.patch(tree, watch_c)
    say("function watch: %d entries%s" % (len(names), (", not in this tree: " + " ".join(missing)) if missing else ""))
    pba.step("compile")
    srcs = [l.split(None, 1) for l in open(os.path.join(pba.PLAT_DATA, "plat_sources_linux.txt")) if l.strip()]
    srcs = [(int(k), r.strip()) for k, r in srcs]
    sets = flag_sets(tree, K, t, pba.PLAT_DATA)
    glue = pba.ppw_glue(work)
    main = next(k for k, s in enumerate(sets) if s[1] is None)
    mark = os.path.join(tree, pba.HACK_MARK)
    hk = open(mark).read() if os.path.exists(mark) else ""
    # (objects of other flags, other kit headers, another watch or another hack's tree kept apart)
    key = hashlib.sha1(("\0".join("\0".join(f) for f, _ in sets) + "\0" + pba.kit_inc_hash(K) + "\0" + hk + "\0" +
                        plat_watch.key() + cc + cxx).encode()).hexdigest()[:10]
    out = os.path.join(work, "obj_desktop_%s_%s_%s" % (t["os"], t["arch"], key))
    os.makedirs(out, exist_ok=True)
    log = os.path.join(work, "compile_desktop.log")

    def one(item):
        k, rel = item
        src = rel if os.path.isabs(rel) else os.path.join(tree, rel)
        obj = os.path.join(out, os.path.basename(rel) if os.path.isabs(rel) else rel.replace("/", "_")) + ".o"
        if os.path.exists(obj) and os.path.getmtime(obj) > os.path.getmtime(src):
            return rel, 0, b"", obj
        c = [cxx, "-std=c++17", "-D_LIBCPP_DISABLE_AVAILABILITY"] if rel.endswith(".cpp") else [cc]
        extra = ["-DLINK_PPWLOBBY", "-std=c99"] if src == glue else []
        r = subprocess.run(c + sets[k][0] + extra + ["-c", src, "-o", obj], cwd=os.path.join(tree, "build_nx"),
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        return rel, r.returncode, r.stdout, obj
    items = srcs + [(main, glue), (main, watch_c)]
    kof = {r: k for k, r in items}
    bad, groups = [], {}
    with concurrent.futures.ThreadPoolExecutor(max(1, jobs)) as ex, open(log, "wb") as lg:
        for n, (rel, rc, msg, obj) in enumerate(ex.map(one, items), 1):
            if msg:
                lg.write(("--- %s\n" % rel).encode() + msg)
            if rc:
                bad.append(rel)
            groups.setdefault(sets[kof[rel]][1], []).append(obj)
            if n % 100 == 0 or n == len(items):
                say("compiled %d of %d" % (n, len(items)))
    if bad:
        pba.fail("the game's code did not compile (%d files, first %s), see %s" % (len(bad), bad[0], log))
    # the trainer AI's script: the C preprocessor over it, then the assembler
    ss = os.path.join(out, "trainer_ai_script.ss"); ai = os.path.join(out, "trainer_ai_script.o")
    if not os.path.exists(ai):
        inc = ["-I" + os.path.join(tree, d) for d in ("asm", "build_nx", "include")]
        mac = t["os"] == "macos"
        pba.run([cc] + hgd.target_flags(t) + ["-E", "-x", "c", "-D__ASSEMBLER__"] +
                (["-DgTrainerAITable=_gTrainerAITable"] if mac else []) + inc +
                [os.path.join(tree, "src", "battle", "trainer_ai", "script.s"), "-o", ss], log)
        if mac:   # (a Mac's symbols start with _, it has no ELF stack note, and its labels must be local)
            s = open(ss).read()
            s = "\n".join(l for l in s.split("\n") if "GNU-stack" not in l)
            open(ss, "w").write(apple_local_labels(s))
        pba.run([cc] + hgd.target_flags(t) + ["-c", "-x", "assembler", ss, "-o", ai] + inc, log)
    return groups, ai


def link(work, groups, ai, K, t, cxx, pba):
    """the program: the program's own objects, the game's libraries as archives (as upstream's Mac build makes them),
    the kit's archives, SDL2 and enet. No dead stripping: libsim's DS registers stay whole and in order."""
    pba.step("link")
    log = os.path.join(work, "link_desktop.log")
    arch = []
    adir = os.path.join(work, "lib_desktop"); os.makedirs(adir, exist_ok=True)
    for name, objs in sorted((n, o) for n, o in groups.items() if n is not None):
        a = os.path.join(adir, name + ".a")
        if os.path.exists(a):
            os.remove(a)
        pba.run(["ar", "rcs", a] + sorted(objs), log)
        arch.append(a)
    order = [n for n in open(os.path.join(K, "lib", "order.txt")).read().split() if not n.startswith("GAME:")]
    libs = [os.path.join(K, "lib", n) for n in order]
    out = os.path.join(work, "out-desktop", NAME)
    os.makedirs(out, exist_ok=True)
    rsp = os.path.join(work, "objs_desktop.rsp")
    with open(rsp, "w") as f:
        f.write("\n".join('"%s"' % o for o in sorted(groups.get(None, [])) + [ai]) + "\n")
    exe = os.path.join(out, NAME)
    crt0 = os.path.join(K, "obj", "ntr_crt0.o")
    sdl, enet = os.path.join(K, "lib", "libSDL2.a"), os.path.join(K, "lib", "libenet.a")
    if t["os"] == "macos":
        fw = []
        for f in hgd.MAC_FRAMEWORKS:
            fw += ["-framework", f]
        # (the view's weak references that this game does not define, each named with -U for ld64)
        weak = []
        r = subprocess.run(["nm", "-m", os.path.join(K, "lib", "libfdview.a")], stdout=subprocess.PIPE,
                           stderr=subprocess.DEVNULL, universal_newlines=True).stdout
        for l in r.splitlines():
            if "(undefined) weak external" in l:
                weak += ["-Wl,-U," + l.split()[-1]]
        cmd = [cxx] + hgd.target_flags(t) + ["-o", exe, crt0, "@" + rsp] + arch + libs + [sdl, enet] + fw + \
              ["-liconv", "-lm", "-lpthread"] + sorted(set(weak))
    else:
        cmd = [cxx, "-o", exe, crt0, "@" + rsp, "-Wl,--start-group"] + arch + libs + [enet, "-Wl,--end-group", sdl] + \
              ["-ldl", "-lpthread", "-lm", "-lrt"]
    with open(log, "a") as lg:
        r = subprocess.run(cmd, stdout=lg, stderr=subprocess.STDOUT, cwd=work)
    if r.returncode:
        pba.fail("the link failed, see %s:\n%s" % (log, open(log).read()[-3000:]))
    if t["os"] == "macos":
        subprocess.check_call(["codesign", "--force", "--sign", "-", exe], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return out, exe


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--rom", required=True)
    ap.add_argument("--work", required=True)
    ap.add_argument("--kit", required=True, help="build_desktop_ntr_kit.py's --out (holding plat/)")
    ap.add_argument("--builder", help="upstream's FullDex Native Builder folder (plat/, hgss/); else downloaded")
    ap.add_argument("--tgz", help="pokeplatinum at the builder's pin (else downloaded)")
    ap.add_argument("--metang-tgz", help="metang at its tag (else downloaded)")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 2)
    ap.add_argument("--out", help="the folder to put the game's folder in (default WORK/out)")
    ap.add_argument("--hack", action="store_true", help="the ROM is a hack: no clean check, its code changes applied")
    ap.add_argument("--cc", default=os.environ.get("CC", "clang"))
    ap.add_argument("--cxx", default=os.environ.get("CXX", "clang++"))
    ap.add_argument("--no-layout-check", action="store_true", help="keep the program when the DS register check fails")
    a = ap.parse_args()
    work = os.path.abspath(a.work); os.makedirs(work, exist_ok=True)
    rom = os.path.abspath(a.rom)
    src_b = dk.get_builder(work, a.builder)
    # upstream's builder, copied so nothing is written beside the original
    b = os.path.join(work, "builder")
    if os.path.abspath(src_b) != os.path.abspath(b):
        for part in ("hgss", "plat"):
            shutil.rmtree(os.path.join(b, part), ignore_errors=True)
            shutil.copytree(os.path.join(src_b, part), os.path.join(b, part), ignore=shutil.ignore_patterns("__pycache__"))
    for p in (os.path.join(b, "hgss"), os.path.join(b, "plat"), ANDROID_DIR):
        sys.path.insert(0, p)
    import plat_build
    import plat_build_android as pba   # (the target-neutral parts: hack_rom, apply_hack, ppw_glue, kit_inc_hash)
    import plat_watch
    resumable_fetch(plat_build)

    K = os.path.join(os.path.abspath(a.kit), "plat")
    if not os.path.exists(os.path.join(K, "lib", "order.txt")):
        pba.fail("no desktop kit at %s" % K)
    t = hgd.read_target(K)
    say("kit: %s (%s %s)" % (K, t["os"], t["arch"]))
    code = (pba.hack_rom if a.hack else pba.check_rom)(rom)
    tree = plat_build.source(work, os.path.abspath(a.tgz) if a.tgz else None,
                             os.path.abspath(a.metang_tgz) if a.metang_tgz else None)
    pba.apply_hack(tree, rom if a.hack else None)
    plat_build.gen(tree)
    groups, ai = compile_game(work, tree, K, t, a.cc, a.cxx, a.jobs, pba, plat_watch)
    made, exe = link(work, groups, ai, K, t, a.cxx, pba)
    ok, lines = hgd.check_layout(exe, K)
    for l in lines:
        say("layout: %s" % l)
    if not ok and not a.no_layout_check:
        pba.fail("the DS registers are not laid out as on the DS (see above)")
    for f, dst in (("res/pc_port/header.bin", "header.bin"), ("language.csv", "language.csv")):
        shutil.copyfile(os.path.join(tree, f), os.path.join(made, dst))
    fw = os.path.join(K, "firmware.bin")
    shutil.copyfile(fw if os.path.exists(fw) else os.path.join(tree, "res", "pc_port", "dwc_nv.bin"),
                    os.path.join(made, "firmware.bin"))
    dst = os.path.join(os.path.abspath(a.out) if a.out else os.path.join(work, "out"), NAME)
    if os.path.abspath(dst) != os.path.abspath(made):
        os.makedirs(dst, exist_ok=True)
        for f in os.listdir(made):
            if os.path.exists(os.path.join(dst, f)):
                os.remove(os.path.join(dst, f))   # (a signed program copied over a running one is killed by macOS)
            shutil.copy2(os.path.join(made, f), os.path.join(dst, f))
        made = dst
    with open(os.path.join(made, "roms.txt"), "w") as f:
        f.write("%s %s\n" % (code, pba.code_fingerprint(rom)))
    r = subprocess.run(["file", "-b", os.path.join(made, NAME)], stdout=subprocess.PIPE, universal_newlines=True)
    say("program: %s" % r.stdout.strip())
    say("done %s" % made)


if __name__ == "__main__":
    main()
