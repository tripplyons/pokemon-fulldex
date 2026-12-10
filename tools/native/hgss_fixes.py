#!/usr/bin/env python3
"""hgss_fixes.py -- 64-bit native source fixes for HeartGold / SoulSilver, shared by Android and desktop builds.

These fixes apply to both clean HeartGold / SoulSilver builds and ROM hacks:
  - patch_sound_heap: grow SND_WORK.heap_buf by 0x80000 bytes (native NNSSndHeapBlock is 96 bytes vs 32 on DS,
    otherwise intro, title, and field music fail to load while SFX still play).
  - patch_clear_fast: round MIi_CpuClearFast's word count up to (size + 3) / 4 as on the DS, so 1-byte clears of
    opponent HP bar state reset hpBar->script for switch-in Pokemon in trainer battles.
  - patch_fly_sprite: delete FieldMoveCutIn's monSprite before freeing its graphics resources in
    FieldMoveCutIn_StepFreeMonGraphics, preventing a use-after-free SIGSEGV on 64-bit targets when using Fly.
  - patch_wm_buffers: size the five WM system buffers to the kit's native WM_SYSTEM_BUF_SIZE (0x1E00 vs 0xF00 on DS),
    preventing out-of-bounds writes when the wireless manager starts (for example in the Battle Factory).
  - patch_bg_scr_guard: guard LoadBgVramScr against NULL data or NULL BG screen pointers.
  - patch_bg_char_guard: guard LoadBgVramChar against NULL data or NULL BG character pointers.
"""
import os
import sys

SOUND_HEAP_EXTRA = 0x80000

WM_BUFFERS = (
    ("src/wireless_manager.c", "u8 systemBuffer[0xF00];"),
    ("src/application/main_menu/mystery_gift_beacon.c", "u8 wmBuffer[0xF00];"),
    ("include/wifi_setup/wifi_setup_access_points.h", "u8 wmWork[0xF00];"),
    ("include/wifi_setup/wifi_setup_share.h", "u8 wmWork[0xF00];"),
    ("include/wifi_setup/wifi_setup_local_wireless.h", "u8 wmBuf[0xF00];"),
)

_BG_SCR_OLD = """static void LoadBgVramScr(u8 bgId, const void *data, u32 offset, u32 size) {
    DC_FlushRange(data, size);
"""
_BG_SCR_NEW = """static void LoadBgVramScr(u8 bgId, const void *data, u32 offset, u32 size) {
    /* FULLDEX_HGSS_BG_SCR_GUARD: skip copy to a NULL screen address or from a NULL buffer */
    void *fdScr[8] = {G2_GetBG0ScrPtr(), G2_GetBG1ScrPtr(), G2_GetBG2ScrPtr(), G2_GetBG3ScrPtr(),
                      G2S_GetBG0ScrPtr(), G2S_GetBG1ScrPtr(), G2S_GetBG2ScrPtr(), G2S_GetBG3ScrPtr()};
    if (data == NULL || (bgId < 8 && fdScr[bgId] == NULL)) {
        return;
    }
    DC_FlushRange(data, size);
"""

_BG_CHAR_OLD = """static void LoadBgVramChar(u8 bgId, const void *data, u32 offset, u32 size) {
    DC_FlushRange(data, size);
"""
_BG_CHAR_NEW = """static void LoadBgVramChar(u8 bgId, const void *data, u32 offset, u32 size) {
    /* FULLDEX_HGSS_BG_CHAR_GUARD: skip copy to a NULL character address or from a NULL buffer */
    void *fdChr[8] = {G2_GetBG0CharPtr(), G2_GetBG1CharPtr(), G2_GetBG2CharPtr(), G2_GetBG3CharPtr(),
                      G2S_GetBG0CharPtr(), G2S_GetBG1CharPtr(), G2S_GetBG2CharPtr(), G2S_GetBG3CharPtr()};
    if (data == NULL || (bgId < 8 && fdChr[bgId] == NULL)) {
        return;
    }
    DC_FlushRange(data, size);
"""


def _fail(msg):
    print("error: %s" % msg, flush=True)
    sys.exit(1)


def patch_sound_heap(tree, fail=None):
    fail = fail or _fail
    p = os.path.join(tree, "src", "sound.c")
    with open(p) as f:
        s = f.read()
    if "FULLDEX_SGA_SOUND_HEAP" in s or "SND_HEAP_SIZE + 0x" in s:
        return
    old = "u8 heap_buf[SND_HEAP_SIZE];"
    if s.count(old) != 1:
        fail("src/sound.c: SND_WORK.heap_buf not found once")
    rep = "u8 heap_buf[SND_HEAP_SIZE + 0x%X]; /* FULLDEX_SGA_SOUND_HEAP: 64-bit heap blocks */" % SOUND_HEAP_EXTRA
    with open(p, "w") as f:
        f.write(s.replace(old, rep))
    print("sound.c: sound heap +0x%X bytes" % SOUND_HEAP_EXTRA, flush=True)


