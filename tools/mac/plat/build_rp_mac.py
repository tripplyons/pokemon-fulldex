#!/usr/bin/env python3
"""build_rp_mac.py -- native Pokemon Platinum for this Mac from a Platinum ROM hack (Renegade Platinum 1.3.0).

One command, from the ROM to the program:

    python3 tools/mac/plat/build_rp_mac.py \
        --rom "/Users/tripp/Documents/roms/Pokemon Renegade Platinum (v1.3.0).nds" --work DIR [--out DIR]
        [--builder DIR] [--tgz F] [--metang-tgz F] [--jobs N] [--clean-rom-check]

Where the parts come from:
  - The builder is upstream's "FullDex Native Builder 1.9.1 for Mac" (plat/plat_build_mac.py, hgss/hgss_build.py and
    the prebuilt Mac kit mac-kit/<arch>/plat: libntr, SDL2 and enet for macOS). It is not in this repository.
    --builder names an unpacked copy. Without --builder the script uses WORK/FullDex-Native-Builder-1.9.1-mac and
    downloads it there when it is absent (BUILDER_URL, the same URL as frontend/native_pc_mac.h kNativeMacToolsUrl;
    the archive's SHA-256 is checked against BUILDER_SHA256).
  - The game code is cybervisi0n's pokeplatinum at the builder's pin, patched by the builder (plat-fulldex.patch).
    The builder downloads it and metang into WORK, or takes --tgz and --metang-tgz.
  - The game data is the ROM. The program reads its files from the ROM while it runs (FULLDEX_ROM).

What this script changes for a hack:
  - plat_build.check_rom accepts only the clean game (SHA-1 or code fingerprint). Here the ROM must only be a
    Platinum ROM (game code CPUE, CPUF, CPUD, CPUI or CPUS). --clean-rom-check restores upstream's check.
  - The hack's changes to compiled code and tables come from tools/native/hacks/plat (hook `apply(tree, rom)` in
    its __init__.py or apply.py), called on the patched tree before the headers are generated, when that module
    exists. A tree prepared for one ROM is not reused for another: WORK/.rom holds the ROM's SHA-1.

The output is a folder: fulldex-native-platinum (the program), header.bin, language.csv, firmware.bin. Run it with
that folder as the working folder, FULLDEX_ROM set to the ROM and FULLDEX_SAVE to the save file; see
tools/mac/plat/README.md and run_headless.py.

Prints "step: <name>" before each step and "done <folder>" at the end; "error: <what>" and a non-zero exit when
something fails.
"""
import argparse, hashlib, http.client, importlib, importlib.util, os, platform, shutil, subprocess, sys, tarfile, time, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
BUILDER_NAME = "FullDex-Native-Builder-1.9.1-mac"
BUILDER_URL = "https://github.com/mamesj/fulldex/releases/download/fulldex-native-builder-1.9.1/" + BUILDER_NAME + ".tar.xz"
BUILDER_SHA256 = "f33f90b1cc69bfd62285a6401a4b3675f19b08f9be0de52674b6b62f219c9cbb"
CODES = ["CPU" + l for l in "EFDIS"]
ARCH = "arm64" if platform.machine() == "arm64" else "x86_64"


def say(name):
    print("step: %s" % name, flush=True)


def die(what):
    print("error: %s" % what, flush=True)
    sys.exit(1)


