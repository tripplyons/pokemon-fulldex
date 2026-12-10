#!/usr/bin/env python3
"""hgss_build_linux_hack.py -- the native HeartGold / SoulSilver for Linux (x86_64), built from a ROM hack of the
Sacred Gold kind (Sacred Gold, Storm Silver) with the upstream FullDex Native Builder 1.9 for Linux.

It runs the upstream hgss_build_linux.py's steps (source, gen, compile, link) with three changes:
  - the ROM check is hgss_hack.hack_rom (the header's game code only; upstream accepts only clean dumps);
  - after the source step, hgss_hack.apply writes the hack's code differences (its Poke Mart lists) into the tree;
  - patch_sound_heap makes the sound heap 0x80000 bytes larger: the heap's block headers are 96 bytes on 64-bit
    against 32 on the DS, so the music's banks and waves do not fit in SND_HEAP_SIZE and the music is silent.
The rest comes from the hack's ROM while the game runs (its maps, wild encounters, trainers, text).

    hgss_build_linux_hack.py --builder DIR --rom PATH --work DIR [--zig Z] [--tgz F] [--jobs N] [--out DIR]

--builder is the extracted FullDex-Native-Builder-1.9-linux folder (hgss/ and linux-kit/). --zig defaults to the
kit's x86_64 zig; on an arm64 host give a native zig of the same version (0.17.1), which cross-compiles to the
kit's target. Prints upstream's "step: <name>" lines and "done <folder>"; "error: <what>" and exit 1 on failure.
Normally started by build_sacred_gold_linux.sh, inside Docker.
"""
import argparse, os, shutil, sys

HERE = os.path.dirname(os.path.abspath(__file__))
HACKS = os.path.abspath(os.path.join(HERE, "..", "..", "..", "native", "hacks", "hgss"))


SOUND_MARK = "/* FULLDEX_SGL_SOUND_HEAP */"


def patch_sound_heap(tree, fail):
    """src/sound.c: heap_buf[SND_HEAP_SIZE] -> heap_buf[SND_HEAP_SIZE + 0x80000]. The file itself changes, so the
    mtime object cache compiles it again. Does nothing when the mark is already there."""
    p = os.path.join(tree, "src", "sound.c")
    with open(p) as f:
        s = f.read()
    if SOUND_MARK in s:
        return
    old = "u8 heap_buf[SND_HEAP_SIZE];"
    if s.count(old) != 1:
        fail("src/sound.c: no single '%s' to widen" % old)
    with open(p, "w") as f:
        f.write(s.replace(old, "u8 heap_buf[SND_HEAP_SIZE + 0x80000]; " + SOUND_MARK))
    print("sound heap: SND_HEAP_SIZE + 0x80000", flush=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--builder", required=True); ap.add_argument("--rom", required=True)
    ap.add_argument("--work", required=True); ap.add_argument("--zig")
    ap.add_argument("--tgz"); ap.add_argument("--jobs", type=int, default=os.cpu_count() or 2)
    ap.add_argument("--out")
    a = ap.parse_args()
    builder = os.path.abspath(a.builder); kit = os.path.join(builder, "linux-kit")
    sys.path.insert(0, os.path.join(builder, "hgss")); sys.path.insert(0, HACKS)
    import hgss_build, hgss_build_linux as L, hgss_hack
    work = os.path.abspath(a.work); os.makedirs(work, exist_ok=True)
    zig = os.path.abspath(a.zig) if a.zig else os.path.join(kit, "zig", "zig")
    if not os.path.exists(zig):
        hgss_build.fail("no zig at %s" % zig)
    rom = os.path.abspath(a.rom)
    game, code = hgss_hack.hack_rom(rom, hgss_build)
    known, text = hgss_hack.code_check(rom)
    print(("code check: " if known else "warning: ") + text, flush=True)
    tree, pin = hgss_build.source(work, os.path.abspath(a.tgz) if a.tgz else None)
    hgss_hack.apply(tree, rom, hgss_build.fail)
    patch_sound_heap(tree, hgss_build.fail)
    hgss_build.gen(work, tree, pin)
    objs = L.compile_game(work, tree, pin, kit, game, zig, a.jobs)
    made = L.link(work, objs, kit, game, zig)
    name = os.path.basename(made)
    if a.out:
        dst = os.path.join(os.path.abspath(a.out), name); os.makedirs(dst, exist_ok=True)
        for f in os.listdir(made):
            shutil.copy2(os.path.join(made, f), os.path.join(dst, f))
        made = dst
    fw = os.path.join(made, "firmware.bin")
    if not os.path.exists(fw):
        shutil.copyfile(os.path.join(kit, "hgss", "firmware.bin"), fw)
    with open(os.path.join(made, name + ".roms.txt"), "w") as f:
        f.write("%s %s\n" % (code, hgss_build.code_fingerprint(rom)))
    print("done %s" % made, flush=True)


if __name__ == "__main__":
    main()