def patch_clear_fast(tree, fail=None):
    fail = fail or _fail
    p = os.path.join(tree, "port", "fd_hg_pc.c")
    if not os.path.exists(p):
        return
    with open(p) as f:
        s = f.read()
    if "FULLDEX_SGH_CLEAR_FAST" in s:
        return
    old = "    for (u32 i = 0; i < size / 4; i++) d[i] = data;\n"
    if s.count(old) != 1:
        fail("port/fd_hg_pc.c: MIi_CpuClearFast loop not found once")
    rep = "    for (u32 i = 0; i < (size + 3) / 4; i++) d[i] = data; /* FULLDEX_SGH_CLEAR_FAST */\n"
    with open(p, "w") as f:
        f.write(s.replace(old, rep))
    print("fd_hg_pc.c: MIi_CpuClearFast rounds up to whole words", flush=True)


def patch_fly_sprite(tree, fail=None):
    fail = fail or _fail
    p = os.path.join(tree, "src", "field", "field_move_cut_in.c")
    if not os.path.exists(p):
        return
    with open(p) as f:
        s = f.read()
    if "FULLDEX_SGM_FLY_SPRITE" in s:
        return
    old = "BOOL FieldMoveCutIn_StepFreeMonGraphics(FieldMoveCutIn *cutIn) {\n    FieldMoveCutIn_FreeMonResources(cutIn);\n"
    if s.count(old) != 1:
        fail("src/field/field_move_cut_in.c: FieldMoveCutIn_StepFreeMonGraphics not found once")
    rep = (
        "BOOL FieldMoveCutIn_StepFreeMonGraphics(FieldMoveCutIn *cutIn) {\n"
        "    if (cutIn->monSprite != NULL) { /* FULLDEX_SGM_FLY_SPRITE */\n"
        "        Sprite_Delete(cutIn->monSprite);\n"
        "        cutIn->monSprite = NULL;\n"
        "    }\n"
        "    FieldMoveCutIn_FreeMonResources(cutIn);\n"
    )
    with open(p, "w") as f:
        f.write(s.replace(old, rep))
    print("field_move_cut_in.c: delete Fly monSprite before freeing resources", flush=True)


def _kit_wm_buf_size(kit_dir):
    wm_h = os.path.join(kit_dir, "inc", "subprojects", "libntr", "include", "nitro", "wm", "common", "wm.h")
    if not os.path.exists(wm_h):
        return None
    h = open(wm_h).read()
    i = h.find("#define WM_ARM9WM_BUF_SIZE")
    if i < 0 or "#else" not in h[i:]:
        return None
    native = h[i:].split("#else", 1)[1].split("#endif", 1)[0]
    vals = {}
    for line in native.splitlines():
        f = line.split(None, 2)
        if len(f) == 3 and f[0] == "#define":
            vals[f[1]] = eval(f[2], {})
    size = (
        vals.get("WM_ARM9WM_BUF_SIZE", 0)
        + vals.get("WM_ARM7WM_BUF_SIZE", 0)
        + vals.get("WM_STATUS_BUF_SIZE", 0)
        + 2 * vals.get("WM_FIFO_BUF_SIZE", 0)
    )
    return size or None


def patch_wm_buffers(tree, kit_dir, fail=None):
    fail = fail or _fail
    size = _kit_wm_buf_size(kit_dir)
    if size is None or size <= 0xF00:
        return
    changed = 0
    for rel, old in WM_BUFFERS:
        path = os.path.join(tree, rel)
        d = open(path).read()
        new = old.replace("[0xF00]", "[0x%X]" % size)
        if new in d:
            continue
        if d.count(old) != 1:
            fail("%s: '%s' not found once" % (rel, old))
        with open(path, "w") as f:
            f.write(d.replace(old, new))
        changed += 1
    print("WM buffers at native size 0x%X: %d changed, %d already set" % (size, changed, len(WM_BUFFERS) - changed), flush=True)


def patch_bg_scr_guard(tree, fail=None):
    fail = fail or _fail
    p = os.path.join(tree, "src", "bg_window.c")
    d = open(p).read()
    if "FULLDEX_HGSS_BG_SCR_GUARD" in d or "sgmScr[8]" in d:
        return
    if d.count(_BG_SCR_OLD) != 1:
        fail("src/bg_window.c: LoadBgVramScr not found once")
    with open(p, "w") as f:
        f.write(d.replace(_BG_SCR_OLD, _BG_SCR_NEW))
    print("bg_window.c: LoadBgVramScr guards NULL screen pointers", flush=True)


def patch_bg_char_guard(tree, fail=None):
    fail = fail or _fail
    p = os.path.join(tree, "src", "bg_window.c")
    d = open(p).read()
    if "FULLDEX_HGSS_BG_CHAR_GUARD" in d or "fdChr[8]" in d:
        return
    if d.count(_BG_CHAR_OLD) != 1:
        fail("src/bg_window.c: LoadBgVramChar not found once")
    with open(p, "w") as f:
        f.write(d.replace(_BG_CHAR_OLD, _BG_CHAR_NEW))
    print("bg_window.c: LoadBgVramChar guards NULL character pointers", flush=True)


def apply_all(tree, kit_dir=None, fail=None):
    """Apply every shared 64-bit native HGSS fix to an unpacked pokeheartgold-pc tree."""
    patch_sound_heap(tree, fail=fail)
    patch_clear_fast(tree, fail=fail)
    patch_fly_sprite(tree, fail=fail)
    if kit_dir is not None:
        patch_wm_buffers(tree, kit_dir, fail=fail)
    patch_bg_scr_guard(tree, fail=fail)
    patch_bg_char_guard(tree, fail=fail)
