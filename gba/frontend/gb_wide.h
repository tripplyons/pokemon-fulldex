#pragma once
// Widescreen for the Game Boy games (FullDex: Red, Blue, Yellow, Gold, Silver, Crystal): the columns either side of the game's 160, drawn from
// the game's own map. The Game Boy's background map is 32 tiles (256 pixels) round and the games keep
// only what they show (and the next column) in it, so the renderer (mgba-wide.patch, gb.wideExtra) asks
// here for each tile out there; this reads it from the map in the game's memory, as the game itself would
// draw it on a wider screen. Each frame it first checks its answers against the 160 the game drew: where
// they don't agree (a battle, the title, a full-screen menu) it answers nothing and the renderer keeps the
// background map's own.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include <mgba/core/core.h>
#include <mgba/internal/gb/gb.h>
#include <mgba/internal/gb/renderers/software.h>

#include "gb_wide_syms.h"

namespace GbWide
{

// The wide patch (wide-patches/<name>-wide.ips) for a cartridge, if it has one.
inline const char* PatchFor(const std::string& sha1)
{
    static const struct { const char* sha1; const char* name; } kPatches[] = {
        { "d8b8a3600a465308c9953dfa04f0081c05bdcb94", "gold" }, { "49b163f7e57702bc939d642a18f591de55d92dae", "silver" },
        { "f4cd194bdee0d04ca4eac29e09b8e4e9d818c133", "crystal10" }, { "f2f52230b536214ef7c9924f483392993e226cfb", "crystal" },
        { "ea9bcae617fdf159b045185467ae58b2e4a48b9a", "red" }, { "d7037c83e1ae5b39bde3c30787637ba1d4c48ce2", "blue" },
        { "cc7d03262ebfaf2f06772c1a480c7d9d5f4a38e1", "yellow" },
    };
    for (const auto& p : kPatches)
        if (sha1 == p.sha1) return p.name;
    return nullptr;
}

struct Layer
{
    mCore* core = nullptr;
    const Gen2Place* g2 = nullptr;
    const Gen1Place* g1 = nullptr;
    uint8_t attrOf[256] = {}; // (Red, Blue, Yellow: each tile's attributes as the 160 has them this frame)
    bool active = false;          // (this frame: the map's answers agree with the 160)
    int checkedFrame = -1;
    unsigned frame = 0;
    unsigned framesOn = 0, framesOff = 0;

    uint8_t R(uint16_t a, int seg) const { return (uint8_t)core->rawRead8(core, a, seg); }
    uint16_t R16(uint16_t a, int seg) const { return (uint16_t)(R(a, seg) | R(a + 1, seg) << 8); }
    static int FloorDiv(int v, int d) { return v >= 0 ? v / d : -((-v + d - 1) / d); }

    // Gold, Silver, Crystal: the tile and attributes at screen pixel (x, y), from the map.
    bool Gen2(int x, int y, int scx, int scy, uint8_t& tile, uint8_t& attr) const
    {
        const Gen2Place& p = *g2;
        // (The screen's top-left tile is at wBGMapAnchor in the background map; the pixel's tile is
        // counted from there, round the 256, as signed.)
        const uint16_t anchor = R16(p.bgAnchor, 1);
        const int acol = anchor & 31, arow = (anchor >> 5) & 31;
        int v = (scx + x - 8 * acol) & 255, w = (scy + y - 8 * arow) & 255;
        // (Left of the screen it is -64 to 15 from the anchor, right of it 144 to 223, while a step
        // scrolls: the side says which; rows -16 to 159.)
        if (x < 0 && v >= 128) v -= 256;
        if (w >= 200) w -= 256;
        const int sx = 2 * R(p.metaX, 1) + FloorDiv(v, 8), sy = 2 * R(p.metaY, 1) + FloorDiv(w, 8);
        const int bx = FloorDiv(sx, 4), by = FloorDiv(sy, 4);
        const int stride = R(p.mapWidth, 1) + 6;
        const int at = R16(p.mapAnchor, 1) + bx + by * stride;
        if (at < p.mapBlocks || at >= p.mapBlocks + 1300) return false;
        uint8_t block = R((uint16_t)at, 0);
        if (!block) block = R(p.borderBlock, 1);
        // (LoadMetatiles: block * 16 through an 8-bit double, so blocks past 128 wrap, as in the game.)
        const uint16_t off = (uint16_t)(((block * 2) & 0xFF) * 8 + 4 * (sy & 3) + (sx & 3));
        tile = R((uint16_t)(R16(p.blocksAddr, 1) + off), R(p.blocksBank, 1));
        const uint8_t pal = R((uint16_t)(R16(p.tilesetPals, 1) + (tile >> 1)), p.palsBank);
        uint8_t nib = (tile & 1) ? (pal >> 4) : (pal & 0xF);
        if (p.crystal)
            tile &= 0x7F; // (Crystal: the bank in the palette's bit 3, the tile in the low 7 bits)
        else if (nib & 8)
            nib = R((uint16_t)(p.groupPals + R(p.mapGroup, 1) - 1), p.groupPalsBank); // (a roof: the map group's)
        attr = nib;
        return true;
    }

