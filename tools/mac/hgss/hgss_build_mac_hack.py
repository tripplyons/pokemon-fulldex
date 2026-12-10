#!/usr/bin/env python3
"""hgss_build_mac_hack.py -- the native Pokemon HeartGold / SoulSilver for this Mac, built from a clean ROM or from a
hack of one (Sacred Gold, Storm Silver).

One command builds the game:

    python3 tools/mac/hgss/hgss_build_mac_hack.py --rom "/path/Pokemon SacredGold.nds" --work DIR [--builder DIR]
                                                   [--tgz FILE] [--out DIR] [--jobs N] [--clean-only]

It drives upstream's Mac Native Builder (hgss/hgss_build_mac.py with the prebuilt Mac kit, mac-kit/<arch>/hgss-<game>:
libntr, SDL2 and enet for macOS). The builder is not in this repository:

  --builder DIR   the unpacked FullDex-Native-Builder-<v>-mac folder (it holds hgss/ and mac-kit/). FULLDEX_NATIVE_TOOLS
                  names it too, as for FullDex for Mac (frontend/native_pc_mac.h).
  without it      the release frontend/native_pc_mac.h names (BUILDER_URL below) is downloaded once into
                  WORK/builder and checked against BUILDER_SHA256.

The game's source (Pokemon-PC's pokeheartgold-pc at the builder's pin) is downloaded by the builder into WORK, or
taken from --tgz. Needs Apple's Command Line Tools (clang) and Python 3.8 or later.

A hack: the builder's clean check (SHA-1 or code fingerprint) is left out when the ROM is not the clean game, and what
the hack changes in the code the decomp compiles is taken from the ROM (the Poke Mart lists in the ARM9; the shared
module tools/native/hacks/hgss when this checkout has it, else the copy below). The game's other data comes from the
ROM's files while it runs, as ever. --clean-only keeps the builder's clean check (a hack then stops the build).

The result is a folder, WORK/out-mac/fulldex-native-<game>/ (or under --out): the program fulldex-native-<game>,
firmware.bin and <name>.roms.txt. Start it in that folder with FULLDEX_ROM and FULLDEX_SAVE set; run_headless.py in
this folder does that with no window, with scripted keys and touches, shots and SDL's disk audio driver.

What this script adds to upstream's Mac build, each found by running the game on this Mac:
  - libsim.a with a small shim (SGM_SHIM, SGM_RENAMES): FULLDEX_HIDDEN=1 makes the window hidden; SDL_PollEvent runs
    on the main thread only (macOS stops the game otherwise); ImGui's GLSL is 4.10 (a Mac's OpenGL 4.1).
  - WORK/sgm_hw_layout.o: the DS registers and palettes that the SDK and libsim reach as "first one plus n times the
    stride" are laid out as on the DS (SGM_HW_LAYOUT, SGM_G3X_TABLES, SGM_IO_BLOCKS), and checked with nm after the
    link. ld otherwise puts libsim's commons in name order and the writes land on other memory.
  - source changes in WORK's tree: the WM buffers at the native size (sgm_wm_buffers), no tilemap copy to a NULL BG
    screen address (sgm_bg_guard), a larger sound heap so music plays (sgm_sound_heap).
Prints "done <folder>" and exits 0; "error: <what>" and a non-zero exit when a step fails.
"""
import argparse, hashlib, os, platform, re, shutil, struct, subprocess, sys, tarfile, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
BUILDER_URL = "https://github.com/mamesj/fulldex/releases/download/fulldex-native-builder-1.9.1/FullDex-Native-Builder-1.9.1-mac.tar.xz"
BUILDER_SHA256 = "f33f90b1cc69bfd62285a6401a4b3675f19b08f9be0de52674b6b62f219c9cbb"
ARCH = "arm64" if platform.machine() == "arm64" else "x86_64"


def say(s):
    print(s, flush=True)


def die(what):
    say("error: %s" % what)
    sys.exit(1)


def is_builder(d):
    return os.path.isfile(os.path.join(d, "hgss", "hgss_build_mac.py")) and os.path.isdir(os.path.join(d, "mac-kit", ARCH))


def sgm_download(url, dst, tries=12):
    """url to dst; a download that stops short ("retrieval incomplete", seen 5 times in 6 for the 125 MB builder)
    goes on from the bytes it has with an HTTP Range request. True when the whole file is there."""
    total = None
    for attempt in range(tries):
        have = os.path.getsize(dst) if os.path.exists(dst) else 0
        req = urllib.request.Request(url, headers={"Range": "bytes=%d-" % have} if have else {})
        try:
            with urllib.request.urlopen(req, timeout=120) as r:
                if have and r.status != 206:
                    have = 0   # (no Range support: start again)
                if r.status == 206:
                    total = int(r.headers.get("Content-Range", "/0").rsplit("/", 1)[1] or 0) or total
                else:
                    total = int(r.headers.get("Content-Length", 0)) or total
                with open(dst, "ab" if have else "wb") as f:
                    while True:
                        block = r.read(1 << 20)
                        if not block:
                            break
                        f.write(block)
        except Exception as e:
            say("download stopped at %d bytes (%s), going on" % (os.path.getsize(dst) if os.path.exists(dst) else 0, e))
        if total and os.path.exists(dst) and os.path.getsize(dst) >= total:
            return True
    return False


