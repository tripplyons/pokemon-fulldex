// frontend/dpptwide.h -- Diamond's, Pearl's and Platinum's screens on a wide view, put together from the games' own pictures.
//
// The layouts pickSceneBw2 and gen4BattleInput (main.cpp) and the native games (scene_gen5.h, scene_gen4battle.h) use for
// these three games on views at least HgssWide::kMinWidth wide. Everything is ordinary pieces (merged.h's Element) of
// the two screens as they are now, so they follow the game's fades, its languages and its text frames. The three games
// place things alike and colour them differently: nothing here goes by a colour where a place or a layer tells it.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "hgsswide.h"
#include "merged.h"

namespace DpptWide
{
using HgssWide::Across;
using HgssWide::At;
using HgssWide::Px;
using HgssWide::ViewL;
using HgssWide::ViewR;

inline bool Wide(float viewWidth) { return viewWidth >= HgssWide::kMinWidth; }
// The layers a piece keeps, as Element::drop has it.
constexpr uint8_t Keep(int classes) { return (uint8_t)(0x7F & ~classes); }

// --- The battle's touch screen ---
// Its buttons are BG0, their words, icons and the game's cursor are sprites, and behind them are a Poke Ball on the
// place's colours (BG2) and, round some buttons, faint frames (BG1).
inline bool OnButton(const ScreenImage& t, int x, int y) { return LayerClass(t.flags[y * 256 + x]) == LAYER_BG0; }

// Which buttons are up and in their places, told by where BG0 is, whatever their colours (Diamond's are not Platinum's,
// and a press flashes them).
enum Panel { NONE = 0, COMMANDS = 1, FIGHT_ALONE = 2, MOVES = 3, TARGETS = 4, ANSWERS = 5 };
inline Panel PanelUp(const ScreenImage& t)
{
    if (!t.pixels || !t.flags) return NONE;
    auto on = [&](int x, int y) { return OnButton(t, x, y); };
    const bool bar = on(30, 186) && on(83, 186) && on(172, 186) && on(225, 186); // (CANCEL, across the foot)
    if (bar)
    {
        if (on(127, 60) || on(60, 83)) return NONE;
        if (on(60, 13) || on(190, 13)) return TARGETS; // (its upper buttons start at row 9, the moves' at 24)
        return on(60, 28) && on(190, 28) && on(60, 92) && on(190, 92) ? MOVES : NONE;
    }
    const bool fight = on(60, 50) && on(60, 100) && on(200, 50) && on(200, 100) && !on(10, 60) && !on(246, 60) && !on(60, 131);
    if (fight)
    {
        const bool bag = on(20, 183), run = on(105, 183), party = on(190, 183), gaps = !on(83, 186) && !on(171, 186);
        if (bag && run && party && gaps) return COMMANDS;
        return bag || run || party ? NONE : FIGHT_ALONE;
    }
    const bool two = on(40, 45) && on(210, 45) && on(40, 88) && on(210, 88) && !on(40, 100) && !on(210, 100) &&
                     on(40, 115) && on(210, 115) && on(40, 160) && on(210, 160) && !on(40, 175) && !on(210, 175);
    return two ? ANSWERS : NONE;
}

// A button of that screen: its box there, and how it is taken apart to be drawn at another size with its own outline,
// corners and shading as they are. Its sides (their columns skipX0 to skipX1 left out), its top and foot stay at the
// DS's size; between them one plain column and rows alike are repeated. `foot` 0: it runs off the screen's foot (RUN,
// CANCEL), so it is closed with its side's outline.
struct Button
{
    int x, y, w, h;
    int side, skipX0, skipX1, top, skipY0, skipY1, foot;
    int plain;        // a column with nothing on it, from x
    int wordY, wordH; // its words' rows, on the screen
    int layers = LAYER_BG0;
};
constexpr int kBtnRows = 19; // (rows from its top the game's cursor can reach, with its corners inside or outside)
inline bool Covered(const ScreenImage& t, int x0, int y0, int x1, int y1)
{
    for (int y = std::max(0, y0); y < std::min(192, y1); y++)
        for (int x = std::max(0, x0); x < std::min(256, x1); x++)
            if (LayerClass(t.flags[y * 256 + x]) == LAYER_OBJ) return true;
    return false;
}
// Whether the game's cursor is on the button: red sprites at its upper left corner. (Those over it are the foot of a cursor
// round the button over this one: FIGHT's reaches down to BAG.)
inline bool CursorOn(const ScreenImage& t, const Button& b)
{
    int red = 0;
    for (int y = b.y; y < b.y + kBtnRows; y++)
        for (int x = std::max(0, b.x - 5); x < b.x + kBtnRows; x++)
        {
            const uint32_t c = Px(t, x, y);
            red += LayerClass(t.flags[y * 256 + x]) == LAYER_OBJ && (c >> 16) > 200 && ((c >> 8) & 0xFF) < 40 && (c & 0xFF) < 40;
        }
    return red > 16;
}
inline void Plate(Scene& sc, const ScreenImage& t, const Button& b, float x, float y, float w, float h)
{
    const uint8_t drop = Keep(b.layers);
    auto add = [&](Element e) { e.drop = drop; e.crisp = true; sc.items.push_back(e); };
    struct Part { int at, n; float to; };
    // (Each part has a line more than its own, under the next one: at a size between whole pixels they do not quite meet.)
    Part cols[4], rows[3];
    int nc = 0, nr = 0;
    const int sideW = b.side - (b.skipX1 - b.skipX0), topH = b.top - (b.skipY1 - b.skipY0);
    if (b.skipX1 > b.skipX0)
    {
        cols[nc++] = { 0, b.skipX0, 0 };
        cols[nc++] = { b.skipX1, b.side - b.skipX1, (float)b.skipX0 };
        cols[nc++] = { b.w - b.side, b.side - b.skipX1, w - sideW };
        cols[nc++] = { b.w - b.skipX0, b.skipX0, w - b.skipX0 };
    }
    else
    {
        cols[nc++] = { 0, b.side, 0 };
        cols[nc++] = { b.w - b.side, b.side, w - b.side };
    }
    if (b.skipY1 > b.skipY0)
    {
        rows[nr++] = { 0, b.skipY0, 0 };
        rows[nr++] = { b.skipY1, b.top - b.skipY1, (float)b.skipY0 };
    }
    else if (b.skipX1 > b.skipX0) // (its outline's corners take columns the sides leave out: they are drawn whole)
    {
        rows[nr++] = { 0, 9, 0 };
        rows[nr++] = { 9, b.top - 9, 9 };
    }
    else rows[nr++] = { 0, b.top, 0 };
    const bool whole = b.skipX1 > b.skipX0;
    if (whole) cols[0].n++, cols[2].n++; // (under the next one, as the rows' lines are)
    const bool chosen = CursorOn(t, b);
    const int shut = 3; // (rows of outline that close one without a foot)
    const float footH = (float)(b.foot ? b.foot : shut), midH = h - topH - footH;
    auto mid = [&](int from, int most, int col, int n, float to, float wide) {
        for (float done = 0; done < midH - 0.01f; done += most)
        {
            const int rowsHere = std::min(most, (int)std::ceil(midH - done));
            Element e = At(Crop(1, b.x + col, b.y + from, n, rowsHere), x + to, y + topH + done);
            if (wide > 0) e.stretchX = wide / n;
            add(e);
        }
    };
    // The middle, then the sides over its ends.
    const int body = (b.foot ? b.h - b.foot : 192 - b.y) - b.top; // (rows alike, but for a card's darker foot)
    const float inner = w - 2 * sideW + 0.5f;
    for (int r = 0; r < nr; r++) add(Across(Crop(1, b.x + b.plain, b.y + rows[r].at, 1, rows[r].n + 1), x + sideW - 0.25f, y + rows[r].to, inner));
    {
        const int need = std::min(body, (int)std::ceil(midH));
        mid(b.top + body - need, need, b.plain, 1, sideW - 0.25f, inner);
    }
    const int clean = std::max(8, (b.foot ? b.h - 12 : 186 - b.y) - kBtnRows);
    for (int c = 0; c < nc; c++) mid(kBtnRows, clean, cols[c].at, cols[c].n, cols[c].to, 0);
    if (b.foot)
    {
        add(Across(Crop(1, b.x + b.plain, b.y + b.h - b.foot, 1, b.foot), x + sideW - 0.25f, y + h - footH, inner));
    }
    else
    {
        const uint32_t line = Px(t, b.x + 1, b.y + 30);
        auto fill = [&](float fx, float fy, float fw, float fh) {
            Element e = FillRect(fx, fy, 1000, std::max(1, (int)std::lround(1000 * fh / fw)), line);
            e.scale = fw / 1000;
            sc.items.push_back(e);
        };
        fill(x + 1, y + h - 3, w - 2, 2.25f);
        fill(x + 3, y + h - 1, w - 6, 1);
    }
    // The corners. One under the game's cursor (a sprite, so the button is not in the picture there) is put together
    // from its side and its top or foot instead.
    for (int right : { 0, 1 })
        for (int low : { 0, 1 })
        {
            if (low && !b.foot) continue;
            const int bx = right ? b.x + b.w - kBtnRows : b.x, by = low ? b.y + b.h - kBtnRows : b.y;
            const bool under = chosen && Covered(t, bx, by, bx + kBtnRows, by + kBtnRows);
            const float cx = right ? x + w - sideW : x;
            if (under)
            {
                const int in = 3, tall = low ? b.foot : topH;
                for (int c = right ? nc / 2 : 0; c < (right ? nc : nc / 2); c++)
                    if (tall > in) add(At(Crop(1, b.x + cols[c].at, b.y + kBtnRows, cols[c].n, tall - in), x + cols[c].to, low ? y + h - footH : y + in));
                const float ex = right ? cx - 0.25f : cx + in;
                if (low) add(Across(Crop(1, b.x + b.plain, b.y + b.h - b.foot, 1, b.foot), ex, y + h - footH, sideW - in + 0.25f));
                else for (int r = 0; r < nr; r++) add(Across(Crop(1, b.x + b.plain, b.y + rows[r].at, 1, rows[r].n), ex, y + rows[r].to, sideW - in + 0.25f));
                continue;
            }
            if (whole)
            {
                const int from = b.x + (right ? b.w - sideW : 0), at = low ? b.y + b.h - b.foot : b.y;
                add(At(Crop(1, from, at, sideW, low ? b.foot : rows[0].n), cx, low ? y + h - footH : y));
                if (low) continue;
            }
            for (int c = right ? nc / 2 : 0; c < (right ? nc : nc / 2); c++)
            {
                if (whole)
                {
                    add(At(Crop(1, b.x + cols[c].at, b.y + rows[1].at, cols[c].n, rows[1].n), x + cols[c].to, y + rows[1].to));
                    continue;
                }
                if (low) add(At(Crop(1, b.x + cols[c].at, b.y + b.h - b.foot, cols[c].n, b.foot), x + cols[c].to, y + h - footH));
                else for (int r = 0; r < nr; r++) add(At(Crop(1, b.x + cols[c].at, b.y + rows[r].at, cols[c].n, rows[r].n), x + cols[c].to, y + rows[r].to));
            }
        }
}
// A press anywhere on a button drawn at (x, y) is a press on the game's.
inline void Touch(Scene& sc, const Button& b, float x, float y, float w, float h)
{
    const int sx = b.x + 4, sy = b.y + 4, sw = b.w - 8, sh = std::min(191, b.y + b.h) - sy - 2;
    Element e = At(Crop(1, sx, sy, sw, sh), x, y, h / sh);
    e.stretchX = w / (sw * e.scale);
    e.alpha = 0;
    sc.items.push_back(e);
}
// The columns of x0..x1 with a sprite on them in rows y0..y1.
inline bool Sprites(const ScreenImage& t, int x0, int x1, int y0, int y1, int& a, int& z)
{
    a = x1;
    z = x0;
    for (int y = std::max(0, y0); y < std::min(192, y1); y++)
        for (int x = x0; x < x1; x++)
            if (LayerClass(t.flags[y * 256 + x]) == LAYER_OBJ) { a = std::min(a, x); z = std::max(z, x + 1); }
    return z > a;
}
// A button's words (sprites, taken without the button under them) at the DS's size with their own middle at (cx, cy),
// drawn narrower only where they do not fit in `room`.
inline void Words(Scene& sc, const ScreenImage& t, int x0, int x1, int y0, int h, float mid, float cx, float cy, float room, float scale = 1)
{
    int a, z;
    if (!Sprites(t, x0, x1, y0, y0 + h, a, z)) return;
    const float w = (z - a) * scale;
    float left = cx + (a - mid) * scale, wide = w;
    if (w > room) { left = cx - room / 2; wide = room; }
    else left = std::clamp(left, cx - room / 2, cx + room / 2 - w);
    Element e = Across(Crop(1, a, y0, z - a, h), left, cy - h * scale / 2, wide, scale);
    e.crisp = scale == 1;
    e.drop = Keep(LAYER_OBJ);
    sc.items.push_back(e);
}
// The game's cursor, red corners with a white line inside them, round a button at its own size.
inline void Cursor(Scene& sc, float x, float y, float w, float h, float out = 1.5f, float arm = 8, float thick = 3)
{
    auto fill = [&](float rx, float ry, float rw, float rh, uint32_t colour) {
        Element e = FillRect(rx, ry, 1000, std::max(1, (int)std::lround(1000 * rh / rw)), colour);
        e.scale = rw / 1000;
        sc.items.push_back(e);
    };
    for (const uint32_t colour : { 0xFBFBFBu, 0xFB0000u })
        for (int right : { 0, 1 })
            for (int foot : { 0, 1 })
            {
                const float more = colour == 0xFB0000 ? 0 : 0.9f, a = arm + more, k = thick + more;
                const float cx = right ? x + w + out : x - out, cy = foot ? y + h + out : y - out;
                fill(right ? cx - a : cx, foot ? cy - k : cy, a, k, colour);
                fill(right ? cx - k : cx, foot ? cy - a : cy, k, a, colour);
            }
}
// FIGHT, BAG, POKeMON, RUN in the order of battleSel.
constexpr Button kCommands[4] = {
    { 20, 34, 216, 93, 20, 0, 0, 13, 0, 0, 6, 40, 66, 34 },
    { 1, 144, 78, 47, 13, 0, 0, 13, 0, 0, 6, 17, 161, 18 },
    { 177, 144, 78, 47, 13, 0, 0, 13, 0, 0, 6, 14, 161, 18 },
    { 89, 152, 78, 40, 13, 0, 0, 13, 0, 0, 0, 17, 169, 18 } };
// (FIGHT's icon and its word together, the icon at its widest, 32 columns from 80: the word alone is in the middle there. They
// have the button's whole width, so that the word does not move with the icon.)
constexpr float kFightMid = 116;
constexpr int kMoveX[4] = { 2, 130, 2, 130 }, kMoveY[4] = { 24, 24, 88, 88 };

// The band under the battle, and where its buttons go in it.
constexpr float kPad = 3, kGap = 3, kBtnY = HgssWide::kBoxTop + 3, kBtnH = 43;
// Whether a scene has the battle's buttons in one row (the d-pad then follows the row: Move).
inline bool RowShown(const Scene& sc)
{
    return (!strcmp(sc.name, "battle-cmd") || !strcmp(sc.name, "battle-moves")) && sc.edgeFillFoot == HgssWide::kBoxTop;
}

// Whether one layout takes over from another in the very frame it is picked in, with no few frames' wait: those cut from
// the buttons and pages that were up, which would cut pieces out of the ones that are up now.
inline bool AtOnce(const char* shown, const char* picked)
{
    auto panel = [](const char* n) {
        for (const char* p : { "battle", "battle-cmd", "battle-moves", "battle-strip", "battle-targets", "battle-yesno" })
            if (!strcmp(n, p)) return true;
        return false;
    };
    return (panel(shown) && panel(picked)) || (!strncmp(shown, "pokedex", 7) && !strncmp(picked, "pokedex", 7));
}

// The band under the battle (rows 144-191 of the view), the same wherever the battle is, white as Diamond's and Pearl's own
// touch screen is in a field, and its edge on the battle's side (rows 143-145) as each game's own HP gauges have it: their
// outline, over their shading, over their pale line. On near-black Platinum's buttons lost their dark outlines. `white` is
// a pixel that is white (0xFBFBFB) in the button's picture whatever its colours, so that the band fades as the touch
// screen does.
struct BandColours { uint32_t face, edge[3]; };
constexpr BandColours kDiamondBand = { 0xFBFBFB, { 0x383838, 0xA2AA92, 0xCBD3C3 } };
constexpr BandColours kPlatinumBand = { 0xFBFBFB, { 0x283028, 0x697159, 0xAAAA92 } };
inline void Backing(Scene& sc, float viewWidth, const BandColours& band, uint32_t white = 0xFBFBFB)
{
    auto across = [&](float y, float tall, int rows, uint32_t c) {
        uint32_t out = 0;
        for (int sh : { 16, 8, 0 }) out |= std::min(0xFFu, ((c >> sh) & 0xFF) * ((white >> sh) & 0xFF) / 0xFB) << sh;
        Element e = FillRect(ViewL(viewWidth), y, (int)std::ceil((viewWidth + 1) / tall), rows, out);
        e.scale = tall;
        sc.items.push_back(e);
    };
    constexpr float top = HgssWide::kBoxTop;
    sc.edgeFillFoot = HgssWide::kBoxTop;
    across(top, 1, 48, band.face);
    across(top - 1, 1, 1, band.edge[0]);
    across(top, 1, 1, band.edge[1]);
    across(top + 1, 0.75f, 1, band.edge[2]);
}

// The party's balls (sprites 19 pixels apart from column 3, rows 4-22) three over three at their own size. Those of the
// Pokemon whose turn it is rock: each is taken with the two empty rows over it and the one under it (below that is the
// game's cursor round FIGHT), and cut from the next where there is least of either of the two.
inline void Balls(Scene& sc, const ScreenImage& t, float x, float y, float w, float h)
{
    const int bw = 19, bh = 19, top = 4, more = 2, under = 1;
    const float gap = 3, k = std::min({ 1.0f, w / (3 * bw), h / (2 * bh + gap) });
    const float apart = std::clamp((w - 3 * bw * k) / 2, 0.0f, 2.0f); // (their outlines touch on the DS's own row)
    const float px = x + (w - 3 * bw * k) / 2 - apart, py = y + (h - (2 * bh + gap) * k) / 2;
    auto between = [&](int i) {
        const int mid = 22 + bw * i;
        if (i < 0) return 0;
        if (i > 4) return mid + 3;
        int best = mid, least = 99;
        for (int d : { 0, 1, -1, 2, -2, 3, -3, 4, -4, 5, -5 })
        {
            int n = 0;
            for (int cy = top - more; cy < top + bh + under; cy++) n += LayerClass(t.flags[cy * 256 + mid + d]) == LAYER_OBJ;
            if (n < least) { least = n; best = mid + d; }
        }
        return best;
    };
    for (int i = 0; i < 6; i++)
    {
        const int a = between(i - 1), z = between(i);
        // (Diamond's and Pearl's empty place is a plain white disc, seen there against a grey strip: that grey here.)
        const int mx = 12 + bw * i;
        if (LayerClass(t.flags[14 * 256 + mx]) == LAYER_OBJ && Px(t, mx, 7) == Px(t, mx, 14) && Px(t, mx, 14) == Px(t, mx, 20))
        {
            const uint32_t c = Px(t, mx, 14);
            Element disc = FillRect(px + (i % 3) * apart + ((i % 3) * bw + 3) * k, py + ((i / 3) * (bh + gap) + 3) * k, 130, 130, (c >> 2 & 0x3F3F3F) * 3 + (c >> 4 & 0x0F0F0F));
            disc.scale = k / 10;
            disc.borderRadius = 6.5f * k;
            sc.items.push_back(disc);
            continue;
        }
        Element e = At(Crop(1, a, top - more, z - a, bh + more + under), px + (i % 3) * apart + ((i % 3) * bw + a - 3 - bw * i) * k, py + ((i / 3) * (bh + gap) - more) * k, k);
        e.drop = Keep(LAYER_OBJ);
        e.crisp = k == 1;
        sc.items.push_back(e);
    }
}

// The other trainer's party: six small balls at the top right of the touch screen (12 pixels apart, columns 180-252, rows
// 3-15; none in a wild battle), at their own size with the HP boxes they belong to: over the first box where there is room,
// else (two of them) beside it, over the heads of the Pokemon. On the DS each stands on a shadow a pixel larger all round,
// lavender in Diamond and Pearl and grey in Platinum, which is all there is of an empty place (a smaller spot in Platinum):
// here the same shadow is a see-through dark, as the battle is behind it. A ball is as the game has it, grey for a Pokemon
// that has fainted.
constexpr uint32_t kFoeShade = 0x303030;
constexpr uint8_t kFoeShadeAlpha = 90;
inline bool FoeShadow(int x, int y) // (all six, column 0 the touch screen's 180, row 0 its 3)
{
    static const int8_t half[13] = { 1, 3, 4, 5, 5, 6, 6, 6, 5, 5, 4, 3, 1 };
    if (x < 0 || x > 72 || y < 0 || y > 12) return false;
    const int d = x % 12; // (from the middle of the last place, 6 on: neighbours share a column)
    return std::abs(d - 6) <= half[y] || (d == 0 && half[y] == 6);
}
inline void FoeBalls(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    const ScreenImage& t = screens[1];
    constexpr int x0 = 180, y0 = 3, w = 73, h = 13;
    int a, z;
    for (int i = 0; i < 6; i++)
        if (!Sprites(t, 184 + 12 * i, 188 + 12 * i, 7, 11, a, z)) return;
    float x = ViewL(viewWidth) + 4;
    if (Sprites(screens[0], 0, 140, 3, 17, a, z) && z - a > 20) x = ViewL(viewWidth) + z + 4;
    Element balls = At(Crop(1, x0, y0, w, h), x, 5);
    balls.drop = Keep(LAYER_OBJ);
    balls.crisp = true;
    // The shadow's colour is over the top of a ball; Platinum's spot does not reach there, and has a lighter middle.
    for (int i = 0; i < 6; i++)
    {
        const int cx = 186 + 12 * i;
        const bool spot = LayerClass(t.flags[y0 * 256 + cx]) != LAYER_OBJ;
        balls.keys[spot ? 1 : 0] = spot ? Px(t, cx, 9) : Px(t, cx, y0);
        if (spot && balls.keys[0] == 0xFFFFFFFF) balls.keys[2] = Px(t, cx, 6);
    }
    Element shade = FillRect(x, 5, w, h, kFoeShade);
    shade.alpha = kFoeShadeAlpha;
    shade.shape = FoeShadow;
    sc.items.push_back(shade);
    sc.items.push_back(balls);
}

// FIGHT, BAG, RUN and POKeMON in one row under the battle, each the game's own button at its own height, and the party.
inline void Commands(Scene& sc, const ScreenImage* screens, float viewWidth, const BandColours& band, int sel, bool fightOnly)
{
    const ScreenImage& t = screens[1];
    Backing(sc, viewWidth, band, fightOnly ? Px(t, 60, 37) : Px(t, 18, 147));
    const float L = ViewL(viewWidth) + kPad, balls = 61;
    // (POKeMON, the longest word, has the widest of the three smaller ones.)
    const float room = viewWidth - 2 * kPad - balls - 4 * kGap, other = std::min(room * 0.195f, 84.0f), party = std::min(room * 0.285f, 100.0f);
    const float fight = room - 2 * other - party;
    auto button = [&](int i, float x, float w) {
        const Button& b = kCommands[i];
        Plate(sc, t, b, x, kBtnY, w, kBtnH);
        const float mid = i ? b.x + b.w / 2.0f : kFightMid;
        Words(sc, t, b.x + 14, b.x + b.w - 14 + (i ? 4 : 0), b.wordY, b.wordH, mid, x + w / 2, kBtnY + kBtnH / 2 + 3, i ? w - 8 : w);
        Touch(sc, b, x, kBtnY, w, kBtnH);
        if (i == sel) Cursor(sc, x, kBtnY, w, kBtnH);
    };
    if (fightOnly) button(0, L, room + 3 * kGap);
    else
    {
        button(0, L, fight);
        button(1, L + fight + kGap, other);
        button(3, L + fight + other + 2 * kGap, other);
        button(2, L + fight + 2 * other + 3 * kGap, party);
    }
    Balls(sc, t, ViewR(viewWidth) - kPad - balls, kBtnY, balls, kBtnH);
    FoeBalls(sc, screens, viewWidth);
}

// The four moves in one row: each its own card, the name at the DS's size, and its type and PP under it, made smaller
// where they do not fit side by side. (B is CANCEL.)
inline void Moves(Scene& sc, const ScreenImage* screens, float viewWidth, const BandColours& band, int sel)
{
    const ScreenImage& t = screens[1];
    Backing(sc, viewWidth, band, Px(t, 40, 155));
    const float L = ViewL(viewWidth) + kPad, w = (viewWidth - 2 * kPad - 3 * kGap) / 4;
    for (int i = 0; i < 4; i++)
    {
        // (The sides are cut to their outline and the colour of the move's type: its name needs the room.)
        // (Diamond has that colour next to the outline, with another round the card inside it; Platinum has it round the card.)
        const bool roomy = w > 104, ringed = Px(t, kMoveX[i] + 7, kMoveY[i] + 20) == Px(t, kMoveX[i] + 1, kMoveY[i] + 20);
        Button b = { kMoveX[i], kMoveY[i], 124, 55, 14, roomy ? 0 : ringed ? 6 : 3, roomy ? 0 : ringed ? 13 : 11, 14, 0, 0, 5, 109, 0, 0 };
        int a, z;
        for (int c : { 109, 14, 20, 104, 60 })
        {
            b.plain = c;
            if (!Sprites(t, b.x + c, b.x + c + 1, b.y, b.y + b.h, a, z)) break;
        }
        const float x = L + i * (w + kGap), y = kBtnY, inner = w - 2 * (b.side - (b.skipX1 - b.skipX0));
        Plate(sc, t, b, x, y, w, kBtnH);
        const int x0 = b.x + 13, x1 = b.x + 112;
        Words(sc, t, x0, x1, b.y + 14, 17, b.x + 61.5f, x + w / 2, y + 19.5f, inner - 4);
        // Its type (a sprite 32 wide) and, after a gap, its PP.
        int p, q;
        if (Sprites(t, x0, x0 + 34, b.y + 32, b.y + 46, a, z) && Sprites(t, x0 + 36, x1, b.y + 32, b.y + 46, p, q))
        {
            const float k = std::min(1.0f, (inner - 5) / (z - a + q - p)), cy = y + 33.5f;
            auto part = [&](int l, int r, float px) {
                Element e = At(Crop(1, l, b.y + 32, r - l, 14), px, cy - 7 * k, k);
                e.drop = Keep(LAYER_OBJ);
                e.crisp = k == 1;
                sc.items.push_back(e);
            };
            const float spare = std::max(0.0f, inner - 2 - (z - a + q - p) * k), in = std::min(spare / 3, 6.0f);
            part(a, z, x + (w - inner) / 2 + 1 + in);
            part(p, q, x + (w + inner) / 2 - 1 - in - (q - p) * k);
        }
        Touch(sc, b, x, y, w, kBtnH);
        if (i == sel) Cursor(sc, x, y, w, kBtnH);
    }
}

// The targets of a move in a double battle, two over two as they stand on the touch screen, and CANCEL beside them.
inline void Targets(Scene& sc, const ScreenImage* screens, float viewWidth, const BandColours& band)
{
    const ScreenImage& t = screens[1];
    Backing(sc, viewWidth, band, Px(t, 40, 155));
    const float cancel = 62, h = 21, w = (viewWidth - 2 * kPad - 2 * kGap - cancel) / 2, L = ViewL(viewWidth) + kPad;
    for (int i = 0; i < 4; i++)
    {
        const bool low = i > 1;
        const Button b = { i & 1 ? 137 : 1, low ? 87 : 8, 118, low ? 55 : 71, 14, 0, 0, 13, 6, 9, 5, 24, 0, 0, LAYER_BG0 | LAYER_BG1 };
        const float x = L + (i & 1) * (w + kGap), y = kBtnY + 0.25f + (low ? h + 1.5f : 0);
        if (!OnButton(t, b.x + 20, b.y + 20)) continue; // (nobody there)
        Plate(sc, t, b, x, y, w, h);
        const int wy = low ? 107 : 23;
        int a, z;
        float left = x + 6;
        if (!low && Sprites(t, b.x + 16, b.x + 104, 46, 72, a, z))
        {
            // (Inside the button's face, rows 6-17 of its 21: all as much smaller as one 20 high needs, a taller one more.)
            int up = 72, down = 46;
            for (int r = 46; r < 72; r++)
                for (int c = a; c < z; c++)
                    if (LayerClass(t.flags[r * 256 + c]) == LAYER_OBJ) { up = std::min(up, r); down = std::max(down, r + 1); break; }
            const float k = 11.5f / std::max(20, down - up);
            Element icon = At(Crop(1, a, up, z - a, down - up), left, y + 11.75f - (down - up) * k / 2, k);
            icon.drop = Keep(LAYER_OBJ);
            sc.items.push_back(icon);
            left += (z - a) * k + 2;
        }
        Words(sc, t, b.x + 6, b.x + 112, wy, 18, b.x + 59, (left + x + w - 6) / 2, y + h / 2 + 1.5f, x + w - 6 - left);
        Touch(sc, b, x, y, w, h);
        if (CursorOn(t, b)) Cursor(sc, x, y, w, h, 0.5f, 6, 2);
    }
    const Button c = { 9, 152, 238, 40, 13, 0, 0, 13, 0, 0, 0, 24, 170, 18 };
    const float x = L + 2 * (w + kGap);
    Plate(sc, t, c, x, kBtnY, cancel, kBtnH);
    Words(sc, t, c.x + 20, c.x + c.w - 20, c.wordY, c.wordH, 128, x + cancel / 2, kBtnY + kBtnH / 2 + 3, cancel - 8);
    Touch(sc, c, x, kBtnY, cancel, kBtnH);
    if (CursorOn(t, c)) Cursor(sc, x, kBtnY, cancel, kBtnH);
}

// A question's two answers, one above the other at the right of the message box, which reaches them.
inline void Answers(Scene& sc, const ScreenImage* screens, float viewWidth, const BandColours& band)
{
    const ScreenImage &t = screens[1], &s = screens[0];
    Backing(sc, viewWidth, band, Px(t, 44, 37));
    const Button at[2] = { { 4, 34, 248, 61, 14, 0, 0, 13, 5, 9, 6, 40, 59, 20 }, { 4, 106, 248, 61, 14, 0, 0, 13, 5, 9, 6, 40, 131, 20 } };
    float word = 52;
    for (const Button& b : at)
    {
        int a, z;
        if (Sprites(t, 24, 232, b.wordY, b.wordY + b.wordH, a, z)) word = std::max(word, (float)(z - a));
    }
    const float w = std::min(word + 20, viewWidth * 0.4f), h = 21.5f, x = ViewR(viewWidth) - 2 - w, top = kBtnY;
    // The message box: as far as its text goes, its plain face, and its right end. (The two small signs of the buttons to
    // press, columns 208-228, are left out: the buttons are beside it.)
    int text = 0;
    for (int y = 152; y < 184; y++)
        for (int px = 206; px > text; px--)
            if (Px(s, px, y) != Px(s, 207, y)) { text = px; break; }
    const float L = ViewL(viewWidth), room = x - 1 - L;
    const int end = text + 6 + 24 > room ? 12 : 24, need = std::max(text + 6, 120) + end;
    const float k = std::min(1.0f, room / need), y = HgssWide::kBoxTop + 24 - 24 * k;
    const int cut = (int)std::min((float)207, room / k - end);
    auto box = [&](Element e) { sc.items.push_back(e); };
    const float gap = room - (cut + end) * k;
    if (gap > 0) box(Across(Crop(0, 200, 144, 1, 48), L + cut * k - 0.25f, y, gap + 0.5f, k));
    box(At(Crop(0, 0, 144, cut, 48), L, y, k));
    box(At(Crop(0, 256 - end, 144, end, 48), L + room - end * k, y, k));
    for (int i = 0; i < 2; i++)
    {
        const Button& b = at[i];
        const float by = top + i * (h + 1);
        Plate(sc, t, b, x, by, w, h);
        Words(sc, t, 24, 232, b.wordY, b.wordH, 128, x + w / 2, by + h / 2 + 1, w - 8);
        Touch(sc, b, x, by, w, h);
        if (CursorOn(t, b)) Cursor(sc, x, by, w, h, 0, 6, 2);
    }
}

// The battle with whatever buttons its touch screen has up. False where that is not something these layouts know (the
// touch screen is then shown as a card, as on a narrow view).
inline bool Battle(Scene& sc, const ScreenImage* screens, float viewWidth, bool diamond, Panel panel, bool commands, int sel, bool fightOnly,
                   uint32_t frame, uint32_t& stripUntil, int& unknown)
{
    const BandColours& band = diamond ? kDiamondBand : kPlatinumBand;
    if (commands || panel == MOVES || panel == TARGETS || panel == ANSWERS)
    {
        // (Held for a moment while the next buttons slide in. Not after an answer, whose words go on at once.)
        stripUntil = panel == ANSWERS ? 0 : frame + 20;
        unknown = 0;
        if (commands) Commands(sc, screens, viewWidth, band, sel, fightOnly);
        else if (panel == MOVES) Moves(sc, screens, viewWidth, band, sel);
        else if (panel == TARGETS) Targets(sc, screens, viewWidth, band);
        else Answers(sc, screens, viewWidth, band);
        sc.name = commands ? "battle-cmd" : panel == MOVES ? "battle-moves" : panel == TARGETS ? "battle-targets" : "battle-yesno";
        return true;
    }
    int buttons = 0;
    for (int y = 4; y < 192; y += 8)
        for (int x = 4; x < 256; x += 8) buttons += OnButton(screens[1], x, y);
    if (!buttons)
    {
        stripUntil = 0;
        unknown = 0;
    }
    else if (frame < stripUntil)
    {
        sc.name = "battle-strip";
        Backing(sc, viewWidth, band);
        return true;
    }
    else if (++unknown >= 20) return false;
    HgssWide::WidenBox(sc, screens, 0, viewWidth);
    return true;
}

// --- Pages drawn wider ---
// Most of these games' pages have a place where every row is one colour for a few columns: between a list's names and its
// numbers, a label and its value, two cards. There the page is opened and those columns go on, so that it reaches both of
// the view's edges with every word, icon and frame at the DS's own size.
struct Cut { int at, lo, hi; float share; }; // (the column best opened, the first and last that may be, its share of the room)
struct Band { int y0, y1, n; Cut cuts[2]; };
inline bool Even(const ScreenImage& s, int x, int y, int reach = 2)
{
    const uint32_t c = Px(s, x, y);
    for (int d = -reach; d <= reach; d++)
        if (x + d >= 0 && x + d < 256 && Px(s, x + d, y) != c) return false;
    return true;
}
// For each row the column to open: the one above's as long as the row is even there, or the best near `at`: one that stays
// even for more rows is worth going further for.
inline void Openings(const ScreenImage& s, const Band& b, const Cut& cut, int* at)
{
    int now = -1;
    for (int y = b.y0; y < b.y1; y++)
    {
        if (now < 0 || !Even(s, now, y))
        {
            int best = -1, worst = 1 << 20;
            // (All of the row plain between the last column and the next, so that nothing is seen to move: else a letter's
            // foot would be left of the opening and its top right of it.)
            auto joined = [&](int c) {
                for (int x = std::min(c, now); x <= std::max(c, now); x++) if (Px(s, x, y) != Px(s, c, y)) return false;
                return true;
            };
            // (Two columns alike on each side, or at least one: a thin gap between two frames.)
            for (int round = now < 0 ? 2 : 0; round < 4 && best < 0; round++)
                for (int c = cut.lo; c <= cut.hi; c++)
                {
                    const int reach = round & 1 ? 1 : 2;
                    if (!Even(s, c, y, reach) || (round < 2 && !joined(c))) continue;
                    int rows = 1;
                    while (rows < 24 && y + rows < b.y1 && Even(s, c, y + rows, reach)) rows++;
                    const int cost = std::abs(c - cut.at) + (24 - rows) * 3;
                    if (cost < worst) { worst = cost; best = c; }
                }
            now = best;
        }
        at[y] = now;
    }
    // (A row with no such column: as its neighbour.)
    for (int y = b.y0 + 1; y < b.y1; y++) if (at[y] < 0) at[y] = at[y - 1];
    for (int y = b.y1 - 2; y >= b.y0; y--) if (at[y] < 0) at[y] = at[y + 1];
    for (int y = b.y0; y < b.y1; y++) if (at[y] < 0) at[y] = cut.hi;
}
// The page `screen` across the view, opened in these bands of rows. Where the columns of row y are now: `where`.
inline void Open(Scene& sc, const ScreenImage* screens, int screen, float viewWidth, const Band* bands, int n)
{
    const ScreenImage& s = screens[screen];
    const float L = ViewL(viewWidth), more = viewWidth - 256;
    for (int k = 0; k < n; k++)
    {
        const Band& b = bands[k];
        int at[2][192];
        for (int c = 0; c < b.n; c++) Openings(s, b, b.cuts[c], at[c]);
        for (int y = b.y0, end; y < b.y1; y = end)
        {
            auto same = [&](int r) { for (int c = 0; c < b.n; c++) if (at[c][r] != at[c][y]) return false; return true; };
            for (end = y + 1; end < b.y1 && same(end);) end++;
            // (A row more than its own, under the next ones: at a size between whole pixels they do not quite meet.)
            const int h = std::min(192, end + 1) - y;
            float x = L;
            int from = 0;
            auto put = [&](int to) {
                Element e = At(Crop(screen, from, y, to - from, h), x, y);
                e.crisp = true;
                sc.items.push_back(e);
                x += to - from;
                from = to;
            };
            for (int c = 0; c < b.n; c++)
            {
                const float wide = more * b.cuts[c].share;
                const int col = at[c][y];
                sc.items.push_back(Across(Crop(screen, col, y, 1, h), x + (col - from) - 0.5f, y, wide + 1));
                if (col > from) put(col);
                x += wide;
            }
            put(256);
        }
    }
}
// The last piece again, not drawn: a touch at (x, y), w by h, is one on this part of the touch screen.
inline void TouchOn(Scene& sc, int sx, int sy, int sw, int sh, float x, float y, float w, float h)
{
    Element e = At(Crop(1, sx, sy, sw, sh), x, y, h / sh);
    e.stretchX = w / (sw * e.scale);
    e.alpha = 0;
    sc.items.push_back(e);
}
// The page with its rows, all plain at both sides, going on to the view's edges.
inline void ToEdges(Scene& sc, const char* name, int screen, float viewWidth)
{
    sc.name = name;
    sc.items = { FullScreen(screen) };
    HgssWide::CaseToEdges(sc, viewWidth);
}

// The first column of a window (BG0, over a page) that reaches the page's right side in row y, 256 for none.
inline int WindowAt(const ScreenImage& s, int y)
{
    if (!s.flags) return 256;
    int x = 244;
    if (LayerClass(s.flags[y * 256 + x]) != LAYER_BG0) return 256;
    while (x > 0 && LayerClass(s.flags[y * 256 + x - 1]) == LAYER_BG0) x--;
    return x;
}

// The party: both columns of cards wider, the message under them and CANCEL (or what to do with a Pokemon) at the right.
inline Scene Party(const ScreenImage* screens, float viewWidth)
{
    Scene sc;
    sc.name = "party";
    // (With a window at the right the room is on both sides of it, else all of it is the message's.)
    const bool popup = WindowAt(screens[0], 140) < 256;
    int top = 156; // (the window's first row: from there it is opened within, clear of its frame's round corners)
    while (popup && top > 1 && WindowAt(screens[0], top - 1) < 256) top--;
    const Cut middle = { 122, 119, 126, 0.5f }, side = { 250, 246, 253, 0.5f }, within = { 244, 239, 247, 0.5f };
    // (The last card's place ends at row 151, the message starts at 162.)
    const Band bands[3] = { { 0, top, 2, { middle, side } }, { 156, 192, popup ? 2 : 1, { { 108, 98, 126, popup ? 0.5f : 1 }, within } }, { top, 156, 2, { middle, within } } };
    Open(sc, screens, 0, viewWidth, bands, top < 156 ? 3 : 2);
    return sc;
}

// The Bag: the list wider, between an item's name and how many there are; a window over it (what to do with an item) at
// the right. The pockets' pictures are pressed on the touch screen's.
inline Scene Bag(const ScreenImage* screens, float viewWidth)
{
    Scene sc;
    sc.name = "bag";
    const ScreenImage& s = screens[0];
    std::vector<Band> bands;
    for (int y = 0; y < 192; y++)
    {
        const int w = WindowAt(s, y), foot = y >= 144;
        // (A window as wide as the page is a message: opened within.)
        const Cut cut = w > 60 && w < 256 ? Cut{ w - 4, w - 5, w - 3, 1 } : foot ? Cut{ 251, 120, 253, 1 } : Cut{ 216, 200, 222, 1 };
        if (!bands.empty() && bands.back().cuts[0].at == cut.at && y != 144) bands.back().y1 = y + 1;
        else bands.push_back({ y, y + 1, 1, { cut, {} } });
    }
    Open(sc, screens, 0, viewWidth, bands.data(), (int)bands.size());
    static const int at[8][2] = { { 28, 52 }, { 36, 101 }, { 60, 140 }, { 100, 163 }, { 156, 163 }, { 196, 141 }, { 220, 101 }, { 228, 53 } };
    for (int i = 0; i < 8; i++) TouchOn(sc, at[i][0] - 8, at[i][1] - 8, 16, 16, ViewL(viewWidth) + 6 + 11 * i, 88, 11, 14);
    return sc;
}

// A Pokemon's summary: each value away from its label, a page of text or moves with its room at the right. The pages'
// tabs are pressed on the touch screen's buttons.
inline Scene Summary(const ScreenImage* screens, float viewWidth)
{
    Scene sc;
    sc.name = "summary";
    const ScreenImage& s = screens[0];
    int at = 246;
    for (int c = 176; c > 170; c--)
    {
        bool all = true;
        for (int y = 44; y < 150 && all; y++) all = Even(s, c, y, 1);
        if (all) { at = c; break; }
    }
    const bool values = at != 246;
    const Band bands[2] = { { 0, 32, 1, { { 118, 104, 126, 1 }, {} } }, { 32, 192, 1, { { at, 104, 253, 1 }, {} } } };
    Open(sc, screens, 0, viewWidth, bands, 2);
    (void)values;
    static const int page[5][2] = { { 31, 92 }, { 64, 140 }, { 128, 164 }, { 192, 140 }, { 224, 92 } };
    for (int i = 0; i < 5; i++) TouchOn(sc, page[i][0] - 8, page[i][1] - 8, 16, 16, ViewR(viewWidth) - 256 + 139 + 17 * i, 16, 17, 16);
    return sc;
}

// OPTIONS: the choices away from what they are of, and the box under them from edge to edge.
inline Scene Options(const ScreenImage* screens, float viewWidth)
{
    Scene sc;
    sc.name = "options";
    // (The heading, which a hack may have made longer, right of its words.)
    const Band bands[2] = { { 0, 16, 1, { { 246, 160, 252, 1 }, {} } }, { 16, 192, 1, { { 98, 90, 102, 1 }, {} } } };
    Open(sc, screens, 0, viewWidth, bands, 2);
    HgssWide::WidenBox(sc, screens, 0, viewWidth);
    return sc;
}

// The moves a Pokemon can remember (or be taught): the list's rows wider, the question from edge to edge.
inline Scene Reminder(const ScreenImage* screens, float viewWidth)
{
    Scene sc;
    sc.name = "move-reminder";
    const Band all = { 0, 192, 1, { { 236, 136, 253, 1 }, {} } };
    Open(sc, screens, 0, viewWidth, &all, 1);
    HgssWide::WidenBox(sc, screens, 0, viewWidth);
    return sc;
}

// The PC's boxes: the top screen has it all (the touch screen a Poke Ball): the Pokemon's card at the left edge, and room
// on both sides of the box.
inline Scene Box(const ScreenImage* screens, float viewWidth)
{
    Scene sc;
    sc.name = "pc-box";
    const Band all = { 0, 192, 2, { { 89, 87, 112, 0.5f }, { 254, 252, 254, 0.5f } } };
    Open(sc, screens, 0, viewWidth, &all, 1);
    HgssWide::WidenBox(sc, screens, 0, viewWidth);
    return sc;
}

// The Trainer Card and its badges side by side, smaller than the view is high: the case's own pale colour behind both and
// beside them, instead of the grey of the table round its corners.
inline void Card(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    if (sc.items.size() != 2 || sc.items[0].sw != 256 || sc.items[1].sw != 256) return;
    const uint32_t table = Px(screens[0], 0, 0), pale = Px(screens[0], 1, 190);
    for (Element& e : sc.items)
    {
        if (Px(screens[e.screen], 0, 0) != table) continue;
        e.keys[0] = table;
        e.keyRing = 8;
    }
    sc.items.insert(sc.items.begin(), FillRect(ViewL(viewWidth) - 1, -1, (int)std::ceil(viewWidth) + 2, 194, pale));
}

// The Pokedex's list at the DS's size, and beside it the touch screen's buttons that there are. False where the view has
// not the room for them, or the touch screen has something else.
inline bool DexList(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    const ScreenImage& t = screens[1];
    const float room = viewWidth - 256;
    // (SEARCH POKeMON and CHECK POKeDEX: two green buttons at the left, and nothing of the kind right of them.)
    auto green = [&](int x, int y) {
        const uint32_t c = Px(t, x, y);
        const int r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
        return g > 60 && g > r + 20 && g > b + 20;
    };
    if (room < 70 || !green(60, 24) || !green(60, 118) || !green(60, 180) || !green(6, 180) || green(104, 180)) return false;
    sc.name = "pokedex";
    // (As far as column 103: between the green buttons and the two round ones, which jump through the list. Those stand
    // between the green ones here, or all of the screen fits.)
    const bool whole = room >= 146;
    const float L = ViewL(viewWidth), X = L + 256, k = std::min(1.0f, room / 104);
    const int from = 17, w = whole ? std::min(256, (int)std::ceil(room)) : 104;
    const float y = 192 - (192 - from) * k;
    sc.items = { At(FullScreen(0), L, 0) };
    sc.items[0].crisp = true;
    sc.items.push_back(FillRect(X, 22, (int)std::ceil(room) + 1, 171, Px(t, 104, from + 1)));
    // (The list's heading goes on over them, with QUIT in it.)
    sc.items.push_back(Across(Crop(0, 255, 0, 1, 22), X - 0.5f, 0, room + 1.5f));
    sc.items.push_back(At(Crop(1, 0, from, w, 192 - from), X, y, k));
    for (int i = 0; i < 2 && !whole; i++)
    {
        Element jump = At(Crop(1, 108, i ? 129 : 47, 33, 34), X + (i ? 56 : 14) * k, y + (88 - 17 - from) * k, k);
        jump.keys[0] = Px(t, 114, 96), jump.keys[1] = Px(t, 106, 96), jump.keys[2] = Px(t, 103, 96); // (the plate they stand on, and beside it)
        jump.keyRing = 7;
        sc.items.push_back(jump);
    }
    Element quit = At(Crop(1, 114, 1, 52, 14), X + (room - 52) / 2, 4);
    quit.keys[0] = Px(t, 112, 8);
    quit.crisp = true;
    sc.items.push_back(quit);
    return true;
}

// The Pokedex page's BACK or NEXT, 156 wide with an arrow and a word far apart, as narrow as those leave it, in the middle
// of the view's columns x0-x1.
inline void TurnButton(Scene& sc, const ScreenImage& t, int top, float x0, float x1, float midY, float most)
{
    constexpr int left = 50, right = 206, rows = 36, end = 9, plain = 70, gap = 5;
    struct { int a, b; } part[2] = {};
    int n = 0;
    for (int x = left + end; x < right - end; x++)
    {
        bool drawn = false;
        for (int y = top + 6; y < top + rows - 6 && !drawn; y++) drawn = Px(t, x, y) != Px(t, plain, y);
        if (!drawn) continue;
        if (n && x - part[n - 1].b < 10) part[n - 1].b = x + 1;
        else if (n < 2) part[n++] = { x, x + 1 };
        else part[1].b = x + 1;
    }
    if (n < 2) return;
    const int first = part[0].b - part[0].a, second = part[1].b - part[1].a, width = 2 * end + first + second + gap + 4;
    const float k = std::min(most, (x1 - x0 - 6) / width), x = (x0 + x1 - width * k) / 2, y = midY - rows * k / 2;
    sc.items.push_back(Across(Crop(1, plain, top, 1, rows), x + (end - 0.5f) * k, y, (width - 2 * end + 1) * k, k));
    auto put = [&](int from, int w, float at, bool corner) {
        Element e = At(Crop(1, from, top, w, rows), x + at * k, y, k);
        if (corner) e.keys[0] = Px(t, left - 4, top + 2), e.keyRing = 5;
        sc.items.push_back(e);
    };
    put(left, end, 0, true);
    put(right - end, end, (float)(width - end), true);
    put(part[0].a, first, end + 2, false);
    put(part[1].a, second, (float)(end + 2 + first + gap), false);
}
// A page of the Pokedex: INFO, the DS's own page over the touch screen's row of tabs, both to the view's edges, and the two
// buttons that turn to the next Pokemon beside them. AREA, CRY and SIZE have controls of their own all over the touch
// screen: these beside the page, over the same tabs. False where the touch screen has not got that row.
inline bool DexPage(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    const ScreenImage& t = screens[1];
    constexpr int kRow = 45; // (rows 0-44: the tabs INFO, AREA, CRY and SIZE, and the way back)
    auto even = [&](int y) { for (int x = 1; x < 6; x++) if (Px(t, x, y) != Px(t, 0, y) || Px(t, 255 - x, y) != Px(t, 255, y)) return false; return true; };
    auto pink = [&](int x, int y) { const uint32_t c = Px(t, x, y); return ((c >> 16) & 0xFF) > ((c >> 8) & 0xFF) + 30 && (c & 0xFF) > ((c >> 8) & 0xFF) + 30; };
    if (!even(4) || !even(20) || !even(40) || !pink(216, 16) || !pink(216, 30)) return false;
    const float L = ViewL(viewWidth), R = ViewR(viewWidth);
    sc.name = "pokedex-page";
    // (INFO's touch screen: plain between and beside its two long buttons.)
    const uint32_t paper = Px(t, 20, 102);
    const bool info = Px(t, 128, 102) == paper && Px(t, 236, 102) == paper && Px(t, 20, 75) == paper && Px(t, 20, 131) == paper &&
                      Px(t, 70, 75) != paper && Px(t, 70, 131) != paper && Px(t, 190, 75) != paper && Px(t, 190, 131) != paper;
    const ScreenImage& p = screens[0];
    const float k = 192.0f / (192 + kRow), x = 128 - 128 * k, foot = 192 * k;
    if (!info)
    {
        const float X = L + 256 * k, room = R - X, ck = std::min(k, room / 256);
        sc.softBars = false;
        sc.items = { FillRect(L - 1, -1, (int)std::ceil(viewWidth) + 2, 194, Px(t, 0, 4)) };
        if (ck < 0.5f)
        {
            // (No room for them there: the two screens side by side, on the tabs' colour.)
            const float half = viewWidth / 512, y = 96 - 96 * half;
            sc.items.insert(sc.items.end(), { At(FullScreen(0), L, y, half), At(FullScreen(1), 128, y, half) });
            return true;
        }
        // The controls at the foot of that column, their plain first rows going on above them.
        constexpr int h = 192 - kRow - 1, rows = 3;
        const float cx = X + (room - 256 * ck) / 2, cy = foot - h * ck;
        for (float y = cy + 0.5f; y > 0; y -= rows * ck - 0.5f) sc.items.push_back(At(Crop(1, 0, kRow + 1, 256, rows), cx, y - rows * ck, ck));
        sc.items.push_back(At(Crop(1, 0, kRow + 1, 256, h), cx, cy, ck));
        HgssWide::CaseToEdges(sc, viewWidth);
        sc.items.push_back(Across(Crop(0, 255, 0, 1, 16), X - 0.5f, 0, room + 1.5f, k));
        sc.items.push_back(At(FullScreen(0), L, 0, k));
        for (const float to : { L - 1, 256 - x - 0.5f }) sc.items.push_back(Across(Crop(1, to < 0 ? 0 : 255, 0, 1, kRow), to, foot, x - L + 1.5f, k));
        sc.items.push_back(At(Crop(1, 0, 0, 256, kRow), x, foot, k));
        return true;
    }
    sc.items = { At(FullScreen(0), x, 0, k), At(Crop(1, 0, 0, 256, kRow), x, foot, k) };
    HgssWide::CaseToEdges(sc, viewWidth);
    // (The checks behind the page, four by four, instead of its last columns drawn wider. A side's own column has one of
    // their two colours; the other is in the other side's, or where both sides have the same, four rows on. The name's
    // panel, rows 24-61, goes on at the right.)
    if (Px(p, 0, 72) == Px(p, 0, 76) || Px(p, 0, 72) != Px(p, 1, 72) || Px(p, 255, 72) != Px(p, 254, 72)) return true;
    static const struct { int y0, y1, on; } kBands[] = { { 0, 23, 4 }, { 23, 63, 4 }, { 63, 86, -4 }, { 86, 126, -4 }, { 126, 188, 4 }, { 188, 192, -4 } };
    for (int right : { 0, 1 })
        for (int i = 0; i * 4 * k < x - L; i++)
        {
            const float at = right ? 256 - x + 4 * i * k - 0.25f : x - 4 * (i + 1) * k;
            const int own = right ? 255 : 0;
            for (const auto& b : kBands)
            {
                if (right && b.y0 == 23) continue;
                int col = own, on = 0;
                if (!(i & 1)) // (next to the page: the colour its last column has not)
                {
                    const int y = b.y0 == 188 ? 189 : (b.y0 + b.y1) / 2;
                    if (b.y0 != 23 && Px(p, 0, y) != Px(p, 255, y)) col = 255 - own;
                    else on = b.on;
                }
                if (!b.y0 && on) continue;
                sc.items.push_back(Across(Crop(0, col, b.y0 + on, 1, b.y1 - b.y0), at, b.y0 * k, 4 * k + 0.25f, k));
            }
        }
    TurnButton(sc, t, 57, L, x, (192 + kRow / 2.0f) * k, k);
    TurnButton(sc, t, 113, 256 - x, R, (192 + kRow / 2.0f) * k, k);
    return true;
}

// The keyboard for names under its question, the keyboard's own lines behind both of them, to the view's edges.
inline void Naming(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    if (!screens || !screens[0].pixels || !screens[1].pixels || !Wide(viewWidth) || sc.items.size() != 2) return;
    Element& box = sc.items[0];
    // (Round the question's box the top screen is empty, black as a rule.)
    box.keys[0] = Px(screens[0], 0, box.sy);
    box.keyRing = 4;
    const Element keys = sc.items[1];
    const float L = ViewL(viewWidth) - 1;
    sc.items.insert(sc.items.begin(), { FillRect(L, -1, (int)std::ceil(viewWidth) + 2, (int)std::ceil(keys.dy) + 2, Px(screens[1], 0, 0)),
                                        Across(Crop(1, 0, 0, 1, 192), L, keys.dy, viewWidth + 2, keys.scale) });
}

// "Pokedex registration completed": the Pokedex's page of a Pokemon just caught, on the battle's screen (told by its
// heading, plain and with a line under it at both sides). Its checks, four by four, and its panel go on across the view.
inline bool Registration(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    if (!screens || !screens[0].pixels || !Wide(viewWidth) || sc.items.empty()) return false;
    const ScreenImage& s = screens[0];
    const uint32_t head = Px(s, 0, 0);
    for (int y = 0; y < 14; y++)
        for (int x : { 0, 1, 254, 255 }) if (Px(s, x, y) != head) return false; // (a flashing arrow from column 3)
    for (int x : { 0, 255 }) if (Px(s, x, 15) == head || Px(s, x, 16) == Px(s, x, 15) || Px(s, x, 15) != Px(s, 0, 15)) return false;
    // (One colour four columns wide at the right, another at the left, the two changing places every four rows: the checks.)
    for (int y : { 72, 96, 116 })
        if (Px(s, 255, y) != Px(s, 252, y) || Px(s, 0, y) == Px(s, 255, y) || Px(s, 0, y) != Px(s, 1, y) || Px(s, 0, y) == Px(s, 0, y + 4)) return false;
    sc.edgeFill = false;
    // Where the other colour of a side's checks is in each band of rows: the other side of the screen, or some rows on.
    static const struct { int y0, y1, on; } kBands[] = { { 0, 20, 0 }, { 20, 68, 4 }, { 68, 128, 0 }, { 128, 188, 4 }, { 188, 192, -4 } };
    // (Rows 22-61 have the name's panel at the right, which goes on there.)
    constexpr int kTop = 22, kFoot = 62;
    for (int right : { 0, 1 })
    {
        const int own = right ? 255 : 0;
        const float room = right ? ViewR(viewWidth) - 256 : -ViewL(viewWidth);
        for (int i = 0; i * 4 < room; i++)
        {
            const float x = right ? 256 + 4 * i - 0.25f : -4 - 4 * i;
            if (i & 1) sc.items.push_back(Across(Crop(0, own, 0, 1, 192), x, 0, 4.25f));
            else for (const auto& b : kBands)
            {
                const bool across = !b.on || (right && b.y0 == 20);
                sc.items.push_back(Across(Crop(0, across ? 255 - own : own, across ? b.y0 : b.y0 + b.on, 1, b.y1 - b.y0), x, b.y0, 4.25f));
            }
        }
    }
    sc.items.push_back(Across(Crop(0, 254, kTop, 1, kFoot - kTop), 254.75f, kTop, ViewR(viewWidth) - 254));
    return true;
}

// Whether the top screen's last column is outside what the game draws there (an evolution's picture: one colour all the way
// down beside a picture).
inline bool Curtain(const ScreenImage* screens)
{
    if (!screens || !screens[0].pixels) return false;
    bool picture = false;
    for (int y = 1; y < HgssWide::kBoxTop; y++)
    {
        if (Px(screens[0], 255, y) != Px(screens[0], 255, 0)) return false;
        picture |= Px(screens[0], 254, y) != Px(screens[0], 254, 0);
    }
    return picture;
}

// Two screens side by side, smaller than the view is high (the title, and pages with no layout of their own): each one's
// first and last rows, where they are plain, go on over and under it instead of black bars.
inline void Halves(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    if (!screens || !Wide(viewWidth) || sc.items.size() != 2) return;
    std::vector<Element> more;
    for (const Element& e : sc.items)
    {
        const ScreenImage& s = screens[e.screen];
        if (!s.pixels || e.sw != 256 || e.sh != 192 || e.dy < 1) continue;
        for (int row : { 0, 191 })
        {
            // (The colour most of the row has: a crack or a grain in it would be drawn on as lines.)
            uint32_t colour = 0;
            int most = 0;
            for (int x = 4; x < 256; x += 8)
            {
                int n = 0;
                for (int o = 0; o < 256; o += 4)
                {
                    int apart = 0;
                    for (int sh : { 16, 8, 0 }) apart = std::max(apart, std::abs((int)((Px(s, x, row) >> sh) & 0xFF) - (int)((Px(s, o, row) >> sh) & 0xFF)));
                    n += apart <= 32;
                }
                if (n > most) { most = n; colour = Px(s, x, row); }
            }
            if (most < 40) continue; // (of 64: a picture, left with its bars)
            const float foot = e.dy + 192 * e.scale, y = row ? foot - 0.5f : -1;
            more.push_back(FillRect(e.dx - 0.5f, y, (int)std::ceil(256 * e.scale) + 1, (int)std::ceil(row ? 193 - y : e.dy + 1.5f), colour));
        }
    }
    sc.items.insert(sc.items.begin(), more.begin(), more.end());
}

// --- The overworld ---
// The games' windows over the world (a question's YES and NO, a list, the money, the save's card) are BG3 there, in whole
// tiles: each goes as far to its side of the view as it was from that side of the DS's screen, the world going on where it
// was. `screen`: where the world is (the touch screen in the Underground).
inline void Windows(Scene& sc, const ScreenImage* screens, int screen, float viewWidth)
{
    const ScreenImage& s = screens[screen];
    if (!s.flags || sc.items.empty() || !Wide(viewWidth) || !sc.wide) return;
    constexpr int TW = 32, TH = HgssWide::kBoxTop / 8;
    uint8_t tile[TH][TW] = {}; // 1: a window's, 2: under a sprite (a Pokemon shown in one)
    for (int ty = 0; ty < TH; ty++)
        for (int tx = 0; tx < TW; tx++)
        {
            int n = 0, o = 0;
            for (int y = ty * 8; y < ty * 8 + 8; y++)
                for (int x = tx * 8; x < tx * 8 + 8; x++)
                {
                    const uint8_t c = LayerClass(s.flags[y * 256 + x]);
                    n += c == LAYER_BG3;
                    o += c == LAYER_OBJ;
                }
            tile[ty][tx] = n >= 24 ? 1 : n + o >= 24 ? 2 : 0; // (a corner has 35 of its 64)
        }
    for (int ty = 0; ty < TH; ty++)
        for (int tx = 0; tx < TW; tx++)
        {
            if (tile[ty][tx] != 1) continue;
            // All the tiles joined to this one: a window if they fill their rectangle, but for what is under a sprite.
            int x0 = tx, x1 = tx + 1, y1 = ty + 1;
            std::vector<std::pair<int, int>> todo = { { tx, ty } };
            tile[ty][tx] = 3;
            for (size_t i = 0; i < todo.size(); i++)
            {
                const auto [cx, cy] = todo[i];
                x0 = std::min(x0, cx); x1 = std::max(x1, cx + 1); y1 = std::max(y1, cy + 1);
                const int by[4][2] = { { cx - 1, cy }, { cx + 1, cy }, { cx, cy - 1 }, { cx, cy + 1 } };
                for (const auto& o : by)
                    if (o[0] >= 0 && o[0] < TW && o[1] >= 0 && o[1] < TH && tile[o[1]][o[0]] == 1) tile[o[1]][o[0]] = 3, todo.push_back({ o[0], o[1] });
            }
            bool whole = true;
            for (int y = ty; y < y1; y++) for (int x = x0; x < x1; x++) whole &= tile[y][x] >= 2;
            const int w = x1 - x0, h = y1 - ty;
            if (!whole || w < 4 || h < 2 || w > 28 || sc.items[0].holeCount == 2) continue;
            // (Its frame can reach a pixel or two out of those tiles.)
            const int px0 = std::max(0, x0 * 8 - 2), px1 = std::min(256, x1 * 8 + 2), py0 = std::max(0, ty * 8 - 2), py1 = std::min(HgssWide::kBoxTop, y1 * 8 + 2);
            const int left = px0, right = 256 - px1;
            if (std::abs(left - right) < 20) continue; // (in the middle, and stays there)
            int* hole = sc.items[0].holes[sc.items[0].holeCount++];
            hole[0] = px0; hole[1] = py0; hole[2] = px1; hole[3] = py1;
            Element e = At(Crop(screen, px0, py0, px1 - px0, py1 - py0), left < right ? ViewL(viewWidth) + left : ViewR(viewWidth) - right - (px1 - px0), py0);
            e.drop = LAYER_3D | LAYER_BACKDROP;
            e.crisp = true;
            e.wideOnly = true;
            sc.items.push_back(e);
        }
}

// One screen on black (the Hall of Fame's panels sliding over it, the save after them): black beside it too, where the
// colours of a panel at the screen's edge would flash, and a message from edge to edge. `diploma`: that page's own paper
// beside it, the colour most of its outer columns have.
inline void Stage(Scene& sc, const ScreenImage* screens, float viewWidth, bool diploma = false)
{
    if (!screens || !Wide(viewWidth) || sc.items.empty()) return;
    const int screen = sc.items[0].screen;
    const ScreenImage& s = screens[screen];
    if (!s.pixels) return;
    if (diploma)
    {
        int most = 0;
        for (int y = 0; y < 192; y++)
            for (int x : { 0, 255 })
            {
                int n = 0;
                for (int o = 0; o < 192; o++) n += (Px(s, 0, o) == Px(s, x, y)) + (Px(s, 255, o) == Px(s, x, y));
                if (n > most) { most = n; sc.bgScreen = screen; sc.bgX = x; sc.bgY = y; }
            }
        sc.softBars = false;
        return;
    }
    for (int y : { 0, 191 })
        for (int x : { 0, 255 }) if (Px(s, x, y)) return;
    sc.softBars = false;
    sc.bgScreen = -1;
    HgssWide::WidenBox(sc, screens, screen, viewWidth);
}

// Cooking Poffins: the checked cloth under the pot (the touch screen, a pattern of 32 pixels) goes on under the top screen's
// picture beside it.
inline void Cloth(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    if (!screens || !Wide(viewWidth) || sc.items.size() != 2) return;
    const ScreenImage& t = screens[1];
    if (!t.pixels) return;
    int other = 0;
    for (int y = 0; y < 32; y += 3)
        for (int x = 0; x < 10; x++) // (the pot begins at column 42 in these rows)
        {
            if (Px(t, x, y) != Px(t, x + 32, y) || Px(t, x, y) != Px(t, x, y + 32)) return;
            other += Px(t, x, y) != Px(t, 0, 0);
        }
    if (other < 20) return; // (one plain colour)
    std::vector<Element> cloth;
    const float left = ViewL(viewWidth);
    for (float x = sc.items[1].dx - 32; x > left - 32; x -= 32)
        for (int y = 0; y < 192; y += 32)
        {
            const int cut = std::max(0, (int)std::floor(left - x));
            Element e = At(Crop(1, cut, 0, 32 - cut, 32), x + cut, (float)y);
            e.crisp = true;
            cloth.push_back(e);
        }
    sc.items.insert(sc.items.begin(), cloth.begin(), cloth.end());
}

// A Poke Mart: the list (a page of its own, BG1, from about column 86 to the right edge, over the counter's band that has
// the words) at the view's right edge, the band across the whole of it. False where there is no such list.
inline bool Mart(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    const ScreenImage& s = screens[0];
    if (!s.flags || !Wide(viewWidth) || !sc.wide || sc.items.empty()) return false;
    auto on = [&](int x, int y) { return LayerClass(s.flags[y * 256 + x]) & (LAYER_BG1 | LAYER_BG2 | LAYER_OBJ); };
    int x0 = 250;
    for (int y = 40; y < 140; y += 6)
    {
        int x = 250;
        while (x > 0 && on(x - 1, y)) x--;
        x0 = std::min(x0, x);
    }
    if (x0 < 60 || x0 > 130) return false;
    for (int y = 4; y < 140; y += 8) if (!on(250, y) || !on(x0 + 8, y)) return false;
    auto page = [&](int x, int y) { return LayerClass(s.flags[y * 256 + x]) & (LAYER_BG1 | LAYER_BG3); };
    int top = 140; // (the band's first row)
    while (top < 152 && !(page(2, top) && page(40, top))) top++;
    if (top == 152) return false;
    for (int x = 1; x < 255; x += 6) if (LayerClass(s.flags[190 * 256 + x]) == LAYER_3D) return false;
    int* hole = sc.items[0].holes[sc.items[0].holeCount++];
    hole[0] = x0; hole[1] = 0; hole[2] = 256; hole[3] = top;
    Element list = At(Crop(0, x0, 0, 256 - x0, top), ViewR(viewWidth) - (256 - x0), 0);
    list.drop = LAYER_3D | LAYER_BACKDROP;
    list.crisp = list.wideOnly = true;
    sc.items.push_back(list);
    Windows(sc, screens, 0, viewWidth);
    const float L = ViewL(viewWidth), R = ViewR(viewWidth);
    // (Its words begin where the DS has them from its left side.)
    sc.items.push_back(Across(Crop(0, 254, top, 1, 192 - top), L + 253, top, R - L - 252));
    sc.items.push_back(At(Crop(0, 0, top, 254, 192 - top), L, top));
    HgssWide::WidenBox(sc, screens, 0, viewWidth);
    return true;
}

// The world with whatever the game has over it.
inline void Field(Scene& sc, const ScreenImage* screens, float viewWidth, int screen = 0)
{
    if (!screens || !screens[screen].pixels || !Wide(viewWidth)) return;
    if (!screen && Mart(sc, screens, viewWidth)) return;
    Windows(sc, screens, screen, viewWidth);
    HgssWide::WidenBox(sc, screens, screen, viewWidth);
}

// A new game's introduction: its plain bands and the words' box to the view's edges. `touch` (PtFuncs::IntroTouch): its
// YES and NO at the DS's size over the box, or the Poke Ball to press.
inline Scene Intro(const ScreenImage* screens, float viewWidth, int touch, int noY)
{
    Scene sc;
    ToEdges(sc, touch ? "intro-touch" : "intro", 0, viewWidth);
    HgssWide::WidenBox(sc, screens, 0, viewWidth);
    if (!touch) return sc;
    const uint32_t behind = Px(screens[1], 90, 82);
    const float R = ViewR(viewWidth);
    auto put = [&](Element e, uint32_t key) {
        e.keys[0] = key;
        e.keyTolerance = 24;
        e.keyRing = 4;
        e.crisp = e.scale == 1;
        sc.items.push_back(e);
    };
    if (touch == 1)
    {
        const int half = 15;
        put(At(Crop(1, 96, 81 - half, 48, 2 * half), R - 56, 70), behind);
        put(At(Crop(1, 96, noY - half, 48, 2 * half), R - 56, 106), Px(screens[1], 90, noY));
    }
    else
    {
        Element ball = At(Crop(1, 56, 24, 146, 148), R - 146 * 0.7f - 6, 72 - 74 * 0.7f, 0.7f);
        ball.border = true;
        sc.items.push_back(ball);
    }
    return sc;
}

// The d-pad on the row: where it goes from `sel` for left 0, right 1, up 2, down 3 (FIGHT 0, BAG 1, RUN 3, POKeMON 2, or
// the moves; 4: a hack's Mega Evolution button at the right end, which up and down reach from any move, going back to
// the move they came from).
template <typename F>
inline int Move(bool commands, int sel, int dir, F usable, int& from)
{
    if (commands || dir < 2) return HgssWide::RowMove(commands, sel, dir, usable);
    const int to = sel == 4 ? from : 4;
    if (!usable(to)) return sel;
    if (to == 4) from = sel;
    return to;
}
} // namespace DpptWide