def sha(path, kind):
    h = hashlib.new(kind)
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def rp_download(url, dst, tries=12):
    """url to dst through dst.part. A download that stops short (seen behind a proxy: the 125 MB builder 43-50 KB
    short, metang's archive IncompleteRead) goes on from the bytes it has with an HTTP Range request, or starts again
    when the server sends the whole file. Copied from tools/mac/hgss/hgss_build_mac_hack.py (sgm_download); here a
    file with no stated length (GitHub's codeload archives, chunked) counts as whole when the read ended; rp_fetch then
    checks that it is a whole gzip tar file."""
    part = dst + ".part"
    total = None
    for attempt in range(tries):
        have = os.path.getsize(part) if os.path.exists(part) else 0
        if total and have >= total:
            break
        req = urllib.request.Request(url, headers={"Range": "bytes=%d-" % have} if have else {})
        try:
            with urllib.request.urlopen(req, timeout=120) as r:
                if have and r.status != 206:
                    have = 0   # (no Range support: start again)
                if r.status == 206:
                    total = int(r.headers.get("Content-Range", "/0").rsplit("/", 1)[1] or 0) or total
                else:
                    total = int(r.headers.get("Content-Length", 0) or 0) or None
                with open(part, "ab" if have else "wb") as f:
                    while True:
                        try:
                            block = r.read(1 << 20)
                        except http.client.IncompleteRead as e:
                            # (the sandbox's proxy ends a chunked reply with no last chunk: the bytes read so far
                            # are in e.partial; with no stated length the archive check of rp_fetch decides)
                            f.write(e.partial)
                            if total:
                                raise
                            break
                        if not block:
                            break
                        f.write(block)
            if not total:
                os.replace(part, dst)
                return
        except Exception as e:
            print("download of %s stopped at %d bytes (%s), going on (try %d of %d)"
                  % (os.path.basename(dst), os.path.getsize(part) if os.path.exists(part) else 0, e, attempt + 1, tries),
                  flush=True)
            time.sleep(min(2 * (attempt + 1), 10))
    if total and os.path.exists(part) and os.path.getsize(part) >= total:
        os.replace(part, dst)
        return
    die("could not download %s in %d tries" % (url, tries))


def rp_fetch(url, dst):
    """plat_build.fetch with rp_download: pokeplatinum's and metang's archives, checked as whole gzip tar files"""
    for attempt in range(3):
        if not os.path.exists(dst):
            print("downloading %s" % url, flush=True)
            rp_download(url, dst)
        try:
            with tarfile.open(dst, "r:gz") as t:
                for _ in t:
                    pass
            return
        except (tarfile.TarError, EOFError, OSError) as e:
            print("%s is not a whole archive (%s): downloaded again" % (os.path.basename(dst), e), flush=True)
            os.remove(dst)
    die("%s: no whole archive in 3 downloads" % url)


def get_builder(work, given):
    """the unpacked Mac builder: --builder, or WORK's copy, downloaded and checked when absent"""
    say("builder")
    if given:
        b = os.path.abspath(given)
        if not os.path.exists(os.path.join(b, "plat", "plat_build_mac.py")):
            die("no plat/plat_build_mac.py in %s" % b)
        return b
    b = os.path.join(work, BUILDER_NAME)
    if os.path.exists(os.path.join(b, "plat", "plat_build_mac.py")):
        return b
    tar = os.path.join(work, BUILDER_NAME + ".tar.xz")
    if not os.path.exists(tar):
        print("downloading %s" % BUILDER_URL, flush=True)
        rp_download(BUILDER_URL, tar)
    got = sha(tar, "sha256")
    if got != BUILDER_SHA256:
        os.remove(tar)   # (the next run downloads it again)
        die("the builder archive's SHA-256 is %s, not %s" % (got, BUILDER_SHA256))
    tmp = os.path.join(work, "builder-unpack")
    shutil.rmtree(tmp, ignore_errors=True)
    os.makedirs(tmp)
    with tarfile.open(tar) as t:
        if hasattr(tarfile, "data_filter"):
            t.extractall(tmp, filter="tar")
        else:
            t.extractall(tmp)
    top = os.path.join(tmp, BUILDER_NAME)
    if not os.path.isdir(top):
        names = os.listdir(tmp)
        top = os.path.join(tmp, names[0]) if len(names) == 1 else tmp
    os.rename(top, b)
    shutil.rmtree(tmp, ignore_errors=True)
    return b


def check_hack_rom(path):
    """a Platinum ROM by its game code; its contents are not compared with the clean game's"""
    say("rom")
    if not os.path.isfile(path):
        die("no ROM at %s" % path)
    with open(path, "rb") as f:
        code = f.read(0x10)[0x0C:0x10].decode("ascii", "replace")
    if code not in CODES:
        die("this ROM is %s; the native game is Platinum (CPU*)" % code)
    return code


