#!/usr/bin/env python3
"""hgss_hack.py -- what a native HeartGold / SoulSilver build needs to know about a ROM hack, for every platform.

The native game is the decomp's code with the ROM's files. A hack's files (wild encounters, trainers, Pokemon data,
scripts, maps, text) therefore reach the native game with no work. What a hack changes in the ROM's code (the ARM9
program and its overlays) does not: the build has to carry each such change into the decomp's source. This module
holds that, with no use of any builder package, so the Android, Mac and Linux builds call the same code:

    hack_rom(path, hgss_build=None, fail=None) -> (game, code)   the ROM check of a hack (no clean check)
    rom_arm9(path) -> bytes                                      the ARM9 program as it is in memory at 0x02000000
    patch_marts(tree, rom_or_None, fail=None)                    the hack's Poke Mart lists into src/scrcmd_mart.c
    apply(tree, rom_or_None, fail=None)                          every ported difference (today: patch_marts)
    code_check(path) -> (known, text)                            is the hack's other code the clean game's?
    code_diff(hack, base) -> lines                               ARM9 and overlay differences from another ROM

Sacred Gold and Storm Silver 1.05 (Classic and Complete) change in code only: the Poke Mart lists (ARM9
0x020FBA54..0x020FBC82), and anti-piracy patches (0x02000A18, 0x02000BB4, 0x020D3FA8, 0x020D8C14, 0x020DE16C, and the
secure area below 0x02000800), which the native game has no use for. No overlay differs. code_check tells a hack
with other code changes by a hash of the code outside those places.

As a command (reads ROMs, writes nothing):

    hgss_hack.py check ROM              the game, the fingerprint of its code, code_check's answer
    hgss_hack.py diff HACK BASE         code differences (BASE: a clean dump, or the other version's)
    hgss_hack.py marts ROM              the Poke Mart lists in the ROM's ARM9, by address
    hgss_hack.py encounters ROM N       wild encounter file N (the ROM's a/0/3/7 or a/1/3/6)
    hgss_hack.py trainer ROM N          trainer N: its data and party (a/0/5/5, a/0/5/6)
"""
import hashlib, os, re, shutil, struct, sys

GAMES = {"IPKE": "heartgold", "IPGE": "soulsilver"}   # the header codes the native game is built for (USA)
ARM9_BASE = 0x02000000
BADGE_MART = (0x020FBF22, 19)      # struct { u16 item, tier; }[19]: the shelf every Poke Mart has, by badges
MART_SPAN = (0x020FBA54, 0x020FBC82)
# Places a Sacred Gold / Storm Silver ROM differs from the clean game and the native game does not need (address, bytes)
AP_SPANS = ((0x02000000, 0x0C00), (0x020D3FA8, 4), (0x020D8C14, 8), (0x020DE16C, 4))
# code_hash of the clean code. IPGE: from a clean SoulSilver (USA) dump. IPKE: from Sacred Gold 1.05, whose code outside
# the masked places is taken as clean HeartGold's (Storm Silver Classic 1.05's is clean SoulSilver's, byte for byte).
CLEAN_CODE = {"IPGE": "42cd590ce8e02ef8", "IPKE": "e5d780a51b3e5ee1"}


def _fail(what):
    print("error: %s" % what, flush=True)
    sys.exit(1)


def blz_decode(d):
    """the SDK's compression from the end of the data (ARM9 and overlays); data that is not compressed comes back as is"""
    if len(d) < 8:
        return d
    hdr, inc = struct.unpack_from("<II", d, len(d) - 8)
    if inc == 0:
        return d
    keep = len(d) - (hdr & 0xFFFFFF); src = len(d) - (hdr >> 24); dst = len(d) + inc
    if keep < 0 or src <= 0 or src > len(d) or inc > 0x1000000:
        return d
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


