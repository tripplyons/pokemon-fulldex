#!/usr/bin/env python3
"""hgss_build_android.py -- FullDex's native Pokemon HeartGold / SoulSilver for Android phones and tablets (Put On My
Phone), built on the player's PC from their own ROM.

The same game as hgss_build_ios.py makes for iPhones, from the same parts (the player's ROM, Pokemon-PC's
pokeheartgold-pc at the pin laid out as FullDex's tree with FullDex's changes, the headers hgss_gen.py makes),
compiled for arm64 Android as plat_build_android.py does (LLVM's clang with the NDK's headers and libraries) and
linked by ld.lld with the Android kit (android-kit/hgss-<game>) into a shared library that uses FullDex for
Android's own SDL2.

    hgss_build_android.py --rom PATH --work DIR --kit DIR --ndk DIR --clang EXE --lld EXE [--tgz F] [--jobs N] [--out DIR]
                          [--hack]

--hack: the ROM is a hack of HeartGold or SoulSilver whose code is the clean game's but for its Poke Mart lists (and
anti-piracy patches, which the native game has no use for), such as Sacred Gold and Storm Silver. The clean check is
left out, the Poke Mart lists and the shelf by badges come from the ROM's ARM9 (tools/native/hacks/hgss/hgss_hack.py),
and the game's other data comes from the ROM's files as ever. build_sacred_gold_android.sh does kit and game in one.
A hack that changes other code is not built right by this: the native game is the decomp's code.

KIT: the folder holding hgss-heartgold/ and hgss-soulsilver/. The game is a folder: fulldex-native-heartgold.so (or
-soulsilver: FullDex calls its ntr_main), firmware.bin, roms.txt.
"""
import argparse, concurrent.futures, hashlib, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "plat"))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(HERE)), "native", "hacks", "hgss"))   # hgss_hack.py
import hgss_build
import hgss_watch
import hgss_hack
from hgss_build import check_rom, source, gen, code_fingerprint, step, fail, run
from plat_build_android import TARGET, DEFS, ndk_parts, link_so
HGSS_DATA = HERE if os.path.exists(os.path.join(HERE, "hgss_sources_soulsilver.txt")) else os.path.dirname(os.path.abspath(hgss_build.__file__))


def flags(tree, pin, K, game, ndk):
    """the flags of the tree's own Linux build, pointed at this tree and the Android kit (K: hgss-<game>)"""
    S = os.path.join(K, "inc", "subprojects"); B = os.path.join(K, "inc", "build", "subprojects"); D = os.path.join(K, "inc", "deps")
    f = [TARGET, "--sysroot=" + ndk_parts(ndk)["sysroot"], "-O2", "-g0", "-Wno-everything", "-Werror=return-type", "-I" + tree]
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
          "-DSDK_FINALROM -DNNS_FINALROM -DSDK_VERSION_MAJOR=4UL -DSDK_PORT -DSDK_BUILD_LINUX "
          "-DSDK_64BIT -D_NITRO -DPLATFORM_PC=1 -DFULLDEX_NTR=1 -DENGLISH -DGAME_REMASTER=0 -DPM_KEEP_ASSERTS "
          "-std=gnu11").split() + DEFS
    f.append("-DHEARTGOLD" if game == "heartgold" else "-DSOULSILVER")
    f += ["-include", os.path.join(tree, "port", "fd_hg_prefix.h"), "-fsigned-char", "-fms-extensions",
          "-fno-strict-aliasing", "-fwrapv"]
    return f