def hack_module():
    """tools/native/hacks/plat's hook, or None when the module is absent"""
    d = os.path.join(REPO, "tools", "native", "hacks", "plat")
    for fn in ("__init__.py", "apply.py"):
        p = os.path.join(d, fn)
        if not os.path.exists(p):
            continue
        spec = importlib.util.spec_from_file_location("fd_hack_plat_" + fn[:-3].strip("_"), p,
                                                      submodule_search_locations=[d] if fn == "__init__.py" else None)
        m = importlib.util.module_from_spec(spec)
        sys.modules[spec.name] = m
        spec.loader.exec_module(m)
        if hasattr(m, "apply"):
            return m
    return None


def hack_stamp():
    """SHA-1 of tools/native/hacks/plat's .py files: a tree is changed by one version of the module"""
    d = os.path.join(REPO, "tools", "native", "hacks", "plat")
    h = hashlib.sha1()
    for root, dirs, files in sorted(os.walk(d)):
        dirs.sort()
        for fn in sorted(files):
            if fn.endswith(".py"):
                p = os.path.join(root, fn)
                h.update(os.path.relpath(p, d).encode() + b"\0" + open(p, "rb").read())
    return h.hexdigest()


def objcopy():
    """llvm-objcopy (Homebrew's llvm, or on PATH), or None"""
    for c in (shutil.which("llvm-objcopy"), "/opt/homebrew/opt/llvm/bin/llvm-objcopy", "/usr/local/opt/llvm/bin/llvm-objcopy"):
        if c and os.path.exists(c):
            return c
    return None


