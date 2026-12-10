"""codediff.py -- diff a Platinum ROM's ARM9 and overlays against a byte-matching clean build, by function.

    python3 codediff.py ROM CLEAN_BUILD [--areas -1,11,16,21,73] [--gap 8] [--asm]

CLEAN_BUILD is the build folder of the decompilation's matching build (pret/pokeplatinum, `ninja main.nef`,
all of platinum.us/sbins_*.sha1 OK): it holds main.sbin, the overlays' <name>.sbin and main.nef.xMAP; the
overlay names come from ../platinum.us/main.lsf.in. For every area that differs, the script prints each
differing byte range (ranges closer than --gap bytes are merged), the symbols it overlaps (function or data,
section, object file) and, with --asm, the bytes of both sides. Stdlib only; reads the ROM, writes nothing.
"""
import argparse
import os
import re
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import nds  # noqa: E402

SYM = re.compile(r"^\s+([0-9A-F]{8}) ([0-9A-F]{8}) (\.\w+)\s+(\S+)\t\((.*)\)\s*$")


def read_xmap(path):
    """section name ('main', 'battle', ...) -> sorted [(addr, size, sect, name, obj)]"""
    out, cur = {}, None
    for line in open(path, encoding="latin-1"):
        if line.startswith("# ."):
            cur = line[3:].strip()
            out.setdefault(cur, [])
            continue
        if line.startswith("# Memory map"):
            break
        m = SYM.match(line)
        if m and cur:
            a, s = int(m.group(1), 16), int(m.group(2), 16)
            out[cur].append((a, s, m.group(3), m.group(4), m.group(5).strip()))
    for k in out:
        out[k].sort()
    return out


def ranges(a, b, gap):
    n = min(len(a), len(b))
    out, i = [], 0
    while i < n:
        if a[i] != b[i]:
            j = i
            last = i
            while j < n and j - last <= gap:
                if a[j] != b[j]:
                    last = j
                j += 1
            out.append((i, last + 1))
            i = last + 1
        else:
            i += 1
    if len(a) != len(b):
        out.append((n, max(len(a), len(b))))
    return out


def symbols_at(syms, lo, hi):
    """symbols overlapping [lo, hi); a symbol of size 0 (a label) counts when it is inside"""
    hit = []
    for a, s, sect, name, obj in syms:
        end = a + max(s, 1)
        if end > lo and a < hi:
            hit.append((a, s, sect, name, obj))
    if not hit:  # the nearest symbol before lo
        before = [x for x in syms if x[0] <= lo]
        if before:
            hit.append(before[-1])
    return hit


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("rom")
    ap.add_argument("build")
    ap.add_argument("--areas", default="-1,11,16,21,73")
    ap.add_argument("--gap", type=int, default=8)
    ap.add_argument("--asm", action="store_true")
    a = ap.parse_args()
    rom = nds.Rom(a.rom)
    names = [l.split()[1] for l in open(os.path.join(a.build, "..", "platinum.us", "main.lsf.in"))
             if l.startswith("Overlay ")]
    xmap = read_xmap(os.path.join(a.build, "main.nef.xMAP"))
    for k in [int(x) for x in a.areas.split(",")]:
        name = "main" if k < 0 else names[k]
        ram, hack = rom.area(k)
        clean = open(os.path.join(a.build, name + ".sbin"), "rb").read()
        if k < 0:
            hack = hack[: len(clean)]
        rs = ranges(clean, hack, a.gap)
        print("== %s (%s) ram %08x: clean %d bytes, hack %d bytes, %d ranges, %d bytes differ" % (
            "ARM9" if k < 0 else "ov%d" % k, name, ram, len(clean), len(hack), len(rs),
            sum(1 for x, y in zip(clean, hack) if x != y) + abs(len(clean) - len(hack))))
        syms = xmap.get(name, [])
        for lo, hi in rs:
            hit = symbols_at(syms, ram + lo, ram + hi)
            desc = "; ".join("%s %s+%x (%s, %08x %x)" % (sect, n, max(0, ram + lo - sa), obj, sa, ss)
                             for sa, ss, sect, n, obj in hit[:4])
            if len(hit) > 4:
                desc += "; +%d more" % (len(hit) - 4)
            print("%08x-%08x %5d  %s" % (ram + lo, ram + hi, hi - lo, desc))
            if a.asm and hi - lo <= 64:
                print("    clean %s\n    hack  %s" % (clean[lo:hi].hex(), hack[lo:hi].hex()))


if __name__ == "__main__":
    main()