class Rom:
    """a DS ROM's code and files"""
    def __init__(self, path):
        with open(path, "rb") as f:
            self.r = r = f.read()
        self.u = u = lambda o: struct.unpack_from("<I", r, o)[0]
        self.code = r[0x0C:0x10].decode("ascii", "replace")
        self.fat = u(0x48); self.fnt = u(0x40)

    def arm9(self):
        o, n = self.u(0x20), self.u(0x2C)
        return blz_decode(self.r[o:o + n])

    def arm7(self):
        return self.r[self.u(0x30):self.u(0x30) + self.u(0x3C)]

    def file_id(self, fid):
        s, e = struct.unpack_from("<II", self.r, self.fat + fid * 8)
        return self.r[s:e]

    def overlays(self):
        """[(id, ram address, bytes as in memory)] of the ARM9's overlays"""
        o, n = self.u(0x50), self.u(0x54); out = []
        for i in range(0, n - 31, 32):
            oid, ram, _, _, _, _, fid, fl = struct.unpack_from("<8I", self.r, o + i)
            d = self.file_id(fid)
            out.append((oid, ram, blz_decode(d) if (fl >> 24) & 1 else d))
        return out

    def file(self, path):
        """a file of the ROM's file system by its path, such as a/0/3/7"""
        r = self.r; fnt = self.fnt; d = 0xF000
        parts = [p for p in path.split("/") if p]
        for k, want in enumerate(parts):
            o, fid = struct.unpack_from("<IH", r, fnt + (d & 0xFFF) * 8); o += fnt; found = None
            while r[o]:
                t = r[o]; n = t & 0x7F; name = r[o + 1:o + 1 + n].decode("ascii", "replace"); o += 1 + n
                if t & 0x80:
                    sub = struct.unpack_from("<H", r, o)[0]; o += 2
                    if name == want:
                        found = ("d", sub); break
                else:
                    if name == want:
                        found = ("f", fid); break
                    fid += 1
            if found is None:
                raise KeyError(path)
            if found[0] == "f":
                if k != len(parts) - 1:
                    raise KeyError(path)
                return self.file_id(found[1])
            d = found[1]
        raise KeyError(path)


def narc(d):
    """the members of a NARC file"""
    if d[:4] != b"NARC":
        raise ValueError("not a NARC")
    o = struct.unpack_from("<H", d, 0x0C)[0]
    n = struct.unpack_from("<I", d, o + 8)[0]; fatb = o + 12
    fntb = o + struct.unpack_from("<I", d, o + 4)[0]
    img = fntb + struct.unpack_from("<I", d, fntb + 4)[0] + 8
    return [d[img + s:img + e] for s, e in (struct.unpack_from("<II", d, fatb + 8 * i) for i in range(n))]


def fingerprint(path):
    """FullDex's NativeDsFingerprint (as hgss_build.code_fingerprint): FNV-1a over the ARM9, the ARM7, both overlay
    tables and every overlay file as they are in the ROM"""
    with open(path, "rb") as f:
        r = f.read()
    u = lambda o: struct.unpack_from("<I", r, o)[0]
    h = 0xcbf29ce484222325
    def part(o, s):
        nonlocal h
        for b in r[o:o + s]:
            h = ((h ^ b) * 0x100000001b3) & 0xFFFFFFFFFFFFFFFF
    part(u(0x20), u(0x2C)); part(u(0x30), u(0x3C)); fat = u(0x48)
    for tab in (0x50, 0x58):
        o, s = u(tab), u(tab + 4); part(o, s)
        for i in range(0, s - 31, 32):
            fid = struct.unpack_from("<I", r, o + i + 0x18)[0]
            fs, fe = struct.unpack_from("<II", r, fat + fid * 8)
            part(fs, fe - fs)
    return "%016x" % h


def hack_rom(path, hgss_build=None, fail=None):
    """The ROM check of a hack: no clean check, only the header's game code. -> (game, code).
    hgss_build: the builder's module, for its step() line and its table of games (both optional)."""
    fail = fail or getattr(hgss_build, "fail", None) or _fail
    if hgss_build is not None and hasattr(hgss_build, "step"):
        hgss_build.step("rom")
    if not os.path.isfile(path):
        fail("no ROM at %s" % path)
    with open(path, "rb") as f:
        code = f.read(0x10)[0x0C:0x10].decode("ascii", "replace")
    games = {c: v[0] for c, v in hgss_build.GAMES.items()} if hgss_build is not None and hasattr(hgss_build, "GAMES") else GAMES
    if code not in games:
        fail("this ROM is %s; the native game is HeartGold (IPK*) or SoulSilver (IPG*)" % code)
    return games[code], code


def rom_arm9(path):
    """the ROM's ARM9 program as it is in memory at 0x02000000 (the ROM holds it compressed from its end)"""
    return Rom(path).arm9()


def mart_lists(arm9, addrs_counts):
    """{address: items} of the 0xFFFF-ended u16 lists at the addresses; None for one that is not a list of that length"""
    out = {}
    for addr, k in addrs_counts:
        o = addr - ARM9_BASE
        got = struct.unpack_from("<%dH" % k, arm9, o) if 0 <= o and o + 2 * k <= len(arm9) else ()
        out[addr] = None if (not got or got[-1] != 0xFFFF or 0xFFFF in got[:-1]) else list(got)
    return out


def badge_mart(arm9):
    """[(item, tier)] of the shelf every Poke Mart has, or None when the ARM9 has no such table there"""
    o = BADGE_MART[0] - ARM9_BASE
    if o + 4 * BADGE_MART[1] > len(arm9):
        return None
    v = struct.unpack_from("<%dH" % (2 * BADGE_MART[1]), arm9, o)
    rows = list(zip(v[0::2], v[1::2]))
    if any(not (0 < it < 0x220 and 1 <= t <= 9) for it, t in rows):
        return None
    return rows


