"""Renegade Platinum (and other in-place Platinum hacks) for the native Platinum build.

    import plat  # tools/native/hacks/plat
    rep = plat.apply(tree, rom_path, log=print)   # -> {"hack", "changed", "report"}

tree is the pokeplatinum tree after plat-fulldex.patch and before plat_gen / compile. apply() compares the
ROM's ARM9 and overlays with the clean game's (the SHA-1 lists the tree has in platinum.us/), then ports
the compiled tables (tables.py) and the instruction edits (code_edits.py) the hack changed and the upstream
patch does not read at run time into the tree's sources, from the ROM's own bytes. Stdlib only.

- idempotent: every file it changes is kept as <file>.fdclean and the clean values are read from there, so a
  second run gives the same tree; a run with the clean ROM, another game or an unknown hack whose tables are
  not found puts every changed file back and says so.
- no game data in this package: the values come from the ROM at build time and go only into the tree.

What the hack changes and who handles it: see REGIONS below and README.md.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
try:
    from . import nds, tables, code_edits
except ImportError:  # (loaded as a plain file, not as a package)
    sys.path.insert(0, HERE)
    import nds  # noqa: E402
    import tables  # noqa: E402
    import code_edits  # noqa: E402

PLATINUM_CODES = ("CPUE", "CPUF", "CPUD", "CPUI", "CPUS", "CPUJ", "CPUK")
RP_130_ARM9_SHA1 = "59cacc82b45f79276396f323521d866c3ce07440"  # Renegade Platinum 1.3.0's ARM9, decompressed

# Every code area Renegade Platinum 1.3.0 changes (found by SHA-1 against the clean build and by searching
# each compiled table of the decomp in the hack's ARM9 and overlays), and where it is handled.
REGIONS = [
    ("ARM9 sMapHeaders (0x020E601C, 14232 bytes)", "upstream", "plat-fulldex.patch FD_MapHeadersFromRom, at run time"),
    ("ARM9 shiny threshold (0x02075E50 cmp #8)", "upstream", "g_fdShinyOdds, at run time"),
    ("ARM9 sTMHMMoves (0x020F0BFC)", "this module", "port_tm_moves: TM57, TM62, TM83, TM85, TM88 teach other moves"),
    ("ARM9 Veilstone 3F lists (PokeMartSpecialties at 0x02100B1C)", "this module", "port_marts"),
    ("ARM9 sGameCornerPrizeData (0x020EC018)", "this module", "port_game_corner"),
    ("ARM9 sPokemonIconPaletteIndex (0x020F0780)", "this module", "port_icon_palettes"),
    ("ov11 sMovePaletteMystery (Fairy's palette)", "upstream", "FD_MovePalettesFromRom, at run time"),
    ("ov16 obedience badge check (0x0224E1D0)", "upstream", "g_fdObeyBadges, at run time"),
    ("ov16 type chart pointers (8 literals -> 0x021E9F80, an 18-type chart in ov21)", "upstream",
     "FD_TypeChartFromRom, at run time"),
    ("ov21 PokedexGraphics_GetAnimIDfromType (0x021DF180) and the chart at 0x021E9F80", "upstream",
     "FD_DexTypeAnimFromRom / FD_TypeChartFromRom, at run time"),
    ("ov16 BattleSystem_TypeMatchup row limit (cmp r1,#112 kept while the chart has 326 rows)", "this module",
     "code_edits.port_typematchup_limit: Conversion 2 reads only the first 112 rows, as in the hack"),
    ("ov73 intro Pokemon (0x021D1CD4 and 0x021D2308, sprite and cry)", "upstream", "g_fdIntroSpecies, at run time"),
]
# A byte diff against a byte-matching clean build (pret/pokeplatinum, every platinum.us/sbins_*.sha1 line OK;
# analysis/codediff.py) finds no other change in these five areas: README.md lists every range.


def _clean_sha1s(tree):
    """name -> SHA-1 of the clean build's binaries (platinum.us/sbins_*.sha1), and the overlay names in order"""
    d = os.path.join(tree, "platinum.us")
    sums = {}
    for fn in ("sbins_shared.sha1", "sbins_rev1.sha1", "sbins_rev0.sha1"):
        p = os.path.join(d, fn)
        if not os.path.exists(p):
            continue
        for line in open(p, encoding="utf-8"):
            parts = line.split()
            if len(parts) == 2:
                sums.setdefault(parts[1].lstrip("*")[: -len(".sbin")], set()).add(parts[0])
    names = []
    lsf = os.path.join(d, "main.lsf.in")
    if os.path.exists(lsf):
        names = [l.split()[1] for l in open(lsf, encoding="utf-8") if l.startswith("Overlay ")]
    return sums, names


