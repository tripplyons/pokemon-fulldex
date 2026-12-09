#!/usr/bin/env python3
"""plat_build_android.py -- FullDex's native Pokemon Platinum for Android phones and tablets (Put On My Phone), built on
the player's PC from their ROM.

The same game as plat_build_ios.py makes for iPhones, from the same parts (the player's ROM, cybervisi0n's
pokeplatinum at the pin with FullDex's changes, the headers plat_gen.py makes), compiled for arm64 Android with
LLVM's clang (the Windows kit's llvm-mingw) and the Android NDK's headers and libraries (the kit's android-ndk: its
sysroot's include, the C++ library and the system libraries' link stubs), and linked by ld.lld with the Android kit
(android-kit/plat: libntr and its libraries for Android on OpenGL ES with the on-screen buttons, made with the NDK by
mac_ntr_kit.py's android mode) into a shared library that uses FullDex for Android's own SDL2 (libSDL2.so).

    plat_build_android.py --rom PATH --work DIR --kit DIR --ndk DIR --clang EXE --lld EXE
                          [--tgz F] [--metang-tgz F] [--jobs N] [--out DIR]

The game is a folder: fulldex-native-platinum.so (FullDex calls its ntr_main), header.bin, language.csv,
firmware.bin, roms.txt. Prints "step: <name>" before each step and "done <folder>" at the end; "error: <what>" and a
non-zero exit when something fails.
"""
import argparse, concurrent.futures, glob, json, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import plat_build
from plat_build import check_rom, source, gen          # (the same ROM check, source and headers as the Switch's)
from hgss_build import code_fingerprint, step, fail, run
PLAT_DATA = HERE if os.path.exists(os.path.join(HERE, "plat_flags_linux.json")) else os.path.dirname(os.path.abspath(plat_build.__file__))

NAME = "fulldex-native-platinum"
API = "24"
TARGET = "--target=aarch64-linux-android" + API
DEFS = ["-DSDK_AARCH64", "-DSDK_BUILD_ANDROID", "-DSIM_GLES", "-DFD_TOUCHPAD", "-fPIC"]
EXE = ".exe" if os.name == "nt" else ""


def ndk_parts(ndk):
    """the NDK's parts the build takes: its sysroot (headers, C++ library, link stubs) and runtime archives;
    works with both the stripped Windows-kit layout (ndk/sysroot, ndk/rt) and a full Android NDK installation"""
    sysroot = os.path.join(ndk, "sysroot")
    if os.path.isdir(sysroot):
        rt = os.path.join(ndk, "rt")
        unwind = os.path.join(rt, "libunwind.a")
        builtins = os.path.join(rt, "libclang_rt.builtins-aarch64-android.a")
    else:
        tcs = glob.glob(os.path.join(ndk, "toolchains", "llvm", "prebuilt", "*"))
        if not tcs:
            fail("no NDK sysroot or LLVM toolchain under %s" % ndk)
        tc = tcs[0]
        sysroot = os.path.join(tc, "sysroot")
        clang_linux = glob.glob(os.path.join(tc, "lib", "clang", "*", "lib", "linux"))
        if not clang_linux:
            fail("no clang runtime libraries under %s" % tc)
        unwind = os.path.join(clang_linux[0], "aarch64", "libunwind.a")
        builtins = os.path.join(clang_linux[0], "libclang_rt.builtins-aarch64-android.a")
    lib = os.path.join(sysroot, "usr", "lib", "aarch64-linux-android")
    return {"sysroot": sysroot, "lib": lib, "api": os.path.join(lib, API), "unwind": unwind, "builtins": builtins}


def flag_sets(tree, kit, ndk):
    """the Linux build's compile flags (plat_flags_linux.json, tree-relative), pointed at this tree and the Android kit;
    each set's archive (the game's lib/ parts) or None for the program's own objects"""
    P = os.path.join(kit, "inc"); D = os.path.join(kit, "inc", "deps")
    base = [TARGET, "--sysroot=" + ndk_parts(ndk)["sysroot"], "-w", "-g0", "-O2"] + DEFS
    out = []
    for fs in json.load(open(os.path.join(PLAT_DATA, "plat_flags_linux.json"))):
        f = list(base); archive = None
        for x in fs:
            if x in ("-g", "-DSDK_X86", "-DSDK_CODE_X86", "-fno-sanitize=undefined") or x.startswith("-O"):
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


