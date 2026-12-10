#!/usr/bin/env python3
"""plat_build_linux_hack.py -- native Pokemon Platinum for Linux from a ROM, a clean one or a hack of it.

This is a thin layer over the upstream "FullDex Native Builder 1.9 for Linux" (plat/plat_build_linux.py and the
linux-kit beside it). The builder is not in this repository: unpack FullDex-Native-Builder-1.9-linux.tar.xz and
give its folder with --builder. The steps, the work folder and the output are upstream's; this script changes
two things:

  --hack   the ROM is a hack of Platinum (Renegade Platinum 1.3.0 is the tested one). Upstream's check_rom
           accepts only the clean game's SHA-1 or code fingerprint; with --hack only the header's game code is
           checked (CPUE, CPUF, CPUD, CPUI, CPUS). The game reads its files (maps, scripts, text, Pokemon,
           trainers, encounters, marts held in scripts) from the ROM while it runs, so that data is the hack's.
           What the hack changed in the ARM9 code and overlays is not in the ROM's files; it is ported by
           tools/native/hacks/plat (apply(tree, rom)) when that module is there, and the build says so.
  hashing  upstream rebuilds an object only when its source is newer. Here the kit's headers, the flags and the
           generated headers are hashed, and a change of the hash clears obj_linux.

    plat_build_linux_hack.py --builder DIR --rom PATH --work DIR [--hack] [--out DIR] [--zig Z] [--jobs N]
                             [--tgz F] [--metang-tgz F]

It runs on Linux x86_64 (the kit's libntr and zig are x86_64). tools/linux/native/plat/build_renegade_platinum_linux.sh runs it in Docker.
Prints upstream's "step: <name>" lines and "done <folder>"; "error: <what>" and a non-zero exit on failure.
"""
import argparse, hashlib, importlib.util, os, shutil, sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(HERE))))   # (tools/linux/native/plat)


def hack_rom(path, L):
    """check_rom without the clean check: the header's game code of a hack's ROM"""
    L.step("rom")
    if not os.path.isfile(path):
        L.fail("no ROM at %s" % path)
    with open(path, "rb") as f:
        code = f.read(0x10)[0x0C:0x10].decode("ascii", "replace")
    import plat_build
    if code not in plat_build.CODES:
        L.fail("this ROM is %s; the native game is Platinum (CPU*) or a hack of it" % code)
    print("hack: clean check skipped, game code %s" % code, flush=True)
    return code


def hack_module():
    """tools/native/hacks/plat (the hack's code changes, written by another part of the work), or None.
    Loaded as a package, as its README says: apply(tree, rom_path, log=print) -> {"hack", "changed", "report"}"""
    d = os.path.join(REPO, "tools", "native", "hacks", "plat")
    init = os.path.join(d, "__init__.py")
    if not os.path.isfile(init):
        return None
    spec = importlib.util.spec_from_file_location("fd_hack_plat", init, submodule_search_locations=[d])
    m = importlib.util.module_from_spec(spec); sys.modules[spec.name] = m; spec.loader.exec_module(m)
    return m if hasattr(m, "apply") else None