def patch_game(tree):
    """FullDex's changes to the game's code for Android, made in the tree hgss_build.source laid out.

    The game's main loop waits for two vblanks a frame: the first after the frame's work, the second after its 3D
    buffer swap request and print tasks. It sets sprites, scroll and palettes for the next picture only after the
    second wait (its vblank callback), so the two vblanks show nearly the same picture, and libsim drew all of the 2D
    and FullDex's view composed it for each. After the first wait the game now tells libsim (FD_RepeatNextVBlank, the
    Android kit's sim_main.cpp) that the next vblank shows the picture again. Text a print task writes between the two
    waits then shows a vblank later.
    """
    p = os.path.join(tree, "src", "main.c")
    with open(p) as f:
        s = f.read()
    if "FULLDEX_DRAW_ONCE" in s:
        return
    decl = "FS_EXTERN_OVERLAY(intro_title);\n"
    first = ("            if (!gSystem.frameCounter) {\n"
             "                OS_WaitIrq(TRUE, OS_IE_VBLANK);\n"
             "                gSystem.vblankCounter++;\n")
    if s.count(decl) != 1 or s.count(first) != 1:
        fail("src/main.c is not as FullDex's Android changes expect (the main loop's first vblank wait)")
    s = s.replace(decl, "void FD_RepeatNextVBlank(void); /* FULLDEX_DRAW_ONCE: libsim, the Android kit */\n\n" + decl)
    s = s.replace(first, first + "                FD_RepeatNextVBlank(); /* the next vblank shows this picture again */\n")
    with open(p, "w") as f:
        f.write(s)


def patch_assert_trace(tree):
    """FULLDEX_SGA_ASSERT_TRACE: on Android, an assert's line in fdhg.log names where it was asked from.

    The PC port's pc_log_backtrace prints addresses only with glibc, so on Android fdhg.log held bare "assert" lines.
    Now each line holds the offsets in the .so of GF_AssertFail's caller and that caller's caller (frame records:
    Android's arm64 code keeps the frame pointer), for addr2line -e the unstripped .so <offset>.
    """
    p = os.path.join(tree, "port", "fd_hg_pc.c")
    if not os.path.exists(p):
        return
    with open(p) as f:
        s = f.read()
    if "FULLDEX_SGA_ASSERT_TRACE" in s:
        return
    head = "/* where it was asked from: offsets in the program (addr2line -e main <offset>) */\n"
    tail = "#else\n    pc_log(\"%s\", tag);\n#endif\n"
    if s.count(head) != 1 or s.count(tail) != 1:
        print("warning: port/fd_hg_pc.c is not as expected; asserts keep bare lines", flush=True)
        return
    s = s.replace(head, "#if defined(__ANDROID__) /* FULLDEX_SGA_ASSERT_TRACE */\n#include <dlfcn.h>\n#endif\n" + head)
    s = s.replace(tail,
                  "#elif defined(__ANDROID__)\n"
                  "    void *pcs[2] = { __builtin_return_address(1), __builtin_return_address(2) };\n"
                  "    char line[200]; int k = snprintf(line, sizeof line, \"%s at\", tag);\n"
                  "    for (int i = 0; i < 2; i++) {\n"
                  "        Dl_info di;\n"
                  "        if (pcs[i] && dladdr(pcs[i], &di) && di.dli_fbase)\n"
                  "            k += snprintf(line + k, sizeof line - k, \" 0x%lx\", (unsigned long)((char *)pcs[i] - (char *)di.dli_fbase) - 1);\n"
                  "    }\n"
                  "    pc_log(\"%s\", line);\n" + tail)
    with open(p, "w") as f:
        f.write(s)


def patch_clear_fast(tree):
    """FULLDEX_SGH_CLEAR_FAST: MIi_CpuClearFast clears whole words up to the end, as the DS does, so that a size that
    is not a multiple of 4 clears its last word too.

    The port's C MIi_CpuClearFast (port/fd_hg_pc.c) filled size / 4 words. libntr's ARM code stores words while the
    address is below dest + size, so it fills (size + 3) / 4 words. The battle's opponent HP box asks for 1 byte
    (MIi_CpuClearFast(0, hpBar, 1) in battle_controller_opponent.c: OpponentData_HealthbarSlideIn, ..SlideOut,
    ..RefreshHealthbar), to reset hpBar->script, the step of the slide task. With 1 / 4 = 0 words nothing was reset:
    after the first Pokemon's box slid out (script 1, slideDone 1), the next Pokemon's slide-in task started at its
    wait step, saw slideDone and ended without BattleHpBar_StartSlide and BattleHpBar_SetEnabled(TRUE). The box of
    every Pokemon sent in after the first stayed hidden: the opponent's name, level and HP in a trainer battle.
    """
    p = os.path.join(tree, "port", "fd_hg_pc.c")
    if not os.path.exists(p):
        return
    with open(p) as f:
        s = f.read()
    if "FULLDEX_SGH_CLEAR_FAST" in s:
        return
    old = "    for (u32 i = 0; i < size / 4; i++) d[i] = data;\n"
    if s.count(old) != 1:
        print("warning: port/fd_hg_pc.c MIi_CpuClearFast is not as expected; left as it is", flush=True)
        return
    s = s.replace(old, "    for (u32 i = 0; i < (size + 3) / 4; i++) d[i] = data; /* FULLDEX_SGH_CLEAR_FAST */\n")
    with open(p, "w") as f:
        f.write(s)