_LIST = re.compile(r"const u16 _(0[0-9A-F]{7})\[\] = \{([^}]*)\};")
_BADGE = re.compile(r"(const struct BadgeMartItems _%08X\[\] = \{\n)((?:\s*\{[^}]*\},\n)+)(\};)" % BADGE_MART[0])


def patch_marts(tree, rom, fail=None):
    """The Poke Mart lists of a hack, written into the tree's src/scrcmd_mart.c. The decomp names each list by its
    address (const u16 _020FBA68[] = {...}), the same in HeartGold and SoulSilver, so each list's items are read from
    the ROM's ARM9 there; the shelf by badges (struct BadgeMartItems) likewise. A list that does not end with 0xFFFF
    where the source's does means the ROM's code is laid out another way: that stops the build.
    rom None: the clean lists back (a work folder a hack was built in). The clean file is kept beside it as
    scrcmd_mart.c.fulldex-clean."""
    fail = fail or _fail
    p = os.path.join(tree, "src", "scrcmd_mart.c"); clean = p + ".fulldex-clean"
    if not os.path.exists(clean):
        if rom is None:
            return
        shutil.copyfile(p, clean)
    with open(clean) as f:
        s = f.read()
    if rom is not None:
        a = rom_arm9(rom); n = [0, 0]
        def one(m):
            k = len([e for e in m.group(2).split(",") if e.strip()])
            got = mart_lists(a, [(int(m.group(1), 16), k)])[int(m.group(1), 16)]
            if got is None:
                fail("this ROM's ARM9 has no Poke Mart list at 0x%s: its code is not laid out as the clean game's" % m.group(1))
            n[0] += 1
            return "const u16 _%s[] = { %s };" % (m.group(1), ", ".join("0xFFFF" if v == 0xFFFF else str(v) for v in got))
        s = _LIST.sub(one, s)
        if n[0] < 30:
            fail("src/scrcmd_mart.c is not as FullDex's hack build expects (%d Poke Mart lists found)" % n[0])
        m = _BADGE.search(s)
        if m and len(re.findall(r"\{[^}]*\}", m.group(2))) == BADGE_MART[1]:
            rows = badge_mart(a)
            if rows is None:
                fail("this ROM's ARM9 has no badge shelf at 0x%08X: its code is not laid out as the clean game's" % BADGE_MART[0])
            s = s[:m.start()] + m.group(1) + "".join("    { %d, %d },\n" % r for r in rows) + m.group(3) + s[m.end():]
            n[1] = len(rows)
        print("Poke Mart lists from the ROM: %d%s" % (n[0], ", and the shelf by badges (%d items)" % n[1] if n[1] else ""), flush=True)
    with open(p) as f:
        if f.read() == s:
            return
    with open(p, "w") as f:
        f.write(s)


def apply(tree, rom, fail=None):
    """every difference of the hack's code the native build carries, into the tree (rom None: the clean game back)"""
    patch_marts(tree, rom, fail)


def code_hash(rom):
    """a hash of the ROM's code outside the places a hack of the Sacred Gold kind changes: the ARM9 as in memory with
    the Poke Mart lists, the badge shelf and the anti-piracy places zeroed, the ARM7 and every overlay as in memory"""
    if not isinstance(rom, Rom):
        rom = Rom(rom)
    a = bytearray(rom.arm9())
    spans = list(AP_SPANS) + [(MART_SPAN[0], MART_SPAN[1] - MART_SPAN[0]), (BADGE_MART[0], 4 * BADGE_MART[1])]
    for addr, n in spans:
        o = addr - ARM9_BASE
        a[o:o + n] = bytes(len(a[o:o + n]))
    h = hashlib.sha1(bytes(a)); h.update(rom.arm7())
    for oid, ram, d in rom.overlays():
        h.update(struct.pack("<II", oid, ram)); h.update(d)
    return h.hexdigest()[:16]


def code_check(path):
    """(known, text): known True when the hack's code outside its Poke Mart lists and anti-piracy places is the clean
    game's, so the native build (the decomp's code with apply()) plays the hack as its ROM does"""
    rom = Rom(path); h = code_hash(rom); want = CLEAN_CODE.get(rom.code)
    if want is None:
        return False, "%s: no clean code is known for this game" % rom.code
    if h == want:
        return True, "%s: the code outside the Poke Mart lists is the clean game's (code hash %s)" % (rom.code, h)
    return False, ("%s: code hash %s is not the clean game's %s: this hack changes other code, which the native "
                   "game does not carry (see hgss_hack.py diff)" % (rom.code, h, want))


