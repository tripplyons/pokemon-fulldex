"""Read a Platinum ROM's code: the header, the ARM9 (decompressed) and the overlays (decompressed).

Stdlib only. Nothing here writes to the ROM.
"""
import hashlib
import struct


def _u32(b, o):
    return struct.unpack_from("<I", b, o)[0]


def blz_decompress(data):
    """Nitro's backward LZ (the ARM9's and overlays' compression); data ends with its 8-byte footer"""
    end = len(data)
    info, extra = struct.unpack_from("<II", data, end - 8)
    hdr, comp = info >> 24, info & 0xFFFFFF
    out = bytearray(data) + bytearray(extra)
    src, dst, stop = end - hdr, end + extra, end - comp
    while src > stop:
        src -= 1
        flags = data[src]
        for _ in range(8):
            if src <= stop:
                break
            if flags & 0x80:
                hi, lo = data[src - 1], data[src - 2]
                src -= 2
                n, disp = (hi >> 4) + 3, (((hi & 0xF) << 8) | lo) + 3
                for _ in range(n):
                    dst -= 1
                    out[dst] = out[dst + disp]
            else:
                src -= 1
                dst -= 1
                out[dst] = data[src]
            flags = (flags << 1) & 0xFF
    return bytes(out)


class Rom:
    """the code areas of one NDS ROM: arm9 (bytes at ARM9_RAM), overlay(i) -> (ram, bytes)"""

    ARM9_RAM = 0x02000000

    def __init__(self, path):
        self.path = path
        with open(path, "rb") as f:
            self.header = f.read(0x200)
            self._f = f
            h = self.header
            self.title = h[0:12].rstrip(b"\0").decode("ascii", "replace")
            self.code = h[12:16].decode("ascii", "replace")
            self.revision = h[0x1E]
            a9off, self.arm9_ram, a9size = _u32(h, 0x20), _u32(h, 0x28), _u32(h, 0x2C)
            fat = _u32(h, 0x48)
            to, ts = _u32(h, 0x50), _u32(h, 0x54)
            f.seek(a9off)
            a9 = f.read(a9size)
            self.arm9 = self._arm9_decompressed(a9)
            f.seek(to)
            table = f.read(ts)
            self.overlays = []
            for k in range(ts // 32):
                ovid, ram, size, bss, s0, s1, fid, flags = struct.unpack_from("<8I", table, k * 32)
                f.seek(fat + fid * 8)
                start, stop = struct.unpack("<II", f.read(8))
                f.seek(start)
                b = f.read(stop - start)
                if flags & 0x01000000:
                    b = blz_decompress(b)
                self.overlays.append((ram, b))

    def _arm9_decompressed(self, a9):
        mark = a9.find(struct.pack("<II", 0xDEC00621, 0x2106C0DE))
        if mark < 0x1C:
            return a9
        params = mark - 0x1C
        comp_end = _u32(a9, params + 0x14)
        if not comp_end:
            return a9
        n = comp_end - self.arm9_ram
        out = bytearray(blz_decompress(a9[:n]) + a9[n:])
        struct.pack_into("<I", out, params + 0x14, 0)  # as the clean build's main.sbin is stored
        return bytes(out)

    def area(self, ov):
        """(ram, bytes) of the ARM9 (ov < 0) or an overlay"""
        if ov < 0:
            return self.arm9_ram, self.arm9
        return self.overlays[ov]

    def sha1(self, ov):
        return hashlib.sha1(self.area(ov)[1]).hexdigest()