def find_builder(given, work):
    """the unpacked Mac Native Builder: --builder, FULLDEX_NATIVE_TOOLS, or the release downloaded into WORK/builder"""
    for d in (given, os.environ.get("FULLDEX_NATIVE_TOOLS")):
        if d:
            d = os.path.abspath(d)
            if not is_builder(d):
                die("no Mac Native Builder at %s (hgss/hgss_build_mac.py and mac-kit/%s)" % (d, ARCH))
            return d
    root = os.path.join(work, "builder")
    for d in ([os.path.join(root, n) for n in sorted(os.listdir(root))] if os.path.isdir(root) else []):
        if is_builder(d):
            return d
    say("step: builder")
    os.makedirs(root, exist_ok=True)
    txz = os.path.join(root, os.path.basename(BUILDER_URL))
    if not os.path.exists(txz):
        say("downloading %s" % BUILDER_URL)
        if not sgm_download(BUILDER_URL, txz + ".part"):
            die("the Mac Native Builder could not be downloaded; unpack it by hand and pass --builder")
        os.replace(txz + ".part", txz)
    h = hashlib.sha256()
    with open(txz, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    if h.hexdigest() != BUILDER_SHA256:
        os.replace(txz, txz + ".bad")
        die("the downloaded builder's SHA-256 is %s, not %s (kept as %s.bad)" % (h.hexdigest(), BUILDER_SHA256, txz))
    with tarfile.open(txz) as t:
        if hasattr(tarfile, "data_filter"):
            t.extractall(root, filter="tar")   # (the builder holds programs and symbolic links: Python, CMake)
        else:
            t.extractall(root)
    for d in [os.path.join(root, n) for n in sorted(os.listdir(root))]:
        if is_builder(d):
            return d
    die("the downloaded builder is not laid out as expected (no hgss/hgss_build_mac.py)")


# ---- a hack's ROM: the copy of hgss_build_android.py's handling, used when tools/native/hacks/hgss is not there ----

def _hack_rom(path, hgss_build):
    """check_rom without the clean check: the game and header code of a hack's ROM"""
    hgss_build.step("rom")
    if not os.path.isfile(path):
        hgss_build.fail("no ROM at %s" % path)
    with open(path, "rb") as f:
        code = f.read(0x10)[0x0C:0x10].decode("ascii", "replace")
    if code not in hgss_build.GAMES:
        hgss_build.fail("this ROM is %s; the native game is HeartGold (IPK*) or SoulSilver (IPG*)" % code)
    return hgss_build.GAMES[code][0], code


def _rom_arm9(path):
    """the ROM's ARM9 program as it is in memory at 0x02000000 (the ROM holds it compressed from its end, BLZ)"""
    with open(path, "rb") as f:
        r = f.read()
    o, n = struct.unpack_from("<I", r, 0x20)[0], struct.unpack_from("<I", r, 0x2C)[0]
    d = r[o:o + n]
    hdr, inc = struct.unpack_from("<II", d, len(d) - 8)
    if inc == 0:
        return d
    keep = len(d) - (hdr & 0xFFFFFF); src = len(d) - (hdr >> 24); dst = len(d) + inc
    out = bytearray(dst); out[:keep] = d[:keep]
    while src > keep:
        src -= 1; fl = d[src]
        for _ in range(8):
            if src <= keep:
                break
            if fl & 0x80:
                src -= 2; v = d[src + 1] << 8 | d[src]
                for _ in range((v >> 12) + 3):
                    dst -= 1; out[dst] = out[dst + (v & 0xFFF) + 3]
            else:
                src -= 1; dst -= 1; out[dst] = d[src]
            fl <<= 1
    return bytes(out)


def _patch_marts(tree, rom, fail):
    """The Poke Mart lists of a hack. The decomp names each list by its address (const u16 _020FBA68[] = {...}), the
    same in HeartGold and SoulSilver, so each list's items are read from the ROM's ARM9 there. A list that does not
    end with 0xFFFF where the source's does means the ROM's code is laid out another way: that stops the build.
    rom None: the clean lists back (a work folder a hack was built in)."""
    p = os.path.join(tree, "src", "scrcmd_mart.c"); clean = p + ".fulldex-clean"
    if not os.path.exists(clean):
        if rom is None:
            return
        shutil.copyfile(p, clean)
    with open(clean) as f:
        s = f.read()
    n = [0]
    if rom is not None:
        a = _rom_arm9(rom)
        def one(m):
            addr = int(m.group(1), 16) - 0x02000000; k = len([e for e in m.group(2).split(",") if e.strip()])
            got = struct.unpack_from("<%dH" % k, a, addr) if 0 <= addr and addr + 2 * k <= len(a) else ()
            if not got or got[-1] != 0xFFFF or 0xFFFF in got[:-1]:
                fail("this ROM's ARM9 has no Poke Mart list at 0x%s: its code is not laid out as the clean game's" % m.group(1))
            n[0] += 1
            return "const u16 _%s[] = { %s };" % (m.group(1), ", ".join("0xFFFF" if v == 0xFFFF else str(v) for v in got))
        s = re.sub(r"const u16 _(0[0-9A-F]{7})\[\] = \{([^}]*)\};", one, s)
        if n[0] < 30:
            fail("src/scrcmd_mart.c is not as FullDex's hack build expects (%d Poke Mart lists found)" % n[0])
        say("Poke Mart lists from the ROM: %d" % n[0])
    with open(p) as f:
        if f.read() == s:
            return
    with open(p, "w") as f:
        f.write(s)


def shared_hack_module():
    """tools/native/hacks/hgss (the platform-independent hack handling), when this checkout has it"""
    d = os.path.join(REPO, "tools", "native", "hacks", "hgss")
    if not os.path.isdir(d):
        return None
    sys.path.insert(0, d)
    try:
        import hgss_hack
    except ImportError:
        return None
    return hgss_hack


SGM_SHIM = r"""/* sgm_shim.c (hgss_build_mac_hack.py): libsim's calls of two SDL functions come here.
   SDL_CreateWindow: FULLDEX_HIDDEN=1 makes the window hidden (tests with no window on screen); without it the window
   is as upstream makes it.
   SDL_PollEvent: libsim polls events in SIM_Render, which runs in whichever game thread waits for the vertical blank
   (OS_WaitIrq). On a thread other than the main one, SDL's Cocoa event pump throws NSInternalInconsistencyException
   ("nextEventMatchingMask should only be called from the Main Thread!") and the game stops. There the events already
   in SDL's queue are taken without pumping; the main thread (the game's NitroMain) pumps as before. */
#include <pthread.h>
#include <stdlib.h>
typedef struct SDL_Window SDL_Window;
typedef union SDL_Event SDL_Event;
extern SDL_Window *SDL_CreateWindow(const char *title, int x, int y, int w, int h, unsigned flags);
extern int SDL_PollEvent(SDL_Event *e);
extern int SDL_PeepEvents(SDL_Event *e, int n, int action, unsigned lo, unsigned hi);
SDL_Window *sgm_CreateWindow(const char *title, int x, int y, int w, int h, unsigned flags)
{
    const char *e = getenv("FULLDEX_HIDDEN");
    if (e && *e && *e != '0')
        flags = (flags & ~0x4u) | 0x8u;   /* SDL_WINDOW_SHOWN off, SDL_WINDOW_HIDDEN on */
    return SDL_CreateWindow(title, x, y, w, h, flags);
}
int sgm_PollEvent(SDL_Event *e)
{
    if (pthread_main_np())
        return SDL_PollEvent(e);
    return SDL_PeepEvents(e, 1, e ? 2 : 1, 0, 0xFFFF) > 0;   /* SDL_GETEVENT or SDL_PEEKEVENT, every type */
}
"""
# The kit's twl/hw/X86/mmap_global.h takes HW_PLTT_SIZE as (s_HW_OBJ_PLTT + 0x200) - s_HW_BG_PLTT, and HW_DB_PLTT_SIZE
# the same way: the two palettes must lie back to back. libsim's sim_vars.c.o has them as common symbols, and this
# Mac's linker lays __common out in name order (BG_PLTT, BG_VRAM, ..., MAIN_MEM, ..., OBJ_PLTT), so HW_PLTT_SIZE is
# about 14 MB, and InitGraphicMemory's MI_CpuClearFast(HW_PLTT, HW_PLTT_SIZE) clears the game's main memory, heap
# table included: the game stops at its first Heap_Alloc (SIGSEGV in NNS_FndAllocFromExpHeapEx). This object defines
# them in one block (no .subsections_via_symbols: the linker keeps the section whole, in this order); a definition
# takes the place of the commons. s_HW_DB_OBJ_VRAM gets 0x40000 bytes, as its HW_DB_OBJ_VRAM_END says (the array is
# 0x20000).
# It also starts s_reg_PAD_KEYINPUT (libsim's KEYINPUT register, a common symbol, so 0) at 0x03FF, no key held, as
# on the DS. At 0 every key reads as held (active low) until libsim's input loop first writes it; when the window's
# start-up is slow (a busy Mac) the game's first frame sees START+SELECT+L+R held, soft-resets (OS_ResetSystem, which
# re-runs the program), and does so again on every start: fdhg.log "DoSoftReset held 2fff frame 0".
SGM_HW_LAYOUT = """// sgm_hw_layout.s: the DS palettes back to back, KEYINPUT with no key held (hgss_build_mac_hack.py)
    .section __DATA,__data
    .globl _s_reg_PAD_KEYINPUT
    .p2align 1
_s_reg_PAD_KEYINPUT:
    .short 0x03FF
    .section __DATA,__sgm_hw
    .globl _s_HW_BG_PLTT
    .globl _s_HW_OBJ_PLTT
    .globl _s_HW_DB_BG_PLTT
    .globl _s_HW_DB_OBJ_PLTT
    .globl _s_HW_DB_OBJ_VRAM
    .p2align 12
_s_HW_BG_PLTT:
    .space 0x200
_s_HW_OBJ_PLTT:
    .space 0x200
_s_HW_DB_BG_PLTT:
    .space 0x200
_s_HW_DB_OBJ_PLTT:
    .space 0x200
    .p2align 12
_s_HW_DB_OBJ_VRAM:
    .space 0x40000
"""


# The 3D engine's register tables: on the DS each is one block of words (EDGE_COLOR 0x4000330, FOG_TABLE 0x4000360,
# TOON_TABLE 0x4000380, CLIPMTX_RESULT 0x4000640, VECMTX_RESULT 0x4000680), and the SDK writes or reads the whole
# block from the address of word 0 (G3X_SetFogTable copies 32 bytes to REG_FOG_TABLE_0_ADDR). libsim declares each
# word as its own 4-byte common; ld -dead_strip keeps only the words the game names and puts them in name order, so
# the fog table write lands on GXFIFO and GXSTAT and sets GXSTAT's busy bit: G3X_Reset then waits for ever (the
# game stops at the first scene that sets fog, frame 300 or so on the title). Each table is laid out here in full,
# every word (and its _L / _H halves) at its DS offset.
SGM_G3X_TABLES = (("EDGE_COLOR", 4, True), ("FOG_TABLE", 8, True), ("TOON_TABLE", 16, True),
                  ("CLIPMTX_RESULT", 16, False), ("VECMTX_RESULT", 9, False))


def sgm_g3x_tables_asm():
    out = ["", "    .section __DATA,__sgm_hw", "    .p2align 4"]
    for name, words, halves in SGM_G3X_TABLES:
        for i in range(words):
            n = "_s_reg_G3X_%s_%d" % (name, i)
            out += ["    .globl %s" % n] + (["    .globl %s_L" % n, "    .globl %s_H" % n] if halves else [])
            out += ["%s:" % n] + (["%s_L:" % n] if halves else []) + ["    .short 0"]
            out += (["%s_H:" % n] if halves else []) + ["    .short 0"]
        out.append("    .p2align 4")
    return "\n".join(out) + "\n"


# The WM (wireless) system buffer: the decomp gives WM_Initialize a DS-sized buffer (u8 [0xF00]), but libsim's WM is
# built without SDK_BUILD_ARM, where WM_SYSTEM_BUF_SIZE is 1024 + 1536 + 4096 + 512 + 512 = 0x1E00 (nitro/wm/common/
# wm.h). WM then writes past the buffer into the fields after it; the first sign is a SIGSEGV in WMSP_RequestThread
# (OS_ReceiveMessage on a message queue whose semaphore pointer is 0x004e0001xxxxxxxx), as soon as the game starts
# its wireless manager (in the Battle Factory, right after "... saved the game."). These structs are allocated by
# sizeof, so the native size is enough. (ranger_link.c places its buffer by hand with "addr += 0xF00"; not changed.)
SGM_WM_SYSTEM_BUF = 0x1E00
SGM_WM_BUFFERS = (("src/wireless_manager.c", "u8 systemBuffer[0xF00];"),
                  ("src/application/main_menu/mystery_gift_beacon.c", "u8 wmBuffer[0xF00];"),
                  ("include/wifi_setup/wifi_setup_access_points.h", "u8 wmWork[0xF00];"),
                  ("include/wifi_setup/wifi_setup_share.h", "u8 wmWork[0xF00];"),
                  ("include/wifi_setup/wifi_setup_local_wireless.h", "u8 wmBuf[0xF00];"))


def sgm_wm_buffers(tree, K):
    """SGM_WM_BUFFERS in TREE at the kit's native WM_SYSTEM_BUF_SIZE (read from the kit's wm.h, else the build stops)"""
    h = open(os.path.join(K, "inc", "subprojects", "libntr", "include", "nitro", "wm", "common", "wm.h")).read()
    i = h.find("#define WM_ARM9WM_BUF_SIZE")   # (the first is the DS's, after "#ifdef SDK_BUILD_ARM"; then #else)
    native = h[i:].split("#else", 1)[1].split("#endif", 1)[0] if i >= 0 and "#else" in h[i:] else ""
    vals = {}
    for l in native.splitlines():
        f = l.split(None, 2)
        if len(f) == 3 and f[0] == "#define":
            vals[f[1]] = eval(f[2], {})
    size = vals.get("WM_ARM9WM_BUF_SIZE", 0) + vals.get("WM_ARM7WM_BUF_SIZE", 0) + \
        vals.get("WM_STATUS_BUF_SIZE", 0) + 2 * vals.get("WM_FIFO_BUF_SIZE", 0)
    if size != SGM_WM_SYSTEM_BUF:
        die("the kit's native WM_SYSTEM_BUF_SIZE is 0x%x, not 0x%x: check SGM_WM_BUFFERS" % (size, SGM_WM_SYSTEM_BUF))
    n = 0
    for rel, old in SGM_WM_BUFFERS:
        path = os.path.join(tree, rel)
        d = open(path).read()
        new = old.replace("[0xF00]", "[0x%X]" % size)
        if new in d:
            continue
        if d.count(old) != 1:
            die("%s: '%s' not found once" % (rel, old))
        with open(path, "w") as f:
            f.write(d.replace(old, new))
        n += 1
    say("WM buffers at the native size 0x%X: %d changed, %d were already" % (size, n, len(SGM_WM_BUFFERS) - n))


# The DS's channel registers: the SDK and libsim reach channel n as channel 0's address plus n times the stride
# (sound: SOUND0CNT + 0x10 n for 16 channels; timers: TM0CNT_L + 4 n; DMA: DMA0SAD + 0xC n). libsim declares only
# channel 0 as commons, which ld places in name order among the other commons; so the audio thread's
# SND_SetChannelVolume7 for channels 1 to 15 writes over s_tpData, the PXI and draw queue pointers, sOrgPan and the
# WM work wmspW. The first sign: a SIGSEGV in WMSP_RequestThread (OS_ReceiveMessage on a "semaphore"
# 0x004e0001xxxxxxxx, the 0x4e a channel volume) once the save jingle plays more channels, right after
# "... saved the game." (lldb watchpoint on wmspW+0x128: SND_SetChannelVolume7 from SIM_Audio_Callback). Each block
# below is laid out whole at the DS offsets read from the kit's own nitro/hw/X86/ioreg_<MODULE>.h. The 2D engines'
# blocks too: GX_Init clears 0x60 bytes from BG0CNT and 0x70 bytes from the sub engine's DISPCNT (MI_DmaFill32),
# which in name order reach pxiQueuePtr (a NULL PXI queue: SIGSEGV in PM_GetBackLight at start); GX_SetBankFor*
# writes VRAMCNT as one word for banks A to D, which libsim reads one byte a bank.
SGM_IO_BLOCKS = ((("GX", "G2", "G3X"), 0x000, 0x070), (("MI",), 0x0B0, 0x0F0), (("OS",), 0x100, 0x110),
                 (("GX",), 0x240, 0x250), (("SND",), 0x400, 0x520), (("GXS", "G2S"), 0x1000, 0x1070))


def sgm_io_regs(K, module):
    """{s_reg name: (offset, size)} from the kit's nitro/hw/X86/ioreg_MODULE.h"""
    h = open(os.path.join(K, "inc", "subprojects", "libntr", "include", "nitro", "hw", "X86",
                          "ioreg_%s.h" % module)).read()
    off, size = {}, {}
    for l in h.splitlines():
        f = l.split()
        if len(f) >= 3 and f[0] == "#define" and f[1].startswith("REG_") and f[1].endswith("_OFFSET"):
            try:
                off[f[1][4:-7]] = int(f[2], 16)
            except ValueError:
                pass
        elif len(f) >= 3 and f[0] == "#define" and f[1].startswith("reg_%s_" % module):
            for t, n in (("REGType8v", 1), ("REGType16v", 2), ("REGType32v", 4), ("REGType64v", 8)):
                if t in l:
                    size[f[1][len("reg_%s_" % module):]] = n
    return {"_s_reg_%s_%s" % (module, n): (o, size.get(n, 4)) for n, o in off.items() if n in size}


def sgm_io_blocks_asm(K):
    out = ["", "    .section __DATA,__sgm_hw", "    .p2align 4"]
    for modules, lo, hi in SGM_IO_BLOCKS:
        regs = sorted((o, n) for m in modules for n, (o, z) in sgm_io_regs(K, m).items() if lo <= o < hi)
        at = lo
        for o, n in regs:
            if o > at:
                out.append("    .space 0x%x" % (o - at)); at = o
            out += ["    .globl %s" % n, "%s:" % n]
        out += ["    .space 0x%x" % (hi - at), "    .p2align 4"]
    return "\n".join(out) + "\n"


# bg_window.c's LoadBgVramScr (run from the VBlank callback by DoScheduledBgGpuUpdates) can copy a tilemap while
# its layer's screen address is NULL (G2S_GetBG2ScrPtr) or the buffer is gone: on a DS that DMA goes to unmapped low
# memory and nothing happens; here it is a SIGSEGV in memmove from GXS_LoadBG2Scr (seen twice in the Battle
# Factory, with the frame cap off). The copy is skipped then.
SGM_BG_GUARD_OLD = """static void LoadBgVramScr(u8 bgId, const void *data, u32 offset, u32 size) {
    DC_FlushRange(data, size);
"""
SGM_BG_GUARD_NEW = """static void LoadBgVramScr(u8 bgId, const void *data, u32 offset, u32 size) {
    /* sgm (hgss_build_mac_hack.py): no copy to a NULL screen address or from a NULL buffer */
    void *sgmScr[8] = {G2_GetBG0ScrPtr(), G2_GetBG1ScrPtr(), G2_GetBG2ScrPtr(), G2_GetBG3ScrPtr(),
                       G2S_GetBG0ScrPtr(), G2S_GetBG1ScrPtr(), G2S_GetBG2ScrPtr(), G2S_GetBG3ScrPtr()};
    if (data == NULL || (bgId < 8 && sgmScr[bgId] == NULL)) {
        return;
    }
    DC_FlushRange(data, size);
"""


def sgm_bg_guard(tree):
    path = os.path.join(tree, "src", "bg_window.c")
    d = open(path).read()
    if SGM_BG_GUARD_NEW in d:
        return
    if d.count(SGM_BG_GUARD_OLD) != 1:
        die("src/bg_window.c: LoadBgVramScr not found once")
    with open(path, "w") as f:
        f.write(d.replace(SGM_BG_GUARD_OLD, SGM_BG_GUARD_NEW))
    say("bg_window.c: LoadBgVramScr skips a NULL screen address")


# The game's sound heap (src/sound.c heap_buf[SND_HEAP_SIZE], 0xBEAE0) is sized for the DS; libntr's native
# NNSSndHeapBlock is 96 bytes against 32, and HGSS loads many single waves, so NNSi_SndArcLoadFile fails and the
# sequence never starts: no music at the title or in the field (sound effects and battle music still play).
# Found by intent #626 (Android); the same +0x80000 here. src/sound.c is changed, not include/sound.h, because
# the object cache goes by the source file's time.
SGM_SND_HEAP_OLD = "u8 heap_buf[SND_HEAP_SIZE];"
SGM_SND_HEAP_NEW = "u8 heap_buf[SND_HEAP_SIZE + 0x80000]; /* sgm: native heap blocks are larger */"


def sgm_sound_heap(tree):
    path = os.path.join(tree, "src", "sound.c")
    d = open(path).read()
    if SGM_SND_HEAP_NEW in d:
        return
    if d.count(SGM_SND_HEAP_OLD) != 1:
        die("src/sound.c: '%s' not found once" % SGM_SND_HEAP_OLD)
    with open(path, "w") as f:
        f.write(d.replace(SGM_SND_HEAP_OLD, SGM_SND_HEAP_NEW))
    say("sound.c: sound heap 0x80000 bytes larger")


def sgm_hw_layout_obj(work, K):
    """SGM_HW_LAYOUT, SGM_G3X_TABLES and SGM_IO_BLOCKS assembled into WORK/sgm_hw_layout.o, linked with the game"""
    s = os.path.join(work, "sgm_hw_layout.s"); o = os.path.join(work, "sgm_hw_layout.o")
    with open(s, "w") as f:
        f.write(SGM_HW_LAYOUT + sgm_g3x_tables_asm() + sgm_io_blocks_asm(K))
    subprocess.check_call(["clang", "-arch", ARCH, "-mmacosx-version-min=11.0", "-c", s, "-o", o])
    return o


def sgm_check_layout(exe, K=None):
    """the linked program's palettes are back to back and KEYINPUT starts at 0x03FF (nm), else the build stops"""
    r = subprocess.run(["nm", exe], stdout=subprocess.PIPE, universal_newlines=True).stdout
    a, every = {}, {}
    for l in r.splitlines():
        f = l.split()
        if len(f) == 3 and f[1] in "SsDdBb":
            every[f[2]] = int(f[0], 16)
            if f[2].startswith("_s_HW_") or f[2].startswith("_s_reg_"):
                a[f[2]] = int(f[0], 16)
    for x, y in (("_s_HW_BG_PLTT", "_s_HW_OBJ_PLTT"), ("_s_HW_DB_BG_PLTT", "_s_HW_DB_OBJ_PLTT")):
        if x not in a or y not in a or a[y] - a[x] != 0x200:
            die("%s is not 0x200 bytes after %s: HW_PLTT_SIZE would clear other memory" % (y, x))
    say("palettes back to back: yes")
    for name, words, halves in SGM_G3X_TABLES:
        base = a.get("_s_reg_G3X_%s_0" % name)
        inside = [n for n, v in a.items() if base is not None and base <= v < base + 4 * words
                  and not n.startswith("_s_reg_G3X_%s_" % name)]
        if base is None or inside:
            die("the 3D table %s is not whole: %s" % (name, inside or "no word 0"))
    say("3D register tables whole: yes")
    if K:
        for modules, lo, hi in SGM_IO_BLOCKS:
            module = "/".join(modules)
            regs = {n: oz for m in modules for n, oz in sgm_io_regs(K, m).items() if lo <= oz[0] < hi}
            base = {n: a[n] - regs[n][0] for n in regs if n in a}
            if len(set(base.values())) > 1:
                die("the %s registers are not at their DS offsets" % module)
            b = list(base.values())[0] if base else None
            inside = [n for n, v in every.items() if b is not None and b + lo <= v < b + hi and n not in regs]
            if inside:
                die("other memory inside the %s register block: %s" % (module, inside))
        say("2D, DMA, timer, VRAM bank and sound registers at their DS offsets: yes")


# libsim's members and the calls in them that go to SGM_SHIM: the names are changed in place (same length) in the
# member's symbol table, so no tool beyond the Command Line Tools is needed. And one string: sim_gui.cpp gives ImGui
# GLSL "#version 420", which a Mac (OpenGL 4.1, GLSL 4.10 at most) does not compile; the first ImGui frame then
# stops the game (assert in ImGui_ImplOpenGL3_NewFrame). ImGui's shaders for 4.10 are the ones it picks for 4.20.
SGM_RENAMES = {"sim_main.cpp.o": [(b"_SDL_CreateWindow", b"_sgm_CreateWindow")],
               "sim_gui.cpp.o": [(b"#version 420", b"#version 410")],
               "sim_Input.cpp.o": [(b"_SDL_PollEvent", b"_sgm_PollEvent")],
               "sim_gui_pad.cpp.o": [(b"_SDL_PollEvent", b"_sgm_PollEvent")]}


def sgm_rename(path, pairs):
    with open(path, "rb") as f:
        d = f.read()
    for old, new in pairs:
        assert len(old) == len(new)
        n = d.count(b"\0" + old + b"\0")
        if n != 1:
            die("%s: %d symbol names %s (1 expected)" % (os.path.basename(path), n, old.decode()))
        d = d.replace(b"\0" + old + b"\0", b"\0" + new + b"\0")
    with open(path, "wb") as f:
        f.write(d)


def sgm_mac_kit(work, K):
    """A copy of the kit (WORK/kit-sgm/hgss-<game>) for this Mac: the libraries are linked from K, and libsim.a is
    K's with the calls SGM_RENAMES names sent to SGM_SHIM (a hidden window when asked; events pumped only on the main
    thread), the shim added to it."""
    D = os.path.join(work, "kit-sgm", os.path.basename(K))
    shutil.rmtree(D, ignore_errors=True)
    os.makedirs(os.path.join(D, "lib")); tmp = os.path.join(D, "tmp"); os.makedirs(tmp)
    for n in ("inc", "obj", "firmware.bin"):
        os.symlink(os.path.join(K, n), os.path.join(D, n))
    for n in os.listdir(os.path.join(K, "lib")):
        if n != "libsim.a":
            os.symlink(os.path.join(K, "lib", n), os.path.join(D, "lib", n))
    lib = os.path.join(D, "lib", "libsim.a")
    shutil.copyfile(os.path.join(K, "lib", "libsim.a"), lib)
    names = subprocess.run(["ar", "t", lib], stdout=subprocess.PIPE, universal_newlines=True).stdout.split()
    done = []
    for suffix, pairs in sorted(SGM_RENAMES.items()):
        m = [n for n in names if n.endswith("_src_" + suffix)]
        if len(m) != 1:
            die("the kit's libsim.a has no single %s (%s)" % (suffix, m))
        subprocess.check_call(["ar", "x", lib, m[0]], cwd=tmp)
        sgm_rename(os.path.join(tmp, m[0]), pairs)
        done.append(m[0])
    with open(os.path.join(tmp, "sgm_shim.c"), "w") as f:
        f.write(SGM_SHIM)
    subprocess.check_call(["clang", "-arch", ARCH, "-mmacosx-version-min=11.0", "-O2", "-c", "sgm_shim.c", "-o",
                           "sgm_shim.o"], cwd=tmp)
    subprocess.check_call(["ar", "r", lib] + done + ["sgm_shim.o"], cwd=tmp, stderr=subprocess.DEVNULL)
    subprocess.check_call(["ranlib", lib], cwd=tmp, stderr=subprocess.DEVNULL)
    shutil.rmtree(tmp)
    say("kit: libsim.a with the Mac shim (%s)" % D)
    return D


def is_clean(rom, hgss_build):
    with open(rom, "rb") as f:
        code = f.read(0x10)[0x0C:0x10].decode("ascii", "replace")
        f.seek(0); h = hashlib.sha1()
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    if code not in hgss_build.GAMES:
        return False
    return h.hexdigest() in hgss_build.GAMES[code][1] or hgss_build.code_fingerprint(rom) in hgss_build.CODE_FP.get(code, ())


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--rom", required=True, help="the ROM: clean HeartGold / SoulSilver, or a hack of one")
    ap.add_argument("--work", required=True, help="the build's folder (source, objects, the program); kept between builds")
    ap.add_argument("--builder", help="the unpacked Mac Native Builder (else FULLDEX_NATIVE_TOOLS, else downloaded into WORK/builder)")
    ap.add_argument("--tgz", help="pokeheartgold-pc at the builder's pin, already downloaded (GitHub's archive)")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 2)
    ap.add_argument("--out", help="the folder to put the program's folder in (default WORK/out-mac)")
    ap.add_argument("--clean-only", action="store_true", help="keep the builder's clean check: a hack stops the build")
    a = ap.parse_args()
    if platform.system() != "Darwin":
        die("this builds on a Mac (Linux: tools/linux/native, Android: tools/android/native)")
    if not shutil.which("clang"):
        die("no clang: install Apple's Command Line Tools (xcode-select --install)")
    rom = os.path.abspath(a.rom); work = os.path.abspath(a.work); os.makedirs(work, exist_ok=True)
    if not os.path.isfile(rom):
        die("no ROM at %s" % rom)
    builder = find_builder(a.builder, work)
    say("builder: %s" % builder)
    sys.dont_write_bytecode = True   # (the builder's folder stays as it was unpacked)
    sys.path.insert(0, os.path.join(builder, "hgss"))
    import hgss_build, hgss_build_mac as mac

    hack = not a.clean_only and not is_clean(rom, hgss_build)
    shared = shared_hack_module() if hack else None
    if hack:
        say("hack: the ROM is not the clean game; its own Poke Mart lists are built in (%s)"
            % ("tools/native/hacks/hgss" if shared else "this script's copy of the handling"))
        game, code = (shared.hack_rom if shared and hasattr(shared, "hack_rom") else _hack_rom)(rom, hgss_build)
    else:
        game, code = hgss_build.check_rom(rom)
    K = os.path.join(builder, "mac-kit", ARCH, "hgss-" + game)
    if not os.path.exists(os.path.join(K, "lib", "order.txt")):
        die("no Mac kit at %s" % K)
    tree, pin = hgss_build.source(work, os.path.abspath(a.tgz) if a.tgz else None)
    # (a clean ROM in a work folder a hack was built in: the clean lists back)
    if shared and hasattr(shared, "apply"):
        shared.apply(tree, rom if hack else None, hgss_build.fail)   # (every change of the hack the module knows)
    elif shared and hasattr(shared, "patch_marts"):
        shared.patch_marts(tree, rom if hack else None, hgss_build.fail)
    else:
        _patch_marts(tree, rom if hack else None, hgss_build.fail)
    sgm_wm_buffers(tree, K)
    sgm_bg_guard(tree)
    sgm_sound_heap(tree)
    hgss_build.gen(work, tree, pin)
    objs = mac.compile_game(work, tree, pin, K, game, a.jobs)
    made = mac.link(work, list(objs) + [sgm_hw_layout_obj(work, K)], sgm_mac_kit(work, K), game)
    name = os.path.basename(made)
    sgm_check_layout(os.path.join(made, name), K)
    if a.out:
        dst = os.path.join(os.path.abspath(a.out), name); os.makedirs(dst, exist_ok=True)
        for f in os.listdir(made):
            shutil.copy2(os.path.join(made, f), os.path.join(dst, f))
        made = dst
    fw = os.path.join(made, "firmware.bin")
    if not os.path.exists(fw):
        shutil.copyfile(os.path.join(K, "firmware.bin"), fw)
    with open(os.path.join(made, name + ".roms.txt"), "w") as f:
        f.write("%s %s\n" % (code, hgss_build.code_fingerprint(rom)))
    r = subprocess.run(["file", "-b", os.path.join(made, name)], stdout=subprocess.PIPE, universal_newlines=True)
    say("program: %s" % r.stdout.strip())
    say("done %s" % made)


if __name__ == "__main__":
    main()