def hidden_kit(work, kit):
    """a copy of the kit whose libsim makes its window through rpm_hidden.c (FULLDEX_HIDDEN=1: not shown), or the kit
    itself when llvm-objcopy is absent"""
    say("kit")
    oc = objcopy()
    if not oc:
        print("kit: no llvm-objcopy; FULLDEX_HIDDEN has no effect (brew install llvm)", flush=True)
        return kit
    dst = os.path.join(work, "kit-rpm")
    shutil.rmtree(dst, ignore_errors=True)
    shutil.copytree(kit, dst)
    tmp = os.path.join(work, "kit-rpm-sim")
    shutil.rmtree(tmp, ignore_errors=True)
    os.makedirs(tmp)
    lib = os.path.join(dst, "lib", "libsim.a")
    names = subprocess.check_output(["ar", "t", lib], universal_newlines=True).split()
    main = [n for n in names if n.endswith("sim_main.cpp.o")]
    if len(main) != 1:
        die("libsim.a has %d sim_main objects" % len(main))
    subprocess.check_call(["ar", "x", lib, main[0]], cwd=tmp)
    subprocess.check_call([oc, "--redefine-sym", "_SDL_CreateWindow=_rpm_SDL_CreateWindow",
                           "--redefine-sym", "_SDL_GL_SwapWindow=_rpm_SDL_GL_SwapWindow", main[0]], cwd=tmp)
    # sim_Input and sim_gui_pad poll events from game threads (rpm_hidden.c); sim_gui's ImGui shaders ask for GLSL
    # 4.20, which a Mac (OpenGL 4.1) does not compile, so they ask for 4.10 (same length, changed in place)
    more = []
    for suffix in ("sim_Input.cpp.o", "sim_gui_pad.cpp.o", "sim_gui.cpp.o"):
        m = [n for n in names if n.endswith("_" + suffix)]
        if len(m) != 1:
            die("libsim.a has %d %s objects" % (len(m), suffix))
        subprocess.check_call(["ar", "x", lib, m[0]], cwd=tmp)
        path = os.path.join(tmp, m[0])
        if suffix == "sim_gui.cpp.o":
            with open(path, "rb") as f:
                b = f.read()
            if b.count(b"#version 420") < 1:
                die("sim_gui.cpp.o has no #version 420")
            with open(path, "wb") as f:
                f.write(b.replace(b"#version 420", b"#version 410"))
        else:
            ren = ["--redefine-sym", "_SDL_PollEvent=_rpm_SDL_PollEvent"]
            if suffix == "sim_Input.cpp.o":  # the touch of an RPM_CTL run (rpm_ctl.c)
                ren += ["--redefine-sym", "_SDL_GetMouseState=_rpm_SDL_GetMouseState"]
            subprocess.check_call([oc] + ren + [m[0]], cwd=tmp)
        more.append(m[0])
    shim = os.path.join(tmp, "rpm_hidden.o")
    subprocess.check_call(["clang", "-arch", ARCH, "-mmacosx-version-min=11.0", "-O2", "-c",
                           os.path.join(HERE, "rpm_hidden.c"), "-o", shim])
    sdl_inc = os.path.join(dst, "inc", "deps", "SDL2")
    subprocess.check_call(["clang", "-arch", ARCH, "-mmacosx-version-min=11.0", "-O2", "-I", sdl_inc, "-c",
                           os.path.join(HERE, "rpm_ctl.c"), "-o", os.path.join(tmp, "rpm_ctl.o")])
    subprocess.check_call(["ar", "r", lib, main[0], "rpm_hidden.o", "rpm_ctl.o"] + more, cwd=tmp)
    subprocess.check_call(["ranlib", lib])
    # libSDL2: SDL_SetWindowIcon (the game's sim_icon.cpp) goes through rpm_hidden.c, which skips it when hidden
    lib = os.path.join(dst, "lib", "libSDL2.a")
    names = subprocess.check_output(["ar", "t", lib], universal_newlines=True).split()
    dyn = [n for n in names if n == "SDL_dynapi.c.o"]
    if len(dyn) != 1:
        die("libSDL2.a has %d SDL_dynapi objects" % len(dyn))
    subprocess.check_call(["ar", "x", lib, dyn[0]], cwd=tmp)
    subprocess.check_call([oc, "--redefine-sym", "_SDL_SetWindowIcon=_rpm_real_SDL_SetWindowIcon", dyn[0]], cwd=tmp)
    subprocess.check_call(["ar", "r", lib, dyn[0]], cwd=tmp)
    subprocess.check_call(["ranlib", lib])
    # libos: the arena's allocations keep their alignment and all 64 bits of the address (rpm_arena.c)
    lib = os.path.join(dst, "lib", "libos.a")
    names = subprocess.check_output(["ar", "t", lib], universal_newlines=True).split()
    arena = [n for n in names if n.endswith("os_arena.c.o")]
    if len(arena) != 1:
        die("libos.a has %d os_arena objects" % len(arena))
    subprocess.check_call(["ar", "x", lib, arena[0]], cwd=tmp)
    subprocess.check_call([oc, "--redefine-sym", "_OS_AllocFromArenaLo=_rpm_raw_OS_AllocFromArenaLo",
                           "--redefine-sym", "_OS_AllocFromArenaHi=_rpm_raw_OS_AllocFromArenaHi", arena[0]], cwd=tmp)
    subprocess.check_call(["clang", "-arch", ARCH, "-mmacosx-version-min=11.0", "-O2", "-c",
                           os.path.join(HERE, "rpm_arena.c"), "-o", os.path.join(tmp, "rpm_arena.o")])
    subprocess.check_call(["ar", "r", lib, arena[0], "rpm_arena.o"], cwd=tmp)
    subprocess.check_call(["ranlib", lib])
    # the palette memories in the order the headers assume (rpm_hwmem.s), linked in the program's start object so
    # that they take the place of libsim's common arrays
    hw = os.path.join(tmp, "rpm_hwmem.o")
    subprocess.check_call(["clang", "-arch", ARCH, "-mmacosx-version-min=11.0", "-c", "-x", "assembler",
                           os.path.join(HERE, "rpm_hwmem.s"), "-o", hw])
    crt0 = os.path.join(dst, "obj", "ntr_crt0.o")
    subprocess.check_call(["ld", "-r", "-arch", ARCH, crt0, hw, "-o", crt0 + ".new"])
    os.replace(crt0 + ".new", crt0)
    return dst


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--rom", required=True)
    ap.add_argument("--work", required=True)
    ap.add_argument("--builder", help="unpacked %s (default: WORK's copy, downloaded when absent)" % BUILDER_NAME)
    ap.add_argument("--kit", help="the Mac kit's plat folder (default: BUILDER/mac-kit/<arch>/plat)")
    ap.add_argument("--tgz", help="pokeplatinum at the builder's pin, already downloaded (GitHub's archive)")
    ap.add_argument("--metang-tgz", help="metang at its tag, already downloaded (GitHub's archive)")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 2)
    ap.add_argument("--out", help="the folder to put the program's folder in")
    ap.add_argument("--clean-rom-check", action="store_true", help="upstream's check: only the clean game")
    ap.add_argument("--no-hidden", action="store_true", help="link the kit as it is (no FULLDEX_HIDDEN)")
    ap.add_argument("--no-hack-code", action="store_true", help="do not call tools/native/hacks/plat")
    a = ap.parse_args()
    work = os.path.abspath(a.work)
    os.makedirs(work, exist_ok=True)
    rom = os.path.abspath(a.rom)

    builder = get_builder(work, a.builder)
    sys.path.insert(0, os.path.join(builder, "hgss"))
    sys.path.insert(0, os.path.join(builder, "plat"))
    import plat_build_mac as pm
    import plat_build
    plat_build.fetch = rp_fetch   # (upstream's fetch is one urlretrieve with no retry: resume and check instead)
    from hgss_build import code_fingerprint
    kit = os.path.abspath(a.kit) if a.kit else os.path.join(builder, "mac-kit", ARCH, "plat")
    if not os.path.exists(os.path.join(kit, "lib", "order.txt")):
        die("no Mac kit at %s" % kit)

    code = plat_build.check_rom(rom) if a.clean_rom_check else check_hack_rom(rom)
    if not a.no_hidden:
        kit = hidden_kit(work, kit)

    # a work folder holds one ROM's tree: the hack module changes the tree for its ROM
    rom_sha = sha(rom, "sha1")
    mark = os.path.join(work, ".rom")
    if os.path.exists(mark) and open(mark).read().strip() != rom_sha:
        for d in ("tree", "obj_mac", "out-mac"):
            shutil.rmtree(os.path.join(work, d), ignore_errors=True)
    open(mark, "w").write(rom_sha + "\n")

    tree = plat_build.source(work, os.path.abspath(a.tgz) if a.tgz else None,
                             os.path.abspath(a.metang_tgz) if a.metang_tgz else None)
    hack = None if (a.no_hack_code or a.clean_rom_check) else hack_module()
    hmark = os.path.join(tree, ".fulldex-hack-applied")
    if hack:
        stamp = hack_stamp()
        if os.path.exists(hmark) and open(hmark).read().strip() != stamp:
            # (a tree changed by another version of the hack module: start again from the archive)
            print("hack code changed: the tree is made again", flush=True)
            for d in ("tree", "obj_mac", "out-mac"):
                shutil.rmtree(os.path.join(work, d), ignore_errors=True)
            tree = plat_build.source(work, os.path.abspath(a.tgz) if a.tgz else None,
                                     os.path.abspath(a.metang_tgz) if a.metang_tgz else None)
        if not os.path.exists(hmark):
            say("hack")
            try:
                got = hack.apply(tree, rom, log=print)
            except TypeError:
                got = hack.apply(tree, rom)
            print("hack code: %s" % (got,), flush=True)
            # (the headers and every object are made again from the changed tree)
            shutil.rmtree(os.path.join(tree, "build_nx"), ignore_errors=True)
            shutil.rmtree(os.path.join(work, "obj_mac"), ignore_errors=True)
            open(hmark, "w").write(stamp + "\n")
    else:
        print("hack code: none applied (tools/native/hacks/plat has no apply hook)", flush=True)
    plat_build.gen(tree)
    groups, ai = pm.compile_game(work, tree, kit, a.jobs)
    made = pm.link(work, tree, groups, ai, kit)
    if a.out:
        dst = os.path.join(os.path.abspath(a.out), pm.NAME)
        os.makedirs(dst, exist_ok=True)
        for f in os.listdir(made):
            shutil.copy2(os.path.join(made, f), os.path.join(dst, f))
        made = dst
    fw = os.path.join(made, "firmware.bin")
    if not os.path.exists(fw):
        shutil.copyfile(os.path.join(tree, "res", "pc_port", "dwc_nv.bin"), fw)
    open(os.path.join(made, pm.NAME + ".roms.txt"), "w").write("%s %s\n" % (code, code_fingerprint(rom)))
    print("done %s" % made, flush=True)


if __name__ == "__main__":
    main()