def compile_game(work, tree, kit, ndk, clang, jobs):
    step("compile")
    clangxx = os.path.join(os.path.dirname(clang), "clang++" + EXE)
    if not os.path.exists(clangxx):
        clangxx = clang
    srcs = [l.split(None, 1) for l in open(os.path.join(PLAT_DATA, "plat_sources_linux.txt")) if l.strip()]
    srcs = [(int(k), r.strip()) for k, r in srcs]
    sets = flag_sets(tree, kit, ndk)
    glue = os.path.join(PLAT_DATA, "fd_ppw_linux.c")
    main = next(k for k, s in enumerate(sets) if s[1] is None)
    out = os.path.join(work, "obj_android"); os.makedirs(out, exist_ok=True)
    log = os.path.join(work, "compile_android.log")
    def one(item):
        k, rel = item
        src = rel if os.path.isabs(rel) else os.path.join(tree, rel)
        obj = os.path.join(out, os.path.basename(rel) if os.path.isabs(rel) else rel.replace("/", "_")) + ".o"
        if os.path.exists(obj) and os.path.getmtime(obj) > os.path.getmtime(src):
            return rel, 0, b"", obj
        cc = [clangxx, "-x", "c++", "-std=c++17", "-stdlib=libc++"] if rel.endswith(".cpp") else [clang]
        extra = ["-DLINK_PPWLOBBY", "-std=c99"] if src == glue else []
        r = subprocess.run(cc + sets[k][0] + extra + ["-c", src, "-o", obj], cwd=os.path.join(tree, "build_nx"),
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        return rel, r.returncode, r.stdout, obj
    items = srcs + [(main, glue)]
    bad = []; objs = []
    with concurrent.futures.ThreadPoolExecutor(max(1, jobs)) as ex, open(log, "wb") as lg:
        for n, (rel, rc, msg, obj) in enumerate(ex.map(one, items), 1):
            if msg: lg.write(("--- %s\n" % rel).encode() + msg)
            if rc: bad.append(rel)
            objs.append(obj)
            if n % 10 == 0 or n == len(items):
                print("compiled %d of %d" % (n, len(items)), flush=True)
    if bad:
        fail("the game's code did not compile (%d files, first %s), see %s" % (len(bad), bad[0], log))
    # the trainer AI's script: the C preprocessor over it, then the assembler
    ss = os.path.join(out, "trainer_ai_script.ss"); ai = os.path.join(out, "trainer_ai_script.o")
    if not os.path.exists(ai):
        inc = ["-I" + os.path.join(tree, d) for d in ("asm", "build_nx", "include")]
        run([clang, TARGET, "-E", "-x", "c", "-D__ASSEMBLER__"] + inc + [os.path.join(tree, "src", "battle", "trainer_ai", "script.s"), "-o", ss], log)
        run([clang, TARGET, "-c", "-x", "assembler", ss, "-o", ai] + inc, log)
    return objs + [ai]


def link_so(work, objs, kit, ndk, clang, lld, name, log, extra=()):
    """the shared library: the game's objects, the kit's archives, the NDK's C++ library and runtime, Android's C
    library and FullDex's SDL2 (both as the phone has them), every name found now (--no-undefined)"""
    n = ndk_parts(ndk)
    libs = [os.path.join(kit, "lib", x) for x in open(os.path.join(kit, "lib", "order.txt")).read().split() if not x.startswith("GAME:")]
    rsp = os.path.join(work, name + ".rsp")
    open(rsp, "w").write("\n".join('"%s"' % o.replace("\\", "/") for o in objs) + "\n")
    out = os.path.join(work, "out-android", name); os.makedirs(out, exist_ok=True)
    made = os.path.join(out, name + ".so")
    # (only ntr_main seen from outside: nothing of the game's clashes with FullDex's own names in its process)
    vs = os.path.join(work, name + ".map")
    open(vs, "w").write("{ global: ntr_main; local: *; };\n")
    run([clang, TARGET, "-fuse-ld=lld", "--ld-path=" + lld, "-shared", "-nostdlib", "-Wl,-soname," + name + ".so",
         "-Wl,--gc-sections", "-Wl,--no-undefined", "-Wl,-z,max-page-size=16384", "-Wl,-z,common-page-size=16384",
         "-Wl,--version-script=" + vs, "-o", made, os.path.join(n["api"], "crtbegin_so.o"), "@" + rsp] + list(extra) +
        ["-Wl,--start-group"] + libs + [os.path.join(kit, "lib", "libenet.a"), "-Wl,--end-group",
         os.path.join(kit, "lib", "libSDL2.so"), os.path.join(n["lib"], "libc++_static.a"), os.path.join(n["lib"], "libc++abi.a"),
         n["unwind"], n["builtins"]] +
        [os.path.join(n["api"], l) for l in ("libc.so", "libm.so", "libdl.so", "liblog.so")] +
        [os.path.join(n["api"], "crtend_so.o")], log)
    strip = os.path.join(os.path.dirname(clang), "llvm-strip" + EXE)
    if os.path.exists(strip):
        run([strip, "--strip-unneeded", made], log)
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--rom", required=True); ap.add_argument("--work", required=True); ap.add_argument("--kit", required=True)
    ap.add_argument("--ndk", required=True); ap.add_argument("--clang", required=True); ap.add_argument("--lld", required=True)
    ap.add_argument("--tgz"); ap.add_argument("--metang-tgz")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 2)
    ap.add_argument("--out", help="the folder to put the game's folder in")
    a = ap.parse_args()
    work = os.path.abspath(a.work); os.makedirs(work, exist_ok=True); kit = os.path.abspath(a.kit)
    if not os.path.exists(os.path.join(kit, "lib", "order.txt")):
        fail("no Android kit at %s" % kit)
    code = check_rom(os.path.abspath(a.rom))
    tree = source(work, os.path.abspath(a.tgz) if a.tgz else None, os.path.abspath(a.metang_tgz) if a.metang_tgz else None)
    gen(tree)
    objs = compile_game(work, tree, kit, os.path.abspath(a.ndk), a.clang, a.jobs)
    step("link")
    made = link_so(work, objs, kit, os.path.abspath(a.ndk), a.clang, a.lld, NAME, os.path.join(work, "link_android.log"))
    shutil.copyfile(os.path.join(tree, "res", "pc_port", "header.bin"), os.path.join(made, "header.bin"))
    shutil.copyfile(os.path.join(tree, "language.csv"), os.path.join(made, "language.csv"))
    shutil.copyfile(os.path.join(tree, "res", "pc_port", "dwc_nv.bin"), os.path.join(made, "firmware.bin"))
    if a.out:
        dst = os.path.join(os.path.abspath(a.out), NAME); os.makedirs(dst, exist_ok=True)
        for f in os.listdir(made):
            shutil.copy2(os.path.join(made, f), os.path.join(dst, f))
        made = dst
    open(os.path.join(made, "roms.txt"), "w").write("%s %s\n" % (code, code_fingerprint(os.path.abspath(a.rom))))
    print("done %s" % made, flush=True)


if __name__ == "__main__":
    main()