def _ranges(a, b, gap=8):
    out = []; n = min(len(a), len(b)); i = 0
    while i < n:
        if a[i] != b[i]:
            j = i
            while j < n and a[j] != b[j]:
                j += 1
            if out and i - out[-1][1] <= gap:
                out[-1][1] = j
            else:
                out.append([i, j])
            i = j
        else:
            i += 1
    return out


def code_diff(hack, base, most=40):
    """lines that tell where the code of two ROMs differs: the ARM9 and each overlay, as they are in memory"""
    A = Rom(hack); B = Rom(base); lines = []
    a, b = A.arm9(), B.arm9(); d = _ranges(a, b)
    lines.append("%s against %s: ARM9 %d and %d bytes, %d places differ (%d bytes); ARM7 %s" % (
        A.code, B.code, len(a), len(b), len(d), sum(y - x for x, y in d), "same" if A.arm7() == B.arm7() else "differs"))
    for x, y in d[:most]:
        lines.append("  ARM9 %08X +%d" % (ARM9_BASE + x, y - x))
    oa, ob = A.overlays(), B.overlays()
    if len(oa) != len(ob):
        lines.append("overlays: %d and %d" % (len(oa), len(ob)))
    same = 0
    for (i, ram, x), (_, _, y) in zip(oa, ob):
        if x == y:
            same += 1; continue
        d = _ranges(x, y)
        lines.append("  overlay %d at %08X: %d and %d bytes, %d places differ (%d bytes)" % (i, ram, len(x), len(y), len(d), sum(q - p for p, q in d)))
    lines.append("overlays the same: %d of %d" % (same, min(len(oa), len(ob))))
    return lines


def encounter_file(rom):
    return "a/0/3/7" if rom.code[:3] == "IPK" else "a/1/3/6"


def encounters(path, n):
    """wild encounter file n as a dict: rates, the 12 grass levels, and the morning, day and night species"""
    rom = Rom(path); d = narc(rom.file(encounter_file(rom)))[n]
    return {"rates": list(d[0:5]), "levels": list(d[8:20]),
            "morning": list(struct.unpack_from("<12H", d, 20)), "day": list(struct.unpack_from("<12H", d, 44)),
            "night": list(struct.unpack_from("<12H", d, 68)), "sha1": hashlib.sha1(d).hexdigest()[:12], "size": len(d)}


def trainer(path, n):
    """trainer n: (data bytes, [(level, species, item or None, moves or None)])"""
    rom = Rom(path); t = narc(rom.file("a/0/5/5"))[n]; p = narc(rom.file("a/0/5/6"))[n]
    kind, count = t[0], t[3]; size = 6 + (2 if kind & 2 else 0) + (8 if kind & 1 else 0) + 2; mons = []
    for i in range(count):
        e = p[i * size:(i + 1) * size]
        if len(e) < size:
            break
        lvl, sp = struct.unpack_from("<HH", e, 2); o = 6
        item = None; moves = None
        if kind & 2:
            item = struct.unpack_from("<H", e, o)[0]; o += 2
        if kind & 1:
            moves = list(struct.unpack_from("<4H", e, o)); o += 8
        mons.append((lvl, sp & 0x3FF, item, moves))
    return t, mons


def main(argv):
    if len(argv) < 3 or argv[1] not in ("check", "diff", "marts", "encounters", "trainer"):
        print(__doc__); return 2
    cmd = argv[1]
    if cmd == "check":
        game, code = hack_rom(argv[2])
        print("%s (%s), code fingerprint %s" % (game, code, fingerprint(argv[2])))
        known, text = code_check(argv[2]); print(text)
        return 0 if known else 1
    if cmd == "diff":
        print("\n".join(code_diff(argv[2], argv[3]))); return 0
    if cmd == "marts":
        a = rom_arm9(argv[2]); o = MART_SPAN[0] - ARM9_BASE; cur = []; start = MART_SPAN[0]
        for i in range(o, MART_SPAN[1] - ARM9_BASE, 2):
            v = struct.unpack_from("<H", a, i)[0]
            if v == 0xFFFF:
                print("%08X: %s" % (start, " ".join(str(x) for x in cur))); cur = []; start = ARM9_BASE + i + 2
            else:
                cur.append(v)
        print("badge shelf %08X: %s" % (BADGE_MART[0], badge_mart(a))); return 0
    if cmd == "encounters":
        e = encounters(argv[2], int(argv[3]))
        for k in ("size", "sha1", "rates", "levels", "morning", "day", "night"):
            print("%s: %s" % (k, e[k]))
        return 0
    t, mons = trainer(argv[2], int(argv[3]))
    print("data: %s" % t.hex())
    for m in mons:
        print("level %d species %d item %s moves %s" % m)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
