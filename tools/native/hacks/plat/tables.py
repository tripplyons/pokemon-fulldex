"""The compiled tables that Renegade Platinum changes and plat-fulldex.patch does not read from the ROM.

Each porter takes the clean values from the tree's own sources (C, JSON, the generated/*.txt enums), finds
the same table in the ROM's ARM9 by matching those values, reads the ROM's values there and writes the ones
that differ back into the tree's sources. Nothing here holds game data: the values come from the ROM at
build time and go only into the build tree.

A porter returns a dict: name, status ("ported", "same", "not found"), where (RAM address), changes (list of
strings), files (tree-relative paths it changed).
"""
import json
import os
import re
import struct

ARM9 = -1


# ---- the tree ---------------------------------------------------------------------------------------------

class Tree:
    """the pokeplatinum tree; every file it changes is first copied to <file>.fdclean, and the clean values
    are always read from that copy, so apply() can run again (same result) or for another ROM"""

    def __init__(self, root):
        self.root = root
        self.changed = []
        self._enums = {}

    def path(self, rel):
        return os.path.join(self.root, rel)

    def clean_text(self, rel):
        p = self.path(rel)
        src = p + ".fdclean" if os.path.exists(p + ".fdclean") else p
        with open(src, encoding="utf-8") as f:
            return f.read()

    def write_text(self, rel, text):
        """write text, or put back the clean file when text equals it"""
        p = self.path(rel)
        clean = self.clean_text(rel)
        if text == clean:
            if os.path.exists(p + ".fdclean"):
                os.replace(p + ".fdclean", p)
            return False
        if not os.path.exists(p + ".fdclean"):
            os.rename(p, p + ".fdclean")
        with open(p, "w", encoding="utf-8") as f:
            f.write(text)
        self.changed.append(rel)
        return True

    def restore_all(self):
        """every file a previous apply() changed goes back to its clean copy; the paths put back"""
        back = []
        for d, _, files in os.walk(self.root):
            if os.sep + ".git" in d or os.sep + "build" in d:
                continue
            for fn in files:
                if fn.endswith(".fdclean"):
                    p = os.path.join(d, fn)
                    os.replace(p, p[: -len(".fdclean")])
                    back.append(os.path.relpath(p[: -len(".fdclean")], self.root))
        return back

    def enum(self, txt):
        """generated/<txt>: the names in order (a name's value is its index), as plat_gen.py reads them"""
        if txt not in self._enums:
            with open(self.path(os.path.join("generated", txt)), encoding="utf-8") as f:
                names = [l.split()[0] for l in f if l.strip() and not l.startswith("#")]
            self._enums[txt] = (names, {n: i for i, n in enumerate(names)})
        return self._enums[txt]


# ---- finding a table in a code area ---------------------------------------------------------------------

def locate(area, clean, align=2, chunk=8, valid=None, need=0.5):
    """where in area a table like clean (bytes) is: the offset whose bytes agree most with clean, voted by
    exact chunks of clean found in area; None when fewer than need of its bytes agree or valid(offset) fails"""
    n = len(clean)
    votes = {}
    for c in range(0, n - chunk + 1, chunk):
        piece = clean[c : c + chunk]
        if not piece.strip(b"\0") or len(set(piece)) < 2:
            continue  # (a run of one byte value is everywhere)
        i = area.find(piece)
        hits = 0
        while i >= 0 and hits < 64:
            base = i - c
            if base >= 0 and base % align == 0 and base + n <= len(area):
                votes[base] = votes.get(base, 0) + 1
            hits += 1
            i = area.find(piece, i + 1)
    best, best_eq = None, -1
    for base, _ in sorted(votes.items(), key=lambda kv: -kv[1])[:32]:
        eq = sum(1 for a, b in zip(area[base : base + n], clean) if a == b)
        if eq > best_eq and (valid is None or valid(base)):
            best, best_eq = base, eq
    if best is None or best_eq < need * n:
        return None, best_eq
    return best, best_eq