def differing_areas(tree, rom):
    """the code areas (-1 = ARM9, else overlay number) whose bytes differ from the clean game's; None when
    the tree has no SHA-1 lists to compare with"""
    sums, names = _clean_sha1s(tree)
    if not sums or not names:
        return None
    out = []
    if rom.sha1(-1) not in sums.get("main", ()):
        out.append(-1)
    for k in range(len(rom.overlays)):
        if k >= len(names) or rom.sha1(k) not in sums.get(names[k], ()):
            out.append(k)
    return out


def _area_name(k):
    return "ARM9" if k < 0 else "ov%d" % k


def apply(tree, rom_path, log=print):
    """port the ROM's compiled-table changes into tree; see the module's text"""
    tree = os.path.abspath(tree)
    t = tables.Tree(tree)
    report = []

    def say(s):
        report.append(s)
        if log:
            log("hack(plat): " + s)

    try:
        rom = nds.Rom(rom_path)
    except Exception as e:  # (not a ROM)
        back = t.restore_all()
        say("cannot read %s (%s); the tree is the clean game's%s" % (rom_path, e, ", %d files put back" % len(back) if back else ""))
        return {"hack": None, "changed": back, "report": report}
    if rom.code not in PLATINUM_CODES:
        back = t.restore_all()
        say("%s is %s, not Platinum: nothing to port%s" % (os.path.basename(rom_path), rom.code, ", %d files put back" % len(back) if back else ""))
        return {"hack": None, "changed": back, "report": report}

    diff = differing_areas(tree, rom)
    if diff == []:
        back = t.restore_all()
        say("the ROM's ARM9 and overlays are the clean game's: nothing to port%s" % (", %d files put back" % len(back) if back else ""))
        return {"hack": None, "changed": back, "report": report}
    hack = "Renegade Platinum 1.3.0" if rom.sha1(-1) == RP_130_ARM9_SHA1 else "unknown Platinum hack"
    say("%s (%s rev %d): code areas that differ from the clean game: %s" % (
        hack, rom.code, rom.revision, "unknown (no SHA-1 lists in the tree)" if diff is None else ", ".join(_area_name(k) for k in diff)))
    code_areas = {area for _, area, _ in code_edits.PORTERS}
    if diff is not None and -1 not in diff and not code_areas & set(diff):
        back = t.restore_all()
        say("the ARM9 and ov%s are the clean game's: no table or code of this module differs%s" % (
            ", ov".join(str(a) for a in sorted(code_areas)), ", %d files put back" % len(back) if back else ""))
        return {"hack": hack, "changed": back, "report": report}

    changed = set()
    porters = list(tables.PORTERS)
    for porter, area, files in code_edits.PORTERS:
        if diff is not None and area not in diff:
            back = code_edits.restore(t, files)
            say("%s: %s is the clean game's%s" % (porter.__name__, _area_name(area), ", put back" if back else ""))
        else:
            porters.append(porter)
    for porter in porters:
        try:
            r = porter(t, rom)
        except Exception as e:  # (one table's failure does not stop the others)
            r = tables.result(porter.__name__, "error", note="%s: %s" % (type(e).__name__, e))
        where = r["where"]
        if isinstance(where, dict):
            where = ", ".join("%s %08x" % kv for kv in sorted(where.items()))
        elif isinstance(where, int):
            where = "%08x" % where
        say("%s: %s%s%s" % (r["name"], r["status"], " at " + where if where else "", " (" + r["note"] + ")" if r["note"] else ""))
        for c in r["changes"]:
            say("    " + c)
        changed.update(r["files"])
    for name, who, how in REGIONS:
        if who != "this module":
            say("region %s: %s (%s)" % (name, who, how))
    # a file left changed from an earlier run that no porter wrote this time is put back by the porters
    # themselves (Tree.write_text puts back a file whose new text equals its clean copy)
    say("%d files changed in the tree" % len(changed))
    return {"hack": hack, "changed": sorted(changed), "report": report}


def main(argv=None):
    import argparse
    ap = argparse.ArgumentParser(description="port a Platinum hack's compiled-table changes into a pokeplatinum tree")
    ap.add_argument("tree")
    ap.add_argument("rom")
    a = ap.parse_args(argv)
    r = apply(a.tree, a.rom)
    return 0 if r is not None else 1


if __name__ == "__main__":
    sys.exit(main())
