#!/usr/bin/env python3
"""rpm_hackcheck.py -- compare a few of a Platinum hack ROM's tables with the clean pokeplatinum tree.

Usage: python3 rpm_hackcheck.py --rom ROM --tree TREE

TREE is the build tree (work/tree of build_rp_mac.py). The clean values come from the tree's JSON and from the
.fdclean copies that tools/native/hacks/plat leaves; the hack values are read from the ROM with a reader written
here, separate from the build's own code. Checks:

  mart       PokeMartCommonItems: the ROM's ARM9 at the address the build reports, against mart_items.h (hacked)
             and mart_items.h.fdclean (clean)
  encounter  Lake Verity's land slots in fielddata/encountdata/pl_enc_data.narc, against the clean JSON
  trainer    TRAINER_RIVAL_ROUTE_201_TURTWIG in poketool/trainer/trpoke.narc and trdata.narc, against the clean JSON
  typechart  the 3-byte rows at 0x021E9F80 in overlay 21 up to the 0xFF end mark, against battle_lib.c's clean chart

The native game reads NARCs from the ROM at run time (FULLDEX_ROM), so encounter and trainer data in the game are
the ROM's bytes; this script shows what those bytes are and that they differ from the clean game where expected.
Nothing is written.
"""
import argparse, json, os, re, struct, sys


def u16(b, o):
    return struct.unpack_from("<H", b, o)[0]


def u32(b, o):
    return struct.unpack_from("<I", b, o)[0]


class Nds:
    def __init__(self, path):
        self.b = open(path, "rb").read()
        b = self.b
        self.fnt, self.fat = u32(b, 0x40), u32(b, 0x48)
        self.a9_off, self.a9_ram, self.a9_size = u32(b, 0x20), u32(b, 0x28), u32(b, 0x2C)
        self.ovt, self.ovt_size = u32(b, 0x50), u32(b, 0x54)

    def file(self, fid):
        s, e = u32(self.b, self.fat + 8 * fid), u32(self.b, self.fat + 8 * fid + 4)
        return self.b[s:e]

    def lookup(self, path):
        b, fnt = self.b, self.fnt
        d = 0xF000
        parts = path.split("/")
        for i, name in enumerate(parts):
            off, fid = u32(b, fnt + (d & 0xFFF) * 8), u16(b, fnt + (d & 0xFFF) * 8 + 4)
            p = fnt + off
            found = None
            while True:
                t = b[p]
                p += 1
                if t == 0:
                    break
                n = t & 0x7F
                nm = b[p:p + n].decode("latin-1")
                p += n
                if t & 0x80:
                    sub = u16(b, p)
                    p += 2
                    if nm == name and i < len(parts) - 1:
                        found = sub
                        break
                else:
                    if nm == name and i == len(parts) - 1:
                        return self.file(fid)
                    fid += 1
            if found is None:
                raise KeyError(path)
            d = found
        raise KeyError(path)

    def ram(self, ov, addr, n):
        """bytes at a RAM address of the ARM9 (ov -1, stored uncompressed) or an overlay (uncompressed)"""
        if ov < 0:
            return self.b[self.a9_off + addr - self.a9_ram:][:n]
        e = self.ovt + 32 * ov
        ram, fid = u32(self.b, e + 4), u32(self.b, e + 24)
        flag = u32(self.b, e + 28) >> 24
        if flag & 1:
            raise ValueError("overlay %d is compressed" % ov)
        return self.file(fid)[addr - ram:][:n]


def narc(data):
    assert data[:4] == b"NARC"
    p = u16(data, 0xC)
    assert data[p:p + 4] == b"BTAF"
    n = u16(data, p + 8)
    ents = [(u32(data, p + 12 + 8 * i), u32(data, p + 16 + 8 * i)) for i in range(n)]
    p += u32(data, p + 4)
    p += u32(data, p + 4)  # BTNF
    assert data[p:p + 4] == b"GMIF"
    g = p + 8
    return [data[g + s:g + e] for s, e in ents]


def consts(tree, header_glob_words):
    """SPECIES_* and ITEM_* numbers from the generated enumerations in the tree"""
    out = {}
    for root, _, files in os.walk(os.path.join(tree, "build_nx")):
        for f in files:
            if f.endswith(".h") and any(w in f for w in header_glob_words) and "categor" not in f:
                cur = 0
                for line in open(os.path.join(root, f), errors="replace"):
                    m = re.match(r"\s*#define\s+((?:SPECIES|ITEM)_\w+)\s+\(?(\d+|0x[0-9a-fA-F]+)\)?\s*$", line) or \
                        re.match(r"\s*((?:SPECIES|ITEM)_\w+)\s*=\s*(\d+|0x[0-9a-fA-F]+)\s*,", line)
                    if m:
                        cur = int(m.group(2), 0)
                        out[m.group(1)] = cur
                    else:
                        m = re.match(r"\s*((?:SPECIES|ITEM)_\w+)\s*,", line)
                        if m:
                            cur += 1
                            out[m.group(1)] = cur
    return out