def u16s(b):
    return list(struct.unpack("<%dH" % (len(b) // 2), b[: len(b) // 2 * 2]))


def pack16(v):
    return struct.pack("<%dH" % len(v), *v)


def name_of(names, v, fallback="%d"):
    return names[v] if 0 <= v < len(names) else fallback % v


def result(name, status, where=None, changes=(), files=(), note=""):
    return {"name": name, "status": status, "where": where, "changes": list(changes), "files": list(files),
            "note": note}


# ---- TM and HM moves (src/item.c sTMHMMoves, made from res/items/data/*.json teachesMove) -----------------

def port_tm_moves(tree, rom):
    """the moves TM01-TM92 and HM01-HM08 teach"""
    name = "TM/HM moves (sTMHMMoves, ARM9)"
    items, _ = tree.enum("items.txt")
    moves, move_id = tree.enum("moves.txt")
    tms = []  # (item json rel, move name) in the order plat_gen.py writes the table
    for n in items:
        if not n.startswith("ITEM_") or n.startswith("ITEM_UNUSED_"):
            continue
        rel = os.path.join("res", "items", "data", n[5:].lower() + ".json")
        if not os.path.exists(tree.path(rel)):
            continue
        d = json.loads(tree.clean_text(rel))
        if d.get("fieldUseFunc") == "ITEM_USE_FUNC_TM_HM":
            tms.append((rel, d["teachesMove"]))
    if not tms or any(m not in move_id for _, m in tms):
        return result(name, "not found", note="the tree's TM items do not name known moves")
    clean = pack16([move_id[m] for _, m in tms])
    ram, area = rom.area(ARM9)
    ok = lambda o: all(0 < v < len(moves) for v in u16s(area[o : o + len(clean)]))
    off, eq = locate(area, clean, valid=ok, need=0.7)
    if off is None:
        return result(name, "not found", note="best match %d of %d bytes" % (eq, len(clean)))
    got = u16s(area[off : off + len(clean)])
    changes, files = [], []
    for k, ((rel, m), v) in enumerate(zip(tms, got)):
        text = tree.clean_text(rel)
        if v != move_id[m]:
            label = ("TM%02d" % (k + 1)) if k < 92 else ("HM%02d" % (k - 91))
            changes.append("%s: %s -> %s" % (label, m, moves[v]))
            text = re.sub(r'("teachesMove"\s*:\s*)"%s"' % re.escape(m), r'\1"%s"' % moves[v], text, count=1)
        if tree.write_text(rel, text):
            files.append(rel)
    return result(name, "ported" if changes else "same", ram + off, changes, files)


# ---- icon palettes (src/pokemon_icon.c sPokemonIconPaletteIndex, made from res/pokemon/*/data.json) -------

ICON_ALT = [("deoxys/forms/attack", "ICON_DEOXYS_ATTACK"), ("deoxys/forms/defense", "ICON_DEOXYS_DEFENSE"),
            ("deoxys/forms/speed", "ICON_DEOXYS_SPEED"), ("wormadam/forms/sandy", "ICON_WORMADAM_SANDY"),
            ("wormadam/forms/trash", "ICON_WORMADAM_TRASH"), ("giratina/forms/origin", "ICON_GIRATINA_ORIGIN"),
            ("shaymin/forms/sky", "ICON_SHAYMIN_SKY"), ("rotom/forms/heat", "ICON_ROTOM_HEAT"),
            ("rotom/forms/wash", "ICON_ROTOM_WASH"), ("rotom/forms/frost", "ICON_ROTOM_FROST"),
            ("rotom/forms/fan", "ICON_ROTOM_FAN"), ("rotom/forms/mow", "ICON_ROTOM_MOW")]  # as plat_gen.py


def _icon_enum(tree, species_id):
    """ICON_* name -> index, from the template's enum FormIconIndex (it starts at SPECIES_EGG)"""
    t = tree.clean_text(os.path.join("tools", "dataproc", "data", "species_icon_palettes.h.template"))
    body = t.split("enum FormIconIndex", 1)[1].split("}", 1)[0]
    out, v = {}, None
    for m in re.finditer(r"(ICON_\w+)\s*(?:=\s*(\w+))?\s*,", body):
        v = species_id[m.group(2)] if m.group(2) else v + 1
        out[m.group(1)] = v
    return out


def port_icon_palettes(tree, rom):
    """which of the three icon palettes each Pokemon's and form's menu icon uses"""
    name = "icon palettes (sPokemonIconPaletteIndex, ARM9)"
    species, species_id = tree.enum("species.txt")
    try:
        icon_id = _icon_enum(tree, species_id)
    except Exception as e:  # (a tree of another layout)
        return result(name, "not found", note="no enum FormIconIndex: %s" % e)
    egg, bad_egg, none = species_id["SPECIES_EGG"], species_id["SPECIES_BAD_EGG"], species_id["SPECIES_NONE"]
    slots = {}  # index -> (json rel, form or None)

    def index(key):
        return icon_id[key] if key in icon_id else species_id.get(key)

    def take(rel, stem, icon):
        pal = json.loads(tree.clean_text(rel)).get("icon_palette")
        if isinstance(pal, int):
            if index(icon) is not None:
                slots[index(icon)] = (rel, None, pal)
            return
        for form, k in pal or []:
            key = icon if form == "base" else "ICON_%s_%s" % (stem.upper(), form.upper())
            if index(key) is not None:
                slots[index(key)] = (rel, form, k)

    for i, n in enumerate(species):
        stem = n[len("SPECIES_"):].lower()
        rel = os.path.join("res", "pokemon", stem, "data.json")
        if not os.path.exists(tree.path(rel)):
            continue
        icon = "ICON_EGG" if i == egg else "ICON_MANAPHY_EGG" if i == bad_egg else n
        take(rel, stem, icon)
    for d, icon in ICON_ALT:
        rel = os.path.join("res", "pokemon", d, "data.json")
        if os.path.exists(tree.path(rel)):
            take(rel, d, icon)
    size = max(slots) + 1
    clean = bytearray(size)
    for idx, (_, _, k) in slots.items():
        clean[idx] = k
    ram, area = rom.area(ARM9)
    ok = lambda o: max(area[o : o + size]) <= 5
    off, eq = locate(area, bytes(clean), align=1, chunk=16, valid=ok, need=0.7)
    if off is None:
        return result(name, "not found", note="best match %d of %d bytes" % (eq, size))
    got = area[off : off + size]
    per_file = {}
    changes = []
    for idx in sorted(slots):
        rel, form, k = slots[idx]
        if got[idx] != k:
            per_file.setdefault(rel, []).append((form, got[idx]))
            label = name_of(species, idx) if idx < egg else [n for n, v in icon_id.items() if v == idx][0]
            changes.append("%s%s: %d -> %d" % (label, "" if form in (None, "base") else " (%s)" % form, k, got[idx]))
    files = []
    for rel in sorted(set(r for r, _, _ in slots.values())):
        text = tree.clean_text(rel)
        for form, v in per_file.get(rel, []):
            if form is None:
                text = re.sub(r'("icon_palette"\s*:\s*)\d+', r"\g<1>%d" % v, text, count=1)
            else:
                head, rest = text.split('"icon_palette"', 1)
                rest = re.sub(r'(\[\s*"%s"\s*,\s*)\d+' % re.escape(form), r"\g<1>%d" % v, rest, count=1)
                text = head + '"icon_palette"' + rest
        if tree.write_text(rel, text):
            files.append(rel)
    return result(name, "ported" if changes else "same", ram + off, changes, files)


# ---- Poke Marts (include/data/mart_items.h) --------------------------------------------------------------

_LIST = re.compile(r"const u16 (\w+)\[\] = \{(.*?)\};", re.S)
_PTRS = re.compile(r"const u16 \*(\w+)\[\] = \{(.*?)\};", re.S)
_COMMON = re.compile(r"(const PokeMartCommonItem PokeMartCommonItems\[\] = \{)(.*?)(\};)", re.S)
MART_RELS = os.path.join("include", "data", "mart_items.h")
MART_ENUMS = {"PokeMartSpecialties": ("items.txt", "ITEM_"),
              "VeilstoneDeptStoreDecorationStocks": ("goods.txt", "UG_GOOD_"),
              "SunyshoreMarketDailyStocks": ("seals.txt", "")}


def _value(tok, ids):
    tok = tok.strip()
    if tok == "SHOP_ITEM_END":
        return 0xFFFF
    if tok in ids:
        return ids[tok]
    return int(tok, 0)


def port_marts(tree, rom):
    """the Poke Mart lists: the common list (by badges), each mart's own list, the decorations, the seals"""
    name = "Poke Mart lists (mart_items.h, ARM9)"
    text = tree.clean_text(MART_RELS)
    lists = {m.group(1): m.group(2) for m in _LIST.finditer(text)}
    ram, area = rom.area(ARM9)
    changes, notes, where = [], [], {}
    new_bodies = {}

    def read_list(addr, limit=128):
        o = addr - ram
        out = []
        while 0 <= o < len(area) - 1 and len(out) < limit:
            v = struct.unpack_from("<H", area, o)[0]
            if v == 0xFFFF:
                return out
            out.append(v)
            o += 2
        return None

    for m in _PTRS.finditer(text):
        table = m.group(1)
        if table not in MART_ENUMS:
            continue
        names, ids = tree.enum(MART_ENUMS[table][0])
        members = [x.split("=")[-1].strip() for x in m.group(2).split(",") if x.strip()]
        clean = {}
        for mem in members:
            if mem in lists:
                clean[mem] = [_value(t, ids) for t in lists[mem].split(",") if t.strip()]
                if clean[mem] and clean[mem][-1] == 0xFFFF:
                    clean[mem] = clean[mem][:-1]
        # the pointer table: N words pointing into the ARM9 at lists that are mostly the clean ones
        found = {}
        for k, mem in enumerate(members):
            if mem not in clean:
                continue
            i = area.find(pack16(clean[mem] + [0xFFFF]))
            while i >= 0:
                if i % 2 == 0:
                    found.setdefault(k, []).append(ram + i)
                i = area.find(pack16(clean[mem] + [0xFFFF]), i + 1)
        best, best_score = None, 0
        for k, addrs in found.items():
            for a in addrs:
                j = area.find(struct.pack("<I", a))
                while j >= 0:
                    base = j - 4 * k
                    if base >= 0 and base % 4 == 0 and base + 4 * len(members) <= len(area):
                        ptrs = struct.unpack_from("<%dI" % len(members), area, base)
                        if all(ram <= p < ram + len(area) for p in ptrs):
                            score = sum(1 for kk, mem in enumerate(members) if read_list(ptrs[kk]) == clean.get(mem))
                            if score > best_score:
                                best, best_score = base, score
                    j = area.find(struct.pack("<I", a), j + 1)
        if best is None or best_score * 2 < len(members):
            notes.append("%s: not found" % table)
            continue
        where[table] = ram + best
        ptrs = struct.unpack_from("<%dI" % len(members), area, best)
        for k, mem in enumerate(members):
            got = read_list(ptrs[k])
            if got is None or mem not in clean:
                notes.append("%s[%d]: unreadable" % (table, k))
                continue
            if got != clean[mem]:
                prefix = MART_ENUMS[table][1]
                show = lambda v: name_of(names, v)
                changes.append("%s: %s -> %s" % (mem, ", ".join(show(v)[len(prefix):] for v in clean[mem]),
                                                 ", ".join(show(v)[len(prefix):] for v in got)))
                new_bodies[mem] = "".join("\n    %s," % name_of(names, v) for v in got) + "\n    SHOP_ITEM_END\n"

    # the common list: (item, badges needed) pairs, as many as the clean game has
    cm = _COMMON.search(text)
    if cm:
        names, ids = tree.enum("items.txt")
        pairs = re.findall(r"\{\s*(\w+)\s*,\s*(\w+)\s*\}", cm.group(2))
        clean = [(_value(a, ids), int(b, 0)) for a, b in pairs]
        cb = b"".join(struct.pack("<HH", a, b) for a, b in clean)
        ok = lambda o: all(0 < a < len(names) and b <= 8 for a, b in struct.iter_unpack("<HH", area[o : o + len(cb)]))
        off, eq = locate(area, cb, align=4, valid=ok, need=0.6)
        if off is None:
            notes.append("PokeMartCommonItems: not found")
        else:
            where["PokeMartCommonItems"] = ram + off
            got = list(struct.iter_unpack("<HH", area[off : off + len(cb)]))
            if got != clean:
                changes.append("PokeMartCommonItems: %s" % "; ".join(
                    "%s/%d -> %s/%d" % (name_of(names, a)[5:], b, name_of(names, c)[5:], d)
                    for (a, b), (c, d) in zip(clean, got) if (a, b) != (c, d)))
                new_bodies["PokeMartCommonItems"] = "".join(
                    "\n    { %s, 0x%X }," % (name_of(names, a), b) for a, b in got) + "\n"

    out = text
    for mem, body in new_bodies.items():
        if mem == "PokeMartCommonItems":
            out = _COMMON.sub(lambda m: m.group(1) + body + m.group(3), out, count=1)
        else:
            out = re.sub(r"(const u16 %s\[\] = \{)(.*?)(\};)" % re.escape(mem),
                         lambda m: m.group(1) + body + m.group(3), out, count=1, flags=re.S)
    files = [MART_RELS] if tree.write_text(MART_RELS, out) else []
    status = "ported" if changes else ("same" if where else "not found")
    return result(name, status, where, changes, files, "; ".join(notes))


# ---- Game Corner prizes (src/scrcmd_game_corner_prize.c sGameCornerPrizeData) -------------------------

GC_REL = os.path.join("src", "scrcmd_game_corner_prize.c")
_GC = re.compile(r"(static const GameCornerPrize sGameCornerPrizeData\[\] = \{)(.*?)(\};)", re.S)


def port_game_corner(tree, rom):
    """the Veilstone Game Corner's prizes and their prices in coins"""
    name = "Game Corner prizes (sGameCornerPrizeData, ARM9)"
    text = tree.clean_text(GC_REL)
    m = _GC.search(text)
    if not m:
        return result(name, "not found", note="no sGameCornerPrizeData in " + GC_REL)
    names, ids = tree.enum("items.txt")
    pairs = re.findall(r"\{\s*(\w+)\s*,\s*(\w+)\s*\}", m.group(2))
    clean = [(_value(a, ids), int(b, 0)) for a, b in pairs]
    cb = b"".join(struct.pack("<HH", a, b) for a, b in clean)
    ram, area = rom.area(ARM9)

    def ok(o):
        for a, b in struct.iter_unpack("<HH", area[o : o + len(cb)]):
            if not (0 < a < len(names)) or not (0 < b <= 50000):
                return False
        return True

    # (a hack may change most items; the prices, 1000s in a row, anchor it, so chunks of 4 bytes vote)
    off, eq = locate(area, cb, align=4, chunk=4, valid=ok, need=0.25)
    if off is None:
        return result(name, "not found", note="best match %d of %d bytes" % (eq, len(cb)))
    got = list(struct.iter_unpack("<HH", area[off : off + len(cb)]))
    changes = ["%d: %s %d -> %s %d" % (k, name_of(names, a)[5:], b, name_of(names, c)[5:], d)
               for k, ((a, b), (c, d)) in enumerate(zip(clean, got)) if (a, b) != (c, d)]
    out = text
    if changes:
        body = "".join("\n        { %s, %d }," % (name_of(names, a), b) for a, b in got) + "\n    "
        out = _GC.sub(lambda mm: mm.group(1) + body + mm.group(3), text, count=1)
    files = [GC_REL] if tree.write_text(GC_REL, out) else []
    return result(name, "ported" if changes else "same", ram + off, changes, files)


PORTERS = [port_tm_moves, port_marts, port_game_corner, port_icon_palettes]