SOUND_HEAP_EXTRA = 0x80000


def patch_sound_heap(tree):
    """FULLDEX_SGA_SOUND_HEAP: the sound heap is large enough for the music on a 64-bit build.

    SND_WORK.heap_buf (src/sound.c) is SND_HEAP_SIZE (0xBEAE0) bytes, sized for the DS. On a 64-bit build each block
    of the NitroSystem sound heap costs more (libntrsystem's port NNSSndHeapBlock is 96 bytes, the DS one 32, and the
    expanded heap's own block head grows too), and the game loads many single waves, a block each. The heap then
    ran out: the intro and title sequences and the title's wave archive failed to load (NNSi_SndArcLoadFile:
    17820 bytes asked, 6560 free), so no music started while sound effects did. With 0x40000 more the lowest free
    size seen through the intro, title and a field was 6176 bytes; this adds 0x80000. The heap lives in the game's
    static data, so the cost is that memory only. sound.c is the one user of the size.
    """
    p = os.path.join(tree, "src", "sound.c")
    with open(p) as f:
        s = f.read()
    if "FULLDEX_SGA_SOUND_HEAP" in s:
        return
    old = "u8 heap_buf[SND_HEAP_SIZE];"
    if s.count(old) != 1:
        fail("src/sound.c is not as FullDex's Android changes expect (SND_WORK.heap_buf)")
    s = s.replace(old, "u8 heap_buf[SND_HEAP_SIZE + 0x%X]; /* FULLDEX_SGA_SOUND_HEAP: 64-bit heap blocks */"
                  % SOUND_HEAP_EXTRA)
    with open(p, "w") as f:
        f.write(s)