def tree_hash(paths):
    h = hashlib.sha1()
    for root in paths:
        if os.path.isfile(root):
            h.update(open(root, "rb").read()); continue
        for d, ds, fs in os.walk(root):
            ds.sort()
            for f in sorted(fs):
                if f.endswith((".h", ".hpp", ".inc", ".json", ".txt", ".py")) and "__pycache__" not in d:
                    p = os.path.join(d, f)
                    h.update(os.path.relpath(p, root).encode()); h.update(open(p, "rb").read())
    return h.hexdigest()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--builder", required=True, help="the unpacked FullDex-Native-Builder-1.9-linux folder")
    ap.add_argument("--rom", required=True); ap.add_argument("--work", required=True)
    ap.add_argument("--kit", help="default: <builder>/linux-kit")
    ap.add_argument("--hack", action="store_true", help="the ROM is a hack: no clean check")
    ap.add_argument("--zig"); ap.add_argument("--tgz"); ap.add_argument("--metang-tgz")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 2); ap.add_argument("--out")
    a = ap.parse_args()
    builder = os.path.abspath(a.builder)
    for d in ("plat", "hgss"):
        if not os.path.isdir(os.path.join(builder, d)):
            sys.exit("error: %s is not the FullDex Native Builder for Linux (no %s folder)" % (builder, d))
        sys.path.insert(0, os.path.join(builder, d))
    sys.dont_write_bytecode = True          # (the builder's folder may be mounted read-only)
    import plat_build_linux as L
    kit = os.path.abspath(a.kit or os.path.join(builder, "linux-kit"))
    rom = os.path.abspath(a.rom); work = os.path.abspath(a.work)

    if a.hack:
        L.check_rom = lambda path: hack_rom(path, L)
    mod = hack_module() if a.hack else None
    # (the module's own files are part of the tree's mark: a changed module prepares the tree again)
    mod_hash = tree_hash([os.path.dirname(mod.__file__)])[:12] if mod else ""
    up_source, up_compile = L.source, L.compile_game

    def source(work_, tgz, mtgz):
        tree = up_source(work_, tgz, mtgz)
        mark = os.path.join(tree, ".fulldex-hack")
        want = ("hack %s %s" % (L.code_fingerprint(rom), mod_hash)) if (a.hack and mod) else "clean"
        have = open(mark).read() if os.path.exists(mark) else "clean"
        if have != want and have != "clean":
            # (a tree another ROM's changes went into: start it again from the archive)
            print("tree was prepared for another ROM: unpacking it again", flush=True)
            shutil.rmtree(tree); tree = up_source(work_, tgz, mtgz); have = "clean"
        if mod and have != want:
            L.step("hack")
            res = mod.apply(tree, rom, log=lambda *m: print("hack:", *m, flush=True))
            res = res if isinstance(res, dict) else {}
            print("hack: %s, %d files changed" % (res.get("hack"), len(res.get("changed") or [])), flush=True)
            open(mark, "w").write(want)
            done = os.path.join(tree, "build_nx", ".done")      # (the generated headers again, from the changed data)
            if os.path.exists(done): os.remove(done)
            print("hack: tools/native/hacks/plat applied", flush=True)
        elif a.hack and not mod:
            print("hack: tools/native/hacks/plat is not there; the code is the clean game's", flush=True)
        return tree

    def compile_game(work_, tree, kit_, zig, jobs):
        obj = os.path.join(work_, "obj_linux"); stamp = os.path.join(work_, "obj_linux.hash")
        hx = tree_hash([os.path.join(kit_, "plat", "inc"), os.path.join(kit_, "include"),
                        os.path.join(builder, "plat", "plat_flags_linux.json"),
                        os.path.join(builder, "plat", "plat_sources_linux.txt"),
                        os.path.join(tree, "build_nx"), os.path.join(tree, "include"), os.path.join(tree, "res")])
        if os.path.isdir(obj) and (not os.path.exists(stamp) or open(stamp).read() != hx):
            print("headers changed: compiling everything again", flush=True)
            shutil.rmtree(obj)
        os.makedirs(obj, exist_ok=True); open(stamp, "w").write(hx)
        return up_compile(work_, tree, kit_, zig, jobs)

    L.source, L.compile_game = source, compile_game
    argv = ["plat_build_linux.py", "--rom", rom, "--work", work, "--kit", kit, "--jobs", str(a.jobs)]
    for k, v in (("--zig", a.zig), ("--tgz", a.tgz), ("--metang-tgz", a.metang_tgz), ("--out", a.out)):
        if v: argv += [k, v]
    sys.argv = argv
    L.main()


if __name__ == "__main__":
    main()