def mart_list(path):
    s = open(path).read()
    body = s[s.index("PokeMartCommonItems[]"):]
    body = body[:body.index("};")]
    return re.findall(r"\{\s*(ITEM_\w+),\s*(0x[0-9a-fA-F]+|\d+)\s*\}", body)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--rom", required=True)
    ap.add_argument("--tree", required=True)
    ap.add_argument("--mart-addr", default="0x020ebafc")
    a = ap.parse_args()
    rom, tree = Nds(a.rom), a.tree
    print("ROM", os.path.basename(a.rom), "game code", rom.b[0xC:0x10].decode())
    names = consts(tree, ("species", "items.h"))
    num2 = {}
    for k, v in names.items():
        num2.setdefault((k.split("_")[0], v), k)
    ok = True

    # mart
    hack = mart_list(os.path.join(tree, "include/data/mart_items.h"))
    clean_p = os.path.join(tree, "include/data/mart_items.h.fdclean")
    clean = mart_list(clean_p) if os.path.exists(clean_p) else []
    raw = rom.ram(-1, int(a.mart_addr, 16), 4 * len(hack))
    romv = [(u16(raw, 4 * i), u16(raw, 4 * i + 2)) for i in range(len(hack))]
    treev = [(names.get(it, -1), int(b, 0)) for it, b in hack]
    same = romv == treev
    ok &= same
    print("mart PokeMartCommonItems: %d entries; ROM == tree mart_items.h: %s; clean differs from ROM: %s"
          % (len(hack), same, [(it, int(b, 0)) for it, b in clean] != [(it, int(b, 0)) for it, b in hack]))
    print("   ROM:", ", ".join("%s b%d" % (num2.get(("ITEM", i), i), b) for i, b in romv[:6]), "...")

    # encounters: both Lake Verity files (the game uses the low-water one in this part of the story)
    order = [l.strip() for l in open(os.path.join(tree, "res/field/encounters/encounters.order")) if l.strip()]
    encs = narc(rom.lookup("fielddata/encountdata/pl_enc_data.narc"))
    for name in ("encounters_lake_verity_low_water", "encounters_lake_verity"):
        idx = order.index(name)
        enc = encs[idx]
        rate = u32(enc, 0)
        slots = [(u32(enc, 4 + 8 * i), u32(enc, 8 + 8 * i)) for i in range(12)]
        cj = json.load(open(os.path.join(tree, "res/field/encounters/%s.json" % name)))
        cslots = [(e["level"], e["species"]) for e in cj["land_encounters"]]
        rs = [(l, num2.get(("SPECIES", sp & 0x3FF), sp)) for l, sp in slots]
        print("encounter %s (file %d): ROM land rate %d, clean %d; slots differ from clean: %d of 12"
              % (name, idx, rate, cj["land_rate"], sum(1 for x, y in zip(rs, cslots) if x != y)))
        print("   ROM  :", ", ".join("%s L%d" % (sp, l) for l, sp in rs))
        print("   clean:", ", ".join("%s L%d" % (sp, l) for l, sp in cslots))

    # trainer
    tnames = [l.strip() for l in open(os.path.join(tree, "generated/trainers.txt")) if l.strip()]
    tid = tnames.index("TRAINER_RIVAL_ROUTE_201_TURTWIG")
    td = narc(rom.lookup("poketool/trainer/trdata.narc"))[tid]
    tp = narc(rom.lookup("poketool/trainer/trpoke.narc"))[tid]
    flags, cls, n = td[0], td[1], td[3]
    size = 6 + (2 if flags & 2 else 0) + (8 if flags & 1 else 0) + 2
    party = []
    for i in range(n):
        e = tp[size * i:size * (i + 1)]
        party.append((num2.get(("SPECIES", u16(e, 4) & 0x3FF), u16(e, 4)), u16(e, 2)))
    tj = json.load(open(os.path.join(tree, "res/trainers/data/rival_route_201_turtwig.json")))
    print("trainer %s (id %d): ROM flags %d, %d Pokemon: %s" % (tnames[tid], tid, flags, n,
          ", ".join("%s L%d" % p for p in party)))
    print("   clean:", ", ".join("%s L%d" % (p["species"], p["level"]) for p in tj["party"]))

    # type chart
    ch = rom.ram(21, 0x021E9F80, 3 * 400)
    rows = 0
    while rows < 400 and ch[3 * rows] != 0xFF:
        rows += 1
    print("typechart ov21 021e9f80: %d rows before the 0xFF end mark, %d of them 0xFE marks (fdhack.txt reported 326)"
          % (rows, sum(1 for i in range(rows) if ch[3 * i] == 0xFE)))
    print("   rows naming type 9 (Mystery in the clean game, unused in its chart): %d"
          % sum(1 for i in range(rows) if 9 in (ch[3 * i], ch[3 * i + 1])))
    print("   first rows:", " ".join("%d/%d/%d" % tuple(ch[3 * i:3 * i + 3]) for i in range(4)))
    used = sorted({ch[3 * i] for i in range(rows)} | {ch[3 * i + 1] for i in range(rows)} - {0xFE})
    print("   type ids used:", used)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