def compile_game(work, tree, pin, K, ndk, clang, game, jobs):
    step("compile")
    # FullDex's function watch for its layouts (hgss_watch.py): lines in the watched functions, a hook per overlay.
    watch_c = os.path.join(work, "fd_watch.c")
    names, sections, missing = hgss_watch.patch(tree, watch_c)
    print("function watch: %d entries%s" % (len(names), (", not in this tree: " + " ".join(missing)) if missing else ""),
          flush=True)
    srcs = [l.strip() for l in open(os.path.join(HGSS_DATA, "hgss_sources_%s.txt" % game)) if l.strip()]
    fl = flags(tree, pin, K, game, ndk); log = os.path.join(work, "compile_android_%s.log" % game)
    # (The objects of other flags, another watch or other kit headers are kept apart: a source's time alone would not
    # tell. The kit's headers hold code too, such as backup.h's save writes.)
    kh = hashlib.sha1()
    inc = os.path.join(K, "inc")
    for d, dirs, files in sorted(os.walk(inc)):
        dirs.sort()
        for n in sorted(files):
            p = os.path.join(d, n)
            kh.update(os.path.relpath(p, inc).encode() + b"\0")
            with open(p, "rb") as fh:
                kh.update(fh.read())
    key = hashlib.sha1(("\0".join(fl) + "\0" + "\0".join(names) + hgss_watch.HOOK_H + kh.hexdigest()).encode()
                       ).hexdigest()[:10]
    out = os.path.join(work, "obj_android_%s_%s" % (game, key)); os.makedirs(out, exist_ok=True)
    def one(rel):
        src = os.path.join(tree, rel); obj = os.path.join(out, rel.replace("/", "_") + ".o")
        if os.path.exists(obj) and os.path.getmtime(obj) > os.path.getmtime(src):
            return rel, 0, b"", obj
        extra = hgss_watch.watch_flags(work, names, sections, rel)
        r = subprocess.run([clang] + fl + extra + ["-c", src, "-o", obj], cwd=tree, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        return rel, r.returncode, r.stdout, obj
    bad = []; objs = []
    with concurrent.futures.ThreadPoolExecutor(max(1, jobs)) as ex, open(log, "wb") as lg:
        for n, (rel, rc, msg, obj) in enumerate(ex.map(one, srcs), 1):
            if msg: lg.write(("--- %s\n" % rel).encode() + msg)
            if rc: bad.append(rel)
            objs.append(obj)
            if n % 10 == 0 or n == len(srcs):
                print("compiled %d of %d" % (n, len(srcs)), flush=True)
    if bad:
        fail("the game's code did not compile (%d files, first %s), see %s" % (len(bad), bad[0], log))
    watch_o = os.path.join(out, "fd_watch.o")
    r = subprocess.run([clang] + fl + ["-c", watch_c, "-o", watch_o], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if r.returncode:
        fail("fd_watch.c did not compile: %s" % r.stdout.decode(errors="replace"))
    objs.append(watch_o)
    return objs


def hack_rom(path):
    """check_rom without the clean check: the game and header code of a hack's ROM (hgss_hack.hack_rom), and whether
    its code outside the Poke Mart lists is the clean game's (hgss_hack.code_check: a warning, not a stop)"""
    game, code = hgss_hack.hack_rom(path, hgss_build, fail)
    known, text = hgss_hack.code_check(path)
    print("hack code check: %s%s" % (text, "" if known else " (warning: built anyway)"), flush=True)
    return game, code


def patch_marts(tree, rom):
    """The Poke Mart lists and the shelf by badges of a hack, from the ROM's ARM9 (hgss_hack.patch_marts, shared with
    the Mac and Linux builds). rom None: the clean lists back (a work folder a hack was built in)."""
    hgss_hack.patch_marts(tree, rom, fail)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--rom", required=True); ap.add_argument("--work", required=True); ap.add_argument("--kit", required=True)
    ap.add_argument("--ndk", required=True); ap.add_argument("--clang", required=True); ap.add_argument("--lld", required=True)
    ap.add_argument("--tgz"); ap.add_argument("--jobs", type=int, default=os.cpu_count() or 2)
    ap.add_argument("--out", help="the folder to put the game's folder in")
    ap.add_argument("--hack", action="store_true", help="the ROM is a hack: no clean check, its Poke Mart lists")
    a = ap.parse_args()
    work = os.path.abspath(a.work); os.makedirs(work, exist_ok=True)
    game, code = (hack_rom if a.hack else check_rom)(os.path.abspath(a.rom))
    K = os.path.join(os.path.abspath(a.kit), "hgss-" + game)
    if not os.path.exists(os.path.join(K, "lib", "order.txt")):
        fail("no Android kit at %s" % K)
    tree, pin = source(work, os.path.abspath(a.tgz) if a.tgz else None)
    patch_game(tree)
    patch_assert_trace(tree)
    patch_sound_heap(tree)
    patch_clear_fast(tree)
    patch_marts(tree, os.path.abspath(a.rom) if a.hack else None)
    gen(work, tree, pin)
    objs = compile_game(work, tree, pin, K, os.path.abspath(a.ndk), a.clang, game, a.jobs)
    step("link")
    name = "fulldex-native-" + game
    made = link_so(work, objs, K, os.path.abspath(a.ndk), a.clang, a.lld, name, os.path.join(work, "link_android_%s.log" % game))
    for src in (os.path.join(K, "firmware.bin"), os.path.join(tree, "res", "pc_port", "dwc_nv.bin")):
        if os.path.exists(src):
            shutil.copyfile(src, os.path.join(made, "firmware.bin")); break
    if a.out:
        dst = os.path.join(os.path.abspath(a.out), name); os.makedirs(dst, exist_ok=True)
        for f in os.listdir(made):
            shutil.copy2(os.path.join(made, f), os.path.join(dst, f))
        made = dst
    open(os.path.join(made, "roms.txt"), "w").write("%s %s\n" % (code, code_fingerprint(os.path.abspath(a.rom))))
    print("done %s" % made, flush=True)


if __name__ == "__main__":
    main()
