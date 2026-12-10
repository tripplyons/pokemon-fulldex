#!/usr/bin/env python3
"""test_code_edits.py -- unit test of code_edits.py on synthetic Thumb code (no game bytes).

    python3 tools/native/hacks/plat/test_code_edits.py [--ov16 BIN]

Builds a small code area with BattleSystem_TypeMatchup's shape (cmp r1,#n; bcc; bl; movs r1,#n; a literal
pool with chart, chart+1, chart+2) and checks that find_typematchup_limit finds n, that a second look-alike
makes it refuse, and that the source edit caps the upstream limit. With --ov16 (a dumped battle overlay, for
example from analysis/dump_areas.py) it also prints what it finds there. Exit 0 when every check holds.
"""
import argparse
import importlib.util
import os
import struct
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
RAM = 0x02200000


def load():
    spec = importlib.util.spec_from_file_location("fd_hack_plat", os.path.join(HERE, "__init__.py"),
                                                  submodule_search_locations=[HERE])
    m = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = m
    spec.loader.exec_module(m)
    return m


def fake_function(n, chart=0x021F0000):
    h = [0xB538, 0x1C15, 0x2900 | n, 0xD305, 0xF000, 0xF800, 0x2100 | n, 0xF000, 0xF800, 0x1C01, 0xBD38, 0x46C0]
    code = struct.pack("<%dH" % len(h), *h)
    return code + struct.pack("<III", chart, chart + 1, chart + 2)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ov16")
    a = ap.parse_args()
    m = load()
    ce = m.code_edits
    ok = True

    def check(cond, what):
        nonlocal ok
        print(("ok: " if cond else "FAIL: ") + what)
        ok &= bool(cond)

    pad = b"\x00\x00" * 8
    one = pad + fake_function(112) + pad
    check(ce.find_typematchup_limit(one, RAM) == (RAM + 16 + 4, 112), "finds cmp r1,#112 in one look-alike")
    check(ce.find_typematchup_limit(pad + fake_function(144) + pad, RAM)[1] == 144, "reads a changed limit (144)")
    check(ce.find_typematchup_limit(one + fake_function(112), RAM) is None, "refuses when two look-alikes exist")
    nopool = pad + fake_function(112)[:-12] + b"\x00" * 12 + pad
    check(ce.find_typematchup_limit(nopool, RAM) is None, "refuses without the chart's literal pool")

    # the source edit, on a stand-in battle_lib.c holding the upstream patch's lines
    with tempfile.TemporaryDirectory() as d:
        os.makedirs(os.path.join(d, "src", "battle"))
        rel = ce.BATTLE_LIB
        src = ("static const u8 sTypeMatchupMultipliersBuiltin[][3] = {\n    { 0, 5, 5 },\n    { 0xFF, 0xFF, 0 },\n};\n"
               + ce.ROWS_DECL
               + "    if (idx >= (%s)) {\n        idx = r %% (%s);\n" % (ce.UPSTREAM_LIMIT, ce.UPSTREAM_LIMIT))
        open(os.path.join(d, rel), "w").write(src)
        tree = m.tables.Tree(d)

        class Rom:
            overlays = [None] * 17

            def area(self, k):
                return RAM, one

        r = ce.port_typematchup_limit(tree, Rom())
        text = open(os.path.join(d, rel)).read()
        check(r["status"] == "ported" and text.count("FD_HACK_TYPEMATCHUP_ROWS(sFdTypeChartRows)") == 2
              and "#define FD_HACK_TYPEMATCHUP_ROWS(r) ((r) < 112 ? (r) : 112)" in text, "caps both upstream limits at 112")
        check(os.path.exists(os.path.join(d, rel) + ".fdclean"), "keeps the clean file as .fdclean")
        r2 = ce.port_typematchup_limit(tree, Rom())
        check(open(os.path.join(d, rel)).read() == text and r2["status"] == "ported", "a second run gives the same file")
        back = ce.restore(tree, [rel])
        check(back == [rel] and open(os.path.join(d, rel)).read() == src
              and not os.path.exists(os.path.join(d, rel) + ".fdclean"), "restore() puts the clean file back")

    if a.ov16:
        hit = ce.find_typematchup_limit(open(a.ov16, "rb").read(), 0x0223B140)
        print("ov16 %s: %s" % (a.ov16, "cmp r1,#%d at %08x" % (hit[1], hit[0]) if hit else "not found"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