    // Red, Blue, Yellow: the same from their map (wOverworldMap, the view's top-left block, the block's
    // tiles from the tileset in ROM); the attributes as the 160's tiles have them.
    bool Gen1(int x, int y, int scx, int scy, uint8_t& tile, uint8_t& attr) const
    {
        const Gen1Place& p = *g1;
        const uint16_t vp = R16(p.vramPtr, 0);
        const int acol = vp & 31, arow = (vp >> 5) & 31;
        int v = (scx + x - 8 * acol) & 255, w = (scy + y - 8 * arow) & 255;
        if (x < 0 && v >= 128) v -= 256;
        if (w >= 200) w -= 256;
        const int sx = 2 * R(p.xBlock, 0) + FloorDiv(v, 8), sy = 2 * R(p.yBlock, 0) + FloorDiv(w, 8);
        const int bx = FloorDiv(sx, 4), by = FloorDiv(sy, 4);
        const int stride = R(p.mapWidth, 0) + 6;
        const int at = R16(p.viewPtr, 0) + bx + by * stride;
        if (at < p.overworldMap || at >= p.overworldMap + 1300) return false;
        const uint8_t block = R((uint16_t)at, 0);
        tile = R((uint16_t)(R16(p.blocksPtr, 0) + block * 16 + 4 * (sy & 3) + (sx & 3)), R(p.tilesetBank, 0));
        attr = attrOf[tile];
        return true;
    }
    bool Map(int x, int y, int scx, int scy, uint8_t& tile, uint8_t& attr) const
    {
        return g2 ? Gen2(x, y, scx, scy, tile, attr) : g1 ? Gen1(x, y, scx, scy, tile, attr) : false;
    }

    // Whether the map's answers are the 160 the game drew: its top-left part (a text box or a menu
    // covers the rest at times), against the background map.
    bool Check(int scx, int scy)
    {
        const uint8_t lcdc = R(0xFF40, -1);
        const uint16_t map = (lcdc & 0x08) ? 0x9C00 : 0x9800;
        if (g1)
            for (int ty = 0; ty < 18; ty++)
                for (int tx = 0; tx < 20; tx++)
                {
                    const uint16_t at = (uint16_t)(map + (((scy >> 3) + ty) & 31) * 32 + (((scx >> 3) + tx) & 31));
                    attrOf[R(at, 0)] = R(at, 1);
                }
        int same = 0, all = 0;
        for (int y = 4; y < 96; y += 16)
            for (int x = 4; x < 80; x += 16)
            {
                uint8_t t, a;
                if (!Map(x, y, scx, scy, t, a)) continue;
                const uint16_t at = (uint16_t)(map + (((scy + y) >> 3) & 31) * 32 + (((scx + x) >> 3) & 31));
                all++;
                if (R(at, 0) == t && (R(at, 1) & 0x0F) == (a & 0x0F)) same++;
            }
        return all >= 20 && same * 10 >= all * 9;
    }

    // 1: the map's tile; -1: not the map (a battle, a menu): nothing either side.
    int Tile(int x, int y, int scx, int scy, uint8_t& tile, uint8_t& attr)
    {
        if (!g2 && !g1) return 0;
        if (y == 0 && x < 0 && checkedFrame != (int)frame)
        {
            checkedFrame = (int)frame;
            active = Check(scx, scy);
            (active ? framesOn : framesOff)++;
        }
        if (!active) return -1;
        return Map(x, y, scx, scy, tile, attr) ? 1 : -1;
    }

    static int Callback(void* context, int x, int y, int scx, int scy, uint8_t* tile, uint8_t* attr)
    {
        return ((Layer*)context)->Tile(x, y, scx, scy, *tile, *attr);
    }

    // For the game whose cartridge has this SHA-1: true if it is one this knows.
    bool Attach(mCore* c, const std::string& sha1)
    {
        core = c;
        g2 = nullptr;
        g1 = nullptr;
        for (const Gen2Place& p : kGen2)
            if (sha1 == p.sha1) g2 = &p;
        for (const Gen1Place& p : kGen1)
            if (sha1 == p.sha1) g1 = &p;
        if ((!g2 && !g1) || !core || core->platform(core) != mPLATFORM_GB) return false;
        GBCoreSetWideTile(core, Callback, this);
        fprintf(stderr, "[gb wide] %s: the map either side from the game\n", g2 ? g2->name : g1->name);
        return true;
    }
    void Detach()
    {
        if (core && core->platform(core) == mPLATFORM_GB) GBCoreSetWideTile(core, nullptr, nullptr);
        g2 = nullptr;
        g1 = nullptr;
    }
};

}
