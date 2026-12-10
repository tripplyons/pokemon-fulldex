"""Instruction-level edits of a Platinum hack that plat-fulldex.patch does not reproduce.

A byte diff of Renegade Platinum 1.3.0 against a byte-matching clean build (analysis/codediff.py; README.md
lists every range) leaves one code behavior that the native build did not have:

- BattleSystem_TypeMatchup (ov16): the hack points the battle at a longer type chart (326 rows, 18 types)
  but keeps the clean code's row limit (`cmp r1,#112` and `% 112`). Conversion 2 (BtlCmd_TryConversion2)
  is its only caller, so in the hack Conversion 2 sees only the first 112 rows. plat-fulldex.patch reads
  the chart from the ROM (FD_TypeChartFromRom) and uses all of its rows as the limit. port_typematchup_limit
  reads the limit from the ROM's ov16 at build time and caps the row count with it in src/battle/battle_lib.c.

Same contract as tables.py: each porter returns tables.result(...), keeps the clean file as <file>.fdclean
through tables.Tree, and puts the clean file back when the ROM gives the clean behavior. No game bytes are
stored here: the Thumb pattern is built from the clean row count that the tree's source gives.
"""
import os
import re
import struct

try:
    from .tables import result
except ImportError:  # (loaded as a plain file)
    from tables import result

BATTLE_LIB = "src/battle/battle_lib.c"
BATTLE_OVERLAY = 16
# the upstream patch's limit expression in BattleSystem_TypeMatchup (it appears twice)
UPSTREAM_LIMIT = "sFdTypeChart ? sFdTypeChartRows : (int)NELEMS(sTypeMatchupMultipliersBuiltin)"
PORTED_LIMIT = "sFdTypeChart ? FD_HACK_TYPEMATCHUP_ROWS(sFdTypeChartRows) : (int)NELEMS(sTypeMatchupMultipliersBuiltin)"
ROWS_DECL = "static int sFdTypeChartRows = 0;\n"


def _builtin_rows(text):
    """the number of rows of sTypeMatchupMultipliersBuiltin in the (patched) source"""
    m = re.search(r"sTypeMatchupMultipliersBuiltin\[\]\[3\] = \{(.*?)\n\};", text, re.S)
    if not m:
        return None
    return len(re.findall(r"\{[^{}]*\}", m.group(1)))


def find_typematchup_limit(code, ram):
    """(address, limit) of BattleSystem_TypeMatchup's `cmp r1,#L; bcc/bcs; bl RandNext; movs r1,#L`, the
    function whose literal pool holds the chart's address, +1 and +2; None when not exactly one is found"""
    n = len(code) // 2
    h = struct.unpack("<%dH" % n, code[: n * 2])
    hits = []
    for i in range(n - 6):
        if h[i] & 0xFF00 != 0x2900 or h[i + 1] & 0xFE00 != 0xD200:
            continue
        if h[i + 2] & 0xF800 != 0xF000 or h[i + 3] & 0xF800 != 0xF800:
            continue
        lim = h[i] & 0xFF
        if h[i + 4] != 0x2100 | lim:
            continue
        # the literal pool: three words chart, chart+1, chart+2 within the next 0x40 bytes
        start = (2 * i + 3) & ~3
        words = [struct.unpack_from("<I", code, o)[0] for o in range(start, min(len(code) - 3, start + 0x40), 4)]
        if any(words[k + 1] == words[k] + 1 and words[k + 2] == words[k] + 2 for k in range(len(words) - 2)):
            hits.append((ram + 2 * i, lim))
    return hits[0] if len(hits) == 1 else None


def port_typematchup_limit(tree, rom):
    name = "BattleSystem_TypeMatchup row limit"
    files = []
    if not os.path.exists(tree.path(BATTLE_LIB)):
        return result(name, "not found", note="no %s in the tree" % BATTLE_LIB)
    clean = tree.clean_text(BATTLE_LIB)
    if clean.count(UPSTREAM_LIMIT) != 2 or ROWS_DECL not in clean:
        tree.write_text(BATTLE_LIB, clean)
        return result(name, "not found", note="the tree's %s has no FD_TypeChartFromRom limit to cap (is plat-fulldex.patch applied?)" % BATTLE_LIB)
    n_clean = _builtin_rows(clean)
    if BATTLE_OVERLAY >= len(rom.overlays):
        tree.write_text(BATTLE_LIB, clean)
        return result(name, "not found", note="the ROM has no overlay %d" % BATTLE_OVERLAY)
    ram, code = rom.area(BATTLE_OVERLAY)
    hit = find_typematchup_limit(code, ram)
    if hit is None:
        tree.write_text(BATTLE_LIB, clean)
        return result(name, "not found", note="no single `cmp r1,#n` with the chart's literal pool in ov%d; the chart's full length is kept" % BATTLE_OVERLAY)
    where, lim = hit
    if not 1 <= lim <= 255:
        tree.write_text(BATTLE_LIB, clean)
        return result(name, "not found", where, note="limit %d out of range" % lim)
    text = clean.replace(UPSTREAM_LIMIT, PORTED_LIMIT)
    text = text.replace(ROWS_DECL, ROWS_DECL +
                        "/* fd hack (tools/native/hacks/plat/code_edits.py): BattleSystem_TypeMatchup's row limit in the ROM's\n"
                        "   ov%d (cmp r1,#%d at %08x); the code there keeps it when the hack's chart is longer */\n"
                        "#define FD_HACK_TYPEMATCHUP_ROWS(r) ((r) < %d ? (r) : %d)\n" % (BATTLE_OVERLAY, lim, where, lim, lim))
    if tree.write_text(BATTLE_LIB, text):
        files.append(BATTLE_LIB)
    note = "clean source has %s rows" % n_clean
    return result(name, "ported", where,
                  ["Conversion 2 reads at most %d rows of the ROM's type chart (ov%d cmp r1,#%d)" % (lim, BATTLE_OVERLAY, lim)],
                  files, note)


# porter -> the code area it reads; apply() skips a porter (and puts its file back) when that area is the
# clean game's
PORTERS = [(port_typematchup_limit, BATTLE_OVERLAY, [BATTLE_LIB])]


def restore(tree, files):
    """put files back to their clean copies; the ones put back"""
    back = []
    for rel in files:
        if os.path.exists(tree.path(rel) + ".fdclean"):
            tree.write_text(rel, tree.clean_text(rel))
            back.append(rel)
    return back
