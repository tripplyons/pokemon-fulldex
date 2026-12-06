// AREA MAP (COMPANION, WHERE YOU ARE): the place you are in drawn from above, a building, a cave or
// the land round you, from the game's own collision data (what the games themselves check each step:
// which tiles are walls, and in Gen 4 which are grass, water, ledges and doors). The DS maps are 3D
// models; their tiles' collision is a plain 32 x 32 grid for each piece of map, kept beside the model:
// Gen 4's land data (u16 a tile: bit 15 a wall, the low byte what the tile is), Gen 5's map files
// (a "WB", "GC" or "RD" container whose second part is the grid after 4 bytes: 8 bytes a tile, or 24 in an "RD"
// (White Forest's), the last four the tile's what-it-is and its flags, bit 0 of those a wall: 0x81 a tree or
// wall, 0x84 ground, as White's Route 1 and the solid pieces round it have them).
// Read from the cart's ROM in place, one piece at a time.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace AreaMap
{
inline uint32_t R32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
inline uint16_t R16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
// Where a file is in the ROM (its name table and allocation table), without copying it.
inline bool RomSpan(const uint8_t* rom, size_t size, std::string path, size_t& begin, size_t& end)
{
    if (!rom || size < 0x200) return false;
    const uint32_t fnt = R32(rom + 0x40), fntSize = R32(rom + 0x44), fat = R32(rom + 0x48), fatSize = R32(rom + 0x4C);
    if ((uint64_t)fnt + fntSize > size || (uint64_t)fat + fatSize > size) return false;
    uint16_t dir = 0xF000;
    for (int depth = 0; depth < 32; depth++)
    {
        const size_t entry = (size_t)(dir & 0xFFF) * 8, slash = path.find('/');
        if (entry + 8 > fntSize) return false;
        size_t pos = R32(rom + fnt + entry);
        uint32_t id = R16(rom + fnt + entry + 4);
        bool descended = false;
        while (pos < fntSize)
        {
            const int tag = rom[fnt + pos++];
            if (!tag) break;
            const size_t n = tag & 127;
            if (pos + n > fntSize) return false;
            const std::string name((const char*)rom + fnt + pos, n);
            pos += n;
            if (tag & 128)
            {
                if (pos + 2 > fntSize) return false;
                const uint16_t sub = R16(rom + fnt + pos);
                pos += 2;
                if (slash != std::string::npos && name == path.substr(0, slash)) { dir = sub; path = path.substr(slash + 1); descended = true; break; }
            }
            else
            {
                if (slash == std::string::npos && name == path)
                {
                    if ((size_t)id * 8 + 8 > fatSize) return false;
                    begin = R32(rom + fat + id * 8); end = R32(rom + fat + id * 8 + 4);
                    return end >= begin && end <= size;
                }
                id++;
            }
        }
        if (!descended) return false;
    }
    return false;
}
// One member of a NARC archive (copied out: a piece of map is a few kilobytes).
inline std::vector<uint8_t> NarcMember(const uint8_t* d, size_t size, int index)
{
    if (size < 16 || memcmp(d, "NARC", 4) || index < 0) return {};
    size_t pos = R16(d + 12), fat = 0, img = 0, imgSize = 0;
    uint32_t count = 0;
    for (int i = 0; i < 4 && pos + 8 <= size; i++)
    {
        const uint32_t len = R32(d + pos + 4);
        if (len < 8 || pos + len > size) return {};
        if (!memcmp(d + pos, "BTAF", 4)) { count = R16(d + pos + 8); fat = pos + 12; }
        if (!memcmp(d + pos, "GMIF", 4)) { img = pos + 8; imgSize = len - 8; }
        pos += len;
    }
    if (!fat || !img || (uint32_t)index >= count || fat + (size_t)index * 8 + 8 > size) return {};
    const uint32_t a = R32(d + fat + index * 8), b = R32(d + fat + index * 8 + 4);
    if (b < a || b > imgSize) return {};
    return std::vector<uint8_t>(d + img + a, d + img + b);
}
// A member of a NARC that is a file of the ROM.
inline std::vector<uint8_t> RomNarcMember(const uint8_t* rom, size_t size, const char* path, int index)
{
    size_t b = 0, e = 0;
    return RomSpan(rom, size, path, b, e) ? NarcMember(rom + b, e - b, index) : std::vector<uint8_t>();
}
// Gen 5: the pieces of a zone round a tile, from the ROM: the zone's matrix (its number at 4 in the zone's
// 48-byte header, a/0/1/2), whose first list is the map files (a word each, 0xFFFFFFFF none) and whose second,
// when it has one, each piece's zone: those of the same zone, reach pieces each way.
struct Piece { int cx = 0, cz = 0, file = 0; };
inline std::vector<Piece> Gen5Pieces(const uint8_t* rom, size_t size, int zone, int pcx, int pcz, int reach)
{
    std::vector<Piece> out;
    const auto zones = RomNarcMember(rom, size, "a/0/1/2", 0);
    if (zone < 0 || (size_t)zone * 48 + 48 > zones.size()) return out;
    const auto m = RomNarcMember(rom, size, "a/0/0/9", R16(zones.data() + zone * 48 + 4));
    if (m.size() < 8) return out;
    const bool zoned = R32(m.data()) != 0;
    const int w = R16(m.data() + 4), h = R16(m.data() + 6);
    if (w <= 0 || h <= 0 || m.size() < 8 + (size_t)w * h * 4 * (zoned ? 2 : 1)) return out;
    for (int z = pcz - reach; z <= pcz + reach; z++)
        for (int x = pcx - reach; x <= pcx + reach; x++)
        {
            if (x < 0 || z < 0 || x >= w || z >= h) continue;
            const size_t i = (size_t)x + (size_t)z * w;
            const uint32_t file = R32(m.data() + 8 + i * 4);
            if (file >= 0x10000) continue;
            if (zoned && !(x == pcx && z == pcz) && (int)R32(m.data() + 8 + ((size_t)w * h + i) * 4) != zone) continue;
            out.push_back({ x, z, (int)file });
        }
    return out;
}
enum Kind : uint8_t { NONE, FLOOR, WALL, GRASS, WATER, DOOR, LEDGE };
// A piece's 32 x 32 tiles (Gen 4: hg, HeartGold's and SoulSilver's land data, which has a part more
// before the tiles). False if the file is not one.
inline bool Gen4Tiles(const std::vector<uint8_t>& f, bool hg, uint8_t out[1024])
{
    if (f.size() < 0x14 || R32(f.data()) != 0x800) return false;
    size_t at = 0x10;
    if (hg) { if (R16(f.data() + 0x10) != 0x1234) return false; at = 0x14 + R16(f.data() + 0x12); }
    if (at + 0x800 > f.size()) return false;
    for (int t = 0; t < 1024; t++)
    {
        const uint16_t a = R16(f.data() + at + t * 2);
        const int b = a & 0xFF;
        // (What a tile is, pret/pokeplatinum's map behaviours: grass 2-7, water 0x10-0x1A, ledges 0x38-0x3F,
        // stairs, doors and warps 0x5E-0x6F.)
        uint8_t k = (a & 0x8000) ? WALL : FLOOR;
        if (b >= 0x02 && b <= 0x07) k = GRASS;
        else if (b >= 0x10 && b <= 0x1A) k = WATER;
        else if (b >= 0x38 && b <= 0x3F) k = LEDGE;
        else if (b >= 0x5E && b <= 0x6F) k = DOOR;
        out[t] = k;
    }
    return true;
}
inline bool Gen5Tiles(const std::vector<uint8_t>& f, uint8_t out[1024])
{
    if (f.size() < 16 || !((f[0] == 'W' && f[1] == 'B') || (f[0] == 'G' && f[1] == 'C') || (f[0] == 'R' && f[1] == 'D'))) return false;
    const uint32_t a = R32(f.data() + 8), b = R32(f.data() + 12);
    if (b < a || b > f.size() || b - a < 4 + 1024 * 8 || R16(f.data() + a) != 32 || R16(f.data() + a + 2) != 32) return false;
    const size_t stride = ((b - a - 4) / 1024) & ~(size_t)3;
    if (stride < 8) return false;
    for (int t = 0; t < 1024; t++) out[t] = (f[a + 4 + t * stride + stride - 2] & 1) ? WALL : FLOOR;
    return true;
}
struct Picture
{
    std::vector<uint32_t> px; int w = 0, h = 0;
    float markerX = -1, markerY = -1;
    bool Ready() const { return w > 0 && h > 0 && !px.empty(); }
};
// The pieces drawn, 4 pixels a tile; the player's tile (global, as the field counts them) marked.
// Walls beside a walkable tile are drawn lighter than the solid rock away from any.
inline Picture Draw(const uint8_t* rom, size_t size, const char* path, bool gen5, bool hg, const std::vector<Piece>& pieces, int px, int pz)
{
    Picture p;
    size_t nb = 0, ne = 0;
    if (pieces.empty() || !RomSpan(rom, size, path, nb, ne)) return p;
    int x0 = pieces[0].cx, x1 = x0, z0 = pieces[0].cz, z1 = z0;
    for (const auto& c : pieces) { x0 = std::min(x0, c.cx); x1 = std::max(x1, c.cx); z0 = std::min(z0, c.cz); z1 = std::max(z1, c.cz); }
    const int tw = (x1 - x0 + 1) * 32, th = (z1 - z0 + 1) * 32;
    std::vector<uint8_t> kind((size_t)tw * th, NONE);
    int drawn = 0;
    for (const auto& c : pieces)
    {
        const auto f = NarcMember(rom + nb, ne - nb, c.file);
        uint8_t t[1024];
        if (!(gen5 ? Gen5Tiles(f, t) : Gen4Tiles(f, hg, t))) continue;
        drawn++;
        for (int i = 0; i < 1024; i++) kind[(size_t)((c.cz - z0) * 32 + i / 32) * tw + (c.cx - x0) * 32 + i % 32] = t[i];
    }
    if (!drawn) return p;
    // (Cropped to what can be walked on, with a tile round it: a small room is not lost in its piece's rock.)
    int lx = tw, hx = -1, lz = th, hz = -1;
    for (int z = 0; z < th; z++)
        for (int x = 0; x < tw; x++)
            if (kind[(size_t)z * tw + x] != NONE && kind[(size_t)z * tw + x] != WALL) { lx = std::min(lx, x); hx = std::max(hx, x); lz = std::min(lz, z); hz = std::max(hz, z); }
    if (hx < 0) return p;
    lx = std::max(0, lx - 2); lz = std::max(0, lz - 2); hx = std::min(tw - 1, hx + 2); hz = std::min(th - 1, hz + 2);
    const int T = 4, cw = hx - lx + 1, ch = hz - lz + 1;
    p.w = cw * T; p.h = ch * T;
    p.px.assign((size_t)p.w * p.h, 0xFF1A1D24u);
    auto at = [&](int x, int z) { return x < 0 || z < 0 || x >= tw || z >= th ? (uint8_t)NONE : kind[(size_t)z * tw + x]; };
    for (int z = lz; z <= hz; z++)
        for (int x = lx; x <= hx; x++)
        {
            const uint8_t k = at(x, z);
            uint32_t c = 0xFF1A1D24u;
            switch (k)
            {
            case FLOOR: c = 0xFFE6E0CFu; break;
            case GRASS: c = 0xFF86C46Au; break;
            case WATER: c = 0xFF5AA5E6u; break;
            case DOOR: c = 0xFFF0A33Cu; break;
            case LEDGE: c = 0xFFC3955Au; break;
            case WALL:
            {
                bool edge = false;
                for (int dz = -1; dz <= 1 && !edge; dz++)
                    for (int dx = -1; dx <= 1 && !edge; dx++) { const uint8_t n = at(x + dx, z + dz); edge = n != NONE && n != WALL; }
                c = edge ? 0xFF5E6878u : 0xFF2C313Bu;
                break;
            }
            default: break;
            }
            for (int yy = 0; yy < T; yy++)
                for (int xx = 0; xx < T; xx++) p.px[(size_t)((z - lz) * T + yy) * p.w + (x - lx) * T + xx] = c;
        }
    const int mx = px - x0 * 32 - lx, mz = pz - z0 * 32 - lz;
    if (mx >= 0 && mz >= 0 && mx < cw && mz < ch) { p.markerX = (mx + 0.5f) / cw; p.markerY = (mz + 0.5f) / ch; }
    return p;
}
}
