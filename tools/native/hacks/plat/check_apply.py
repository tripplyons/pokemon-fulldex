#!/usr/bin/env python3
"""check_apply.py -- run apply() on a copy of a pokeplatinum tree and print the report.

    python3 tools/native/hacks/plat/check_apply.py --tree TREE --rom ROM [--copy DIR] [--keep]

TREE is a pokeplatinum tree after plat-fulldex.patch (for example WORK/tree of build_rp_mac.py). The script
copies the files apply() may touch (res/items/data, res/pokemon, include/data, src/scrcmd_game_corner_prize.c,
src/battle/battle_lib.c,
generated, platinum.us, tools/dataproc/data) into DIR (default: a temporary folder), then checks:
  0. files that an earlier apply() left changed in TREE are put back in the copy first;
  1. apply() reports and changes files (battle_lib.c, when listed, holds FD_HACK_TYPEMATCHUP_ROWS);
  2. a second apply() gives the same files (idempotent);
  3. apply() with a file that is not a Platinum ROM puts every file back to the clean copy.
Exit 0 when all three hold.
"""
import argparse, filecmp, hashlib, importlib.util, os, shutil, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
CODE_EDIT_MARK = "src/battle/battle_lib.c"  # code_edits.port_typematchup_limit writes FD_HACK_TYPEMATCHUP_ROWS here
PARTS = ["res/items/data", "res/pokemon", "include/data", "src/scrcmd_game_corner_prize.c", "src/battle/battle_lib.c", "generated",
         "platinum.us", "tools/dataproc/data"]


def load():
    spec = importlib.util.spec_from_file_location("fd_hack_plat", os.path.join(HERE, "__init__.py"),
                                                  submodule_search_locations=[HERE])
    m = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = m
    spec.loader.exec_module(m)
    return m


def digest(root):
    h = {}
    for d, _, fs in os.walk(root):
        for f in fs:
            p = os.path.join(d, f)
            h[os.path.relpath(p, root)] = hashlib.sha1(open(p, "rb").read()).hexdigest()
    return h


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tree", required=True)
    ap.add_argument("--rom", required=True)
    ap.add_argument("--copy")
    ap.add_argument("--keep", action="store_true")
    a = ap.parse_args()
    dst = a.copy or tempfile.mkdtemp(prefix="plat-hack-")
    shutil.rmtree(dst, ignore_errors=True)
    for p in PARTS:
        s = os.path.join(a.tree, p)
        if os.path.isdir(s):
            shutil.copytree(s, os.path.join(dst, p))
        elif os.path.exists(s):
            os.makedirs(os.path.dirname(os.path.join(dst, p)), exist_ok=True)
            shutil.copy2(s, os.path.join(dst, p))
            if os.path.exists(s + ".fdclean"):  # (the clean copy an earlier apply() kept)
                shutil.copy2(s + ".fdclean", os.path.join(dst, p) + ".fdclean")
    m = load()
    left = m.tables.Tree(dst).restore_all()  # a tree that apply() already ran on: start from its clean copy
    if left:
        print("put back %d files left changed by an earlier apply()" % len(left))
    before = digest(dst)
    r1 = m.apply(dst, a.rom)
    after1 = digest(dst)
    r2 = m.apply(dst, a.rom, log=None)
    after2 = digest(dst)
    ok = True
    print("hack: %s; files changed: %d" % (r1["hack"], len(r1["changed"])))
    for f in r1["changed"]:
        print("  " + f)
    if CODE_EDIT_MARK in r1["changed"] and "FD_HACK_TYPEMATCHUP_ROWS" not in open(os.path.join(dst, CODE_EDIT_MARK)).read():
        print("FAIL: %s is listed as changed but has no FD_HACK_TYPEMATCHUP_ROWS" % CODE_EDIT_MARK); ok = False
    for line in r1["report"]:
        if "row limit" in line or "code_edits" in line or "port_typematchup_limit" in line:
            print("  report: " + line)
    if after1 != after2 or r1["changed"] != r2["changed"]:
        print("FAIL: a second apply() changed the tree"); ok = False
    else:
        print("ok: a second apply() gives the same tree")
    junk = os.path.join(dst, "not-a-rom.bin")
    open(junk, "wb").write(b"\0" * 0x200)
    r3 = m.apply(dst, junk, log=None)
    os.remove(junk)
    if digest(dst) != before:
        print("FAIL: a non-Platinum file did not put the tree back"); ok = False
    else:
        print("ok: a non-Platinum file puts the tree back (%d files)" % len(r3["changed"]))
    if not a.keep and not a.copy:
        shutil.rmtree(dst, ignore_errors=True)
    elif a.keep:
        m.apply(dst, a.rom, log=None)
        print("kept: %s" % dst)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
