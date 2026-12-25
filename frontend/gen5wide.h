// frontend/gen5wide.h -- Black's, White's, Black 2's and White 2's screens on a wide view, put together from the
// games' own pictures.
//
// pickSceneBw2 (main.cpp) and Bw1Layouts (bw1.h) choose what is shown, by the game functions that ran; Adjust, called
// after them, lays the scene they chose out for a view at least kMinWidth wide: message boxes as wide as the view,
// lists at its edge, the menus' patterns and bottom bars carried on to the edges, pages at or near the DS's own size
// with what the other screen says beside them. Narrower views keep the layouts they had. Everything is ordinary
// pieces (merged.h's Element) of the two screens as they are now, found by their layers and colours, so they follow
// the game's fades and languages, and a click lands on the game's own button. Where a function does not find what it
// expects it returns false and the scene stays as it was.
//
// Both screens have a bar along the touch screen's foot (rows 168-191) in every menu, black and shaded, with its
// cross and arrow at the right: BottomBar draws it across the view.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "merged.h"
#include "gen5strip.h"
#include "hgsswide.h"

namespace Gen5Wide
{
using HgssWide::Across;
using HgssWide::At;
using HgssWide::Px;
using HgssWide::ViewL;
using HgssWide::ViewR;
constexpr float kMinWidth = 300;
constexpr int kBarTop = 168, kBarH = 24;
constexpr uint8_t kBgs = LAYER_BG0 | LAYER_BG1 | LAYER_BG2 | LAYER_BG3;

inline int Lum(uint32_t c) { return (int)((((c >> 16) & 0xFF) + ((c >> 8) & 0xFF) + (c & 0xFF)) / 3); }
inline uint8_t Layer(const ScreenImage& s, int x, int y) { return s.flags ? LayerClass(s.flags[y * 256 + x]) : 0; }
constexpr uint8_t kWords = LAYER_BG2 | LAYER_BG3; // (the buttons' words)
inline uint8_t Only(uint8_t layers) { return (uint8_t)(0x7F & ~layers); }
inline Element Drop(Element e, uint8_t layers) { e.drop = layers; return e; }

struct Rect { int x0 = 256, y0 = 192, x1 = 0, y1 = 0; bool any() const { return x1 > x0; } int w() const { return x1 - x0; } int h() const { return y1 - y0; } };
// The pixels of these layers inside a part of a screen.
inline Rect Bounds(const ScreenImage& s, uint8_t layers, int x0, int y0, int x1, int y1)
{
    Rect r;
    for (int y = std::max(0, y0); y < std::min(192, y1); y++)
        for (int x = std::max(0, x0); x < std::min(256, x1); x++)
            if (Layer(s, x, y) & layers)
            {
                r.x0 = std::min(r.x0, x), r.x1 = std::max(r.x1, x + 1);
                r.y0 = std::min(r.y0, y), r.y1 = std::max(r.y1, y + 1);
            }
    return r;
}

// --- Backgrounds ---
// Rows y0-y1 of a screen on both sides of a page drawn from x0 to x1 of the view, at the page's scale k: the pattern
// carried on. `period`: columns the pattern repeats in, taken from the screen's own edges; 256 where the whole row is
// pattern (the other screen of most menus), which then runs on in step with the page's.
inline void Sides(Scene& sc, int screen, int y0, int y1, float x0, float x1, float y, float k, float viewWidth,
                  int period = 256, bool leftOnly = false)
{
    const float L = ViewL(viewWidth), R = ViewR(viewWidth);
    for (float x = x0; x > L;)
    {
        const int w = std::min(period, (int)std::ceil((x - L) / k));
        x -= w * k;
        sc.items.push_back(At(Crop(screen, period - w, y0, w, y1 - y0), x, y, k));
    }
    for (float x = x1; x < R; x += period * k)
    {
        const int w = std::min(period, (int)std::ceil((R - x) / k));
        sc.items.push_back(At(Crop(screen, leftOnly || period == 256 ? 0 : 256 - period, y0, w, y1 - y0), x, y, k));
    }
}
// The same with one stretch of a screen's columns, which leaves gaps over nothing: from[0]-from[0] + n.
inline void Tile(Scene& sc, int screen, int from, int n, int y0, int y1, float x0, float x1, float y, float k, float viewWidth)
{
    const float L = ViewL(viewWidth), R = ViewR(viewWidth);
    auto add = [&](float x) {
        sc.items.push_back(At(Crop(screen, from, y0, n, y1 - y0), x, y, k));
        sc.items.back().stretchX = 1 + 0.3f / n; // (no seam between two)
    };
    for (float x = x0; x > L;) add(x -= n * k);
    for (float x = x1; x < R; x += n * k) add(x);
}
// The view filled from row y to row y + h with a screen's rows y0-y1, all pattern, in step with a page at x0.
inline void Fill(Scene& sc, int screen, int y0, int y1, float x0, float y, float h, float viewWidth)
{
    const float L = ViewL(viewWidth), R = ViewR(viewWidth);
    float from = x0;
    while (from > L) from -= 256;
    for (float at = y; at < y + h; at += y1 - y0)
        for (float x = from; x < R; x += 256)
        {
            const int cut = x < L ? (int)(L - x) : 0, w = std::min(256 - cut, (int)std::ceil(R - x - cut));
            sc.items.push_back(At(Crop(screen, cut, y0, w, std::min(y1 - y0, (int)std::ceil(y + h - at))), x + cut, at));
        }
}
// How light the leftmost and rightmost columns of a screen are (most of them: a card's rim may reach some). `layer`:
// counting only what that layer shows, where it shows enough: Black's party cards stand along most of both edges.
inline int EdgeLight(const ScreenImage& s, int y0, int y1, uint8_t layer = 0)
{
    std::vector<int> light;
    for (int y = y0; y < y1; y += 3)
        for (int x : { 0, 1, 254, 255 })
            if (!layer || Layer(s, x, y) == layer) light.push_back(Lum(Px(s, x, y)));
    if (layer && light.size() < 8) return EdgeLight(s, y0, y1);
    if (light.empty()) return 0;
    std::nth_element(light.begin(), light.begin() + light.size() / 2, light.end());
    return light[light.size() / 2];
}
// The game lightens or darkens a page behind a list of choices, not the pattern of its other screen: that pattern,
// just drawn beside the page from row y on, gets the same veil.
inline void Veil(Scene& sc, const ScreenImage* screens, int patY0, int patY1, int y0, int y1, float y, float h, float viewWidth)
{
    const int pattern = EdgeLight(screens[0], patY0, patY1), page = EdgeLight(screens[1], y0, y1, Layer(screens[0], 1, (patY0 + patY1) / 2)), by = page - pattern;
    if (std::abs(by) < 40) return;
    const int a = by > 0 ? 255 * by / std::max(1, 255 - pattern) : 255 * -by / std::max(1, pattern);
    const float L = ViewL(viewWidth);
    for (float x : { L - 1, 256.0f })
    {
        Element veil = FillRect(x, y, (int)std::ceil(-L) + 1, (int)std::ceil(h), by > 0 ? 0xFFFFFF : 0x000000);
        veil.alpha = (uint8_t)std::clamp(a, 0, 255);
        sc.items.push_back(veil);
    }
}

// --- The bar along the foot ---
inline bool SameColumn(const ScreenImage& s, int a, int b, int y0, int y1)
{
    for (int y = y0; y < y1; y++)
        if (Px(s, a, y) != Px(s, b, y)) return false;
    return true;
}
// Across the view, its cross, arrow and the like (right of the widest empty stretch) at the view's right edge and the
// rest at its left. False where the touch screen has no such bar.
inline bool BottomBar(Scene& sc, const ScreenImage& touch, float viewWidth, int minSplit = 24, bool leftStays = false)
{
    // (Its plain column: one near the right end that comes back often, dark at the foot.)
    int plain = -1, most = 5;
    for (int x = 255; x >= 0; x -= 2)
    {
        int n = 0;
        for (int i = 255; i >= 0; i -= 3) n += SameColumn(touch, x, i, kBarTop + 1, 192);
        if (n > most && Lum(Px(touch, x, kBarTop + 12)) < 110) { most = n; plain = x; } // (not a white message box's)
        if (x < 170 && plain >= 0) break;
    }
    if (plain < 0) return false;
    // (The party's choices reach over the bar: QUIT's plate, blue where the bar is grey, comes back more often than the
    // bar. Then it stays under the others, and the bar goes on from its left end.)
    const uint32_t tone = Px(touch, plain, kBarTop + 12);
    if ((int)(tone & 0xFF) - (int)((tone >> 16) & 0xFF) > 12)
    {
        sc.items.push_back(Across(Crop(1, 1, kBarTop, 1, kBarH), ViewL(viewWidth) - 1, kBarTop, viewWidth + 2));
        sc.items.push_back(At(Crop(1, 0, kBarTop, 256, kBarH), 0, kBarTop));
        return true;
    }
    int split = -1, best = 3;
    for (int x = minSplit, run = 0; x < 250; x++)
    {
        run = SameColumn(touch, x, plain, kBarTop + 1, 192) ? run + 1 : 0;
        if (run > best) { best = run; split = x - run / 2; }
    }
    const float y = kBarTop, L = ViewL(viewWidth);
    sc.items.push_back(Across(Crop(1, plain, kBarTop, 1, kBarH), L - 1, y, viewWidth + 2));
    if (split < 0) { sc.items.push_back(At(Crop(1, 0, kBarTop, 256, kBarH), 0, y)); return true; }
    sc.items.push_back(At(Crop(1, 0, kBarTop, split, kBarH), leftStays ? 0 : L, y));
    sc.items.push_back(At(Crop(1, split, kBarTop, 256 - split, kBarH), ViewR(viewWidth) - (256 - split), y));
    return true;
}

// --- Message boxes ---
// The games' boxes are a background of their own, 252 wide in rows 2-45 or 146-189 (or thereabouts): a white bubble,
// a sign, or a dark glass with a white frame, through which the world shows. `glass`: that one.
struct Box { int x0, x1, y0, y1; uint8_t layer; bool glass; };
inline bool FindBox(const ScreenImage& s, bool top, Box& b, int row = -1, int inset = 6)
{
    if (!s.pixels || !s.flags) return false;
    const int mid = row >= 0 ? row : top ? 24 : 168;
    const uint8_t layer = Layer(s, inset + 6, mid);
    if (!(layer & kBgs)) return false;
    // (From one end to the other: a list of choices at the right may stand over it.)
    int x0 = inset + 6, x1 = x0;
    while (x0 > 0 && Layer(s, x0 - 1, mid) == layer) x0--;
    while (x1 < 255 && Layer(s, x1 + 1, mid) == layer) x1++;
    if (x0 < 1 || x0 > inset || x1 < 255 - inset || x1 > 254) return false;
    int y0 = mid, y1 = mid;
    while (y0 > 0 && Layer(s, 24, y0 - 1) == layer) y0--;
    while (y1 < 191 && Layer(s, 24, y1 + 1) == layer) y1++;
    if (y1 - y0 < 24 || y1 - y0 > 60 || y0 < 1 || y1 > 190) return false;
    b = { x0, x1 + 1, y0, y1 + 1, layer, Lum(Px(s, x0 + 5, mid)) < 110 };
    if (!b.glass) return true;
    // (The glass has its white frame round it.)
    return std::max(Lum(Px(s, x1, mid)), Lum(Px(s, x1 - 1, mid))) > 170 && std::max(Lum(Px(s, 128, y0)), Lum(Px(s, 128, y0 + 1))) > 150;
}
inline bool PlainColumn(const ScreenImage& s, int x, int y0, int y1)
{
    const uint32_t c = Px(s, x, y0);
    for (int y = y0; y < y1; y++)
        if (Px(s, x, y) != c) return false;
    return true;
}
// The box from one edge of the view to the other. The bubble's words go to its left end and its arrow to the right
// one; the tail to whoever speaks is the world's, and the gap in the frame above it stays where it is. The words on
// the glass stay in their place, as the world behind them does.
inline void WidenBox(Scene& sc, const ScreenImage& s, int screen, const Box& b, float viewWidth, float shiftY = 0)
{
    const float L = ViewL(viewWidth), R = ViewR(viewWidth);
    const int h = b.y1 - b.y0, inset = b.x0;
    auto add = [&](Element e, uint8_t layers) {
        e.dy += shiftY;
        e.drop = s.flags ? Only(layers) : 0;
        sc.items.push_back(e);
    };
    if (b.glass)
    {
        // Its frame, from outside in: a white row, two more over the world, a dimmer one; then the dark glass itself.
        const int f = 4;
        const uint32_t ring[f] = { 0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0x707070 };
        auto pane = [&](float x, float y, float w, int rows, uint32_t colour, uint8_t alpha) {
            Element e = FillRect(x, y + shiftY, 1, rows, colour);
            e.stretchX = w;
            e.alpha = alpha;
            e.wideOnly = true;
            sc.items.push_back(e);
        };
        for (int side = 0; side < 2; side++)
        {
            const float x0 = side ? (float)b.x1 : L + inset, x1 = side ? R - (256 - b.x1) : (float)b.x0;
            for (int i = 0; i < f; i++)
            {
                const uint8_t alpha = i ? 190 : 255;
                const float from = side ? x0 : x0 + i, w = x1 - x0 - i;
                pane(from, (float)b.y0 + i, w, 1, ring[i], alpha);
                pane(from, (float)b.y1 - 1 - i, w, 1, ring[i], alpha);
                pane(side ? x1 - 1 - i : x0 + i, (float)b.y0 + i + 1, 1, h - 2 * i - 2, ring[i], alpha);
            }
            pane(side ? x0 : x0 + f, (float)b.y0 + f, x1 - x0 - f, h - 2 * f, 0x040000, 190);
        }
        // (The frame's old ends last: taken over by the glass beside them.)
        add(Across(Crop(screen, b.x0 + f, b.y0, 1, h), b.x0 - 0.25f, (float)b.y0, f + 0.5f), b.layer);
        add(Across(Crop(screen, b.x1 - f - 1, b.y0, 1, h), b.x1 - f - 0.25f, (float)b.y0, f + 0.5f), b.layer);
        return;
    }
    // (The frame's rows, above and below the plain inside: as many as differ from it left of the words.)
    const int c = b.x0 + 9;
    int rim = 9;
    uint32_t inside = 0; // (the colour of most of the box)
    for (int y = b.y0, votes = 0; y < b.y1; y++)
        for (int x = c; x < b.x1 - 12; x++)
        {
            if (!votes) inside = Px(s, x, y);
            votes += Px(s, x, y) == inside ? 1 : -1;
        }
    for (int x = c; x < b.x1 - 12; x += 7) // (the least of many columns: words may start right under it)
    {
        int r = 0;
        while (r < rim && (Px(s, x, b.y0 + r) != inside || Px(s, x, b.y1 - 1 - r) != inside)) r++;
        rim = std::min(rim, r);
    }
    rim = std::max(rim, 2);
    const int end = 12, out = std::max(0, std::min(b.x0, 256 - b.x1) - 3); // (a box further in: against the edges too)
    for (int y : { b.y0, b.y1 - rim })
    {
        // (A column of the frame without the bubble's gap.)
        int from = c;
        const int edge = y == b.y0 ? b.y0 : b.y1 - 1;
        for (int x : { c, 200, 60, 128 })
            if (Px(s, x, edge) != inside) { from = x; break; }
        add(Across(Crop(screen, from, y, 1, rim), L + end, (float)y, viewWidth - 2 * end), b.layer);
        add(At(Crop(screen, end + out, y, 256 - 2 * (end + out), rim), (float)(end + out), (float)y), b.layer);
        add(At(Crop(screen, out, y, end, rim), L, (float)y), b.layer);
        add(At(Crop(screen, 256 - out - end, y, end, rim), R - end, (float)y), b.layer);
    }
    const int y0 = b.y0 + rim, y1 = b.y1 - rim;
    int cut = 238;
    while (cut > 200 && !(PlainColumn(s, cut, y0, y1) && PlainColumn(s, cut - 1, y0, y1))) cut--;
    add(Across(Crop(screen, PlainColumn(s, cut, y0, y1) ? cut : c, y0, 1, y1 - y0), L + cut - out - 0.5f, (float)y0, viewWidth - 256 + 2 * out + 1), b.layer);
    add(At(Crop(screen, out, y0, cut - out, y1 - y0), L, (float)y0), b.layer);
    add(At(Crop(screen, cut, y0, 256 - out - cut, y1 - y0), R - (256 - out - cut), (float)y0), b.layer);
}

// A list or a small window against the screen's right or left edge (choices, YES / NO, money): against the view's.
// The world it covered shows again where it was: one of the world piece's two holes each.
inline void MoveWindows(Scene& sc, const ScreenImage& s, const Box* boxes, int n, float viewWidth)
{
    if (!sc.wide || sc.items.empty() || !s.flags) return;
    for (int side = 0; side < 2; side++)
    {
        const int probe = side ? 9 : 246;
        for (int y = 0; y < 192; y++)
        {
            const uint8_t layer = Layer(s, probe, y);
            bool taken = !(layer & kBgs);
            for (int i = 0; i < n; i++) taken = taken || (y >= boxes[i].y0 - 1 && y <= boxes[i].y1);
            if (taken) continue;
            int foot = y;
            while (foot < 192 && Layer(s, probe, foot) == layer) foot++;
            const int mid = (y + foot) / 2;
            int x0 = probe, x1 = probe;
            while (x0 > 0 && Layer(s, x0 - 1, mid) == layer) x0--;
            while (x1 < 255 && Layer(s, x1 + 1, mid) == layer) x1++;
            const int w = x1 + 1 - x0, h = foot - y;
            // (Clear of the screen's edge by a pixel or more, with the world above, below and beside it.)
            const bool window = h >= 18 && h <= 150 && w >= 30 && w <= 180 && (side ? x0 >= 1 && x0 <= 8 : x1 >= 247 && x1 <= 254) &&
                Layer(s, side ? std::min(255, x1 + 3) : std::max(0, x0 - 3), mid) == LAYER_3D && (y < 2 || Layer(s, (x0 + x1) / 2, y - 1) != layer);
            if (window && sc.items[0].holeCount < 2)
            {
                Element& world = sc.items[0];
                const int r[4] = { x0, y, x1 + 1, foot };
                std::copy(r, r + 4, world.holes[world.holeCount++]);
                Element e = At(Crop(0, x0, y, w, h), side ? ViewL(viewWidth) + x0 : ViewR(viewWidth) - (256 - x0), (float)y);
                e.drop = LAYER_3D | LAYER_BACKDROP;
                e.crisp = true;
                e.wideOnly = true;
                sc.items.push_back(e);
            }
            y = foot;
        }
    }
}
// A shop's list: the game cuts the world down to a small window at the left, its counter, with the money above it and
// the list right of it on a panel. Here the world goes on behind, the money at the view's left and the list at its right.
inline void Shop(Scene& sc, const ScreenImage& s, float viewWidth)
{
    if (!sc.wide || !s.flags || sc.items.empty()) return;
    const uint8_t panel = Layer(s, 2, 2);
    if (!(panel & kBgs) || Layer(s, 91, 60) != panel || Layer(s, 253, 6) != panel || Layer(s, 2, 143) != panel || Layer(s, 40, 100) != LAYER_3D) return;
    sc.items.resize(1);
    sc.items[0].drop |= kBgs | LAYER_OBJ;
    const float L = ViewL(viewWidth), R = ViewR(viewWidth);
    sc.items.push_back(Drop(At(Crop(0, 0, 0, 88, 45), L, 0), LAYER_3D | LAYER_BACKDROP));
    sc.items.push_back(Drop(At(Crop(0, 88, 0, 168, 145), R - 168, 0), LAYER_3D | LAYER_BACKDROP));
}
inline void Talk(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    Shop(sc, screens[0], viewWidth);
    Box boxes[2];
    int n = 0;
    for (bool top : { true, false })
        if (FindBox(screens[0], top, boxes[n])) n++;
    MoveWindows(sc, screens[0], boxes, n, viewWidth);
    for (int i = 0; i < n; i++) WidenBox(sc, screens[0], 0, boxes[i], viewWidth);
}

// --- A new game's introduction ---
// Its backgrounds are shaded in rows: the screen's outermost columns carried on, sharp, to the edges.
inline void Intro(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    sc.softBars = false;
    const std::vector<Element> page = sc.items;
    sc.items.clear();
    Sides(sc, 0, 0, 192, 0, 256, 0, 1, viewWidth, 8);
    sc.items.insert(sc.items.end(), page.begin(), page.end());
    Box b;
    if (!FindBox(screens[0], false, b)) return;
    WidenBox(sc, screens[0], 0, b, viewWidth);
    // (YES and NO, over the box's right end or above it: back over it, at the view's edge.)
    const uint8_t layer = Layer(screens[0], 240, 130);
    if ((layer & kBgs) && Layer(screens[0], 150, 130) != layer)
    {
        int x0 = 240, y0 = 130, y1 = 130;
        while (x0 > 100 && Layer(screens[0], x0 - 1, 130) == layer) x0--;
        while (y0 > 0 && Layer(screens[0], 240, y0 - 1) == layer) y0--;
        while (y1 < 191 && Layer(screens[0], 240, y1 + 1) == layer) y1++;
        if (y1 - y0 < 100) sc.items.push_back(At(Crop(0, x0, y0, 256 - x0, y1 + 1 - y0), ViewR(viewWidth) - (256 - x0), (float)y0));
    }
}

// --- Pages of the touch screen beside an empty pattern ---
// The party and the Trainer Card: the page at the DS's size in the middle, the pattern the other screen shows on both
// sides of it, the bar across the foot.
inline bool PatternPage(Scene& sc, const ScreenImage* screens, float viewWidth, int minSplit, bool leftStays)
{
    Scene page = sc;
    page.items.clear();
    // (What a badge's Gym Leader has to say, in a box on the other screen: over their portraits, above the badges.)
    const Rect words = Layer(screens[0], 20, 100) == LAYER_BG0 && Layer(screens[0], 236, 100) == LAYER_BG0 ? Bounds(screens[0], LAYER_BG0, 0, 0, 256, 192) : Rect();
    if (words.any()) Fill(page, 0, 0, 64, 0, 0, kBarTop, viewWidth);
    else
    {
        // (Behind Black's party the pattern grows light down the other screen until, in its last row of squares, it has
        // the page's own colour: that row over and over.)
        const int square = 32, last = 160;
        bool fades = Px(screens[0], 2, 2) != Px(screens[0], 2, last + 2) && Px(screens[0], 2, 0) != Px(screens[0], 2, 2);
        for (int x = 0; fades && x + square < 256; x++) fades = Px(screens[0], x, last + 2) == Px(screens[0], x + square, last + 2);
        const int from = fades ? last : 0;
        for (int y = 0; y < kBarTop; y += fades ? square : kBarTop)
            Sides(page, 0, from, fades ? from + std::min(square, kBarTop - y) : kBarTop, 0, 256, (float)y, 1, viewWidth);
        Veil(page, screens, from, fades ? 192 : kBarTop, 0, 160, 0, kBarTop, viewWidth);
    }
    // (The gold lines over and under Black 2's badges go on.)
    const uint32_t gold = Px(screens[1], 1, 2);
    if (((gold >> 16) & 0xFF) > 180 && ((gold >> 8) & 0xFF) > 130 && (gold & 0xFF) < 100)
    {
        page.items.push_back(Across(Crop(1, 1, 0, 1, 7), ViewL(viewWidth) - 1, 0, viewWidth + 2));
        page.items.push_back(Across(Crop(1, 1, 164, 1, 4), ViewL(viewWidth) - 1, 164, viewWidth + 2));
    }
    page.items.push_back(At(Crop(1, 0, 0, 256, kBarTop), 0, 0));
    page.items.back().crisp = true;
    if (words.any())
    {
        const float k = std::min(1.0f, 85.0f / words.h());
        page.items.push_back(At(Crop(0, words.x0, words.y0, words.w(), words.h()), 128 - words.w() * k / 2, 2, k));
    }
    Box b;
    const bool said = FindBox(screens[1], false, b, 172, 14) && !b.glass;
    if (!BottomBar(page, screens[1], viewWidth, minSplit, leftStays)) return false;
    if (said) WidenBox(page, screens[1], 1, b, viewWidth);
    page.softBars = false;
    sc = page;
    return true;
}

// The options: what the chosen one does (the other screen's box, rows 145-189), the list and the bar, all at the DS's
// size: the heading and the empty last row, which leave no room for that, are left out. A list with a sixth option
// (hacks) keeps the heading out and is drawn a little smaller.
inline bool Options(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    const ScreenImage& touch = screens[1];
    int bright = 0;
    for (int y = 148; y < 164; y++)
        for (int x = 12; x < 244; x++) bright += Lum(Px(touch, x, y)) > 150;
    const int first = 22, rows = bright > 30 ? kBarTop - first : 145 - first, top = 145, boxH = 45;
    const float k = std::min(1.0f, (float)(kBarTop - boxH) / rows), w = 256 * k, x = 128 - w / 2;
    Scene page = sc;
    page.items.clear();
    Fill(page, 0, 8, 136, 0, 0, kBarTop, viewWidth); // (its crosses, 32 apart)
    page.items.push_back(At(Crop(0, 0, top, 256, boxH), 0, 0));
    page.items.push_back(At(Crop(1, 0, first, 256, rows), x, boxH, k));
    if (!BottomBar(page, touch, viewWidth, 20)) return false;
    sc = page;
    return true;
}

// The Pokedex's list, on the touch screen, between the other screen's heading and the bar. That heading is two bands,
// one under the other (the Pokedex's name, how many were seen and obtained); there is room for them side by side.
inline bool DexList(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    const int titleH = 22, countsY = 22, headH = 26;
    const float L = ViewL(viewWidth), R = ViewR(viewWidth), k = (float)(kBarTop - headH) / kBarTop, w = 256 * k, x = 128 - w / 2;
    if (Lum(Px(screens[0], 128, countsY + 12)) < 150) return false; // (the cover, a fade)
    Scene page = sc;
    page.items.clear();
    page.bgScreen = -1;
    // (The page's plain columns: those beside its picture, where no bracket, name or picture is.)
    Tile(page, 1, 69, 8, 0, kBarTop, x, x + w, headH, k, viewWidth);
    page.items.push_back(At(Crop(1, 0, 0, 256, kBarTop), x, headH, k));
    page.items.push_back(Across(Crop(0, 100, countsY, 1, headH), L - 1, 0, viewWidth + 2));
    page.items.push_back(At(Crop(0, 56, countsY, 200, headH), R - 200, 0));
    page.items.push_back(Across(Crop(0, 110, 2, 1, titleH), L - 1, 0, 101));
    page.items.push_back(At(Crop(0, 0, 2, 98, titleH), L, 0));
    if (!BottomBar(page, screens[1], viewWidth, 100)) return false;
    sc = page;
    return true;
}


// A page's own columns beside its picture: a pattern 8 wide.
inline bool DexEntry(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    Scene page = sc;
    page.items.clear();
    page.softBars = false;
    page.bgScreen = -1;
    const float L = ViewL(viewWidth), R = ViewR(viewWidth);
    // What the other screen adds: its caption along the foot (AREA), a name and a picture in its middle (CRY), or
    // words elsewhere (the places picked on the map, FORMS).
    auto words = [&](int x0, int x1, int y0, int y1) {
        int n = 0;
        for (int y = y0; y < y1; y++)
            for (int x = x0; x < x1; x++) n += Lum(Px(screens[0], x, y)) > 205;
        return n;
    };
    const bool caption = words(8, 248, 170, 190) > 30, middle = words(8, 248, 28, 164) > 30;
    if (!caption && !middle)
    {
        // INFO: the page at the DS's size, its own edges carried on.
        Sides(page, 1, 0, kBarTop, 0, 256, 0, 1, viewWidth, 8);
        // (The card ends in the first three of the last eight columns: a plain one in their place, not its edge again
        // and again.)
        if (Px(screens[1], 249, 60) != Px(screens[1], 254, 60))
            for (float x = 256; x < R; x += 8) page.items.push_back(Across(Crop(1, 254, 0, 1, kBarTop), x, 0, 3));
        // (And a ruler stands at its left edge, once: the plain grey beside it, with the marks along its rows, from the
        // right side, whose grey starts ten rows further down.)
        const ScreenImage& t = screens[1];
        const uint32_t grey = Px(t, 254, 60);
        int y0 = 40, y1 = 40;
        while (y0 > 0 && Px(t, 0, y0 - 1) == grey) y0--;
        while (y1 < kBarTop && Px(t, 0, y1) == grey) y1++;
        if (Px(t, 0, 40) == grey && y1 - y0 > 40)
            for (float x = -8; x > L - 8; x -= 8)
            {
                page.items.push_back(Across(Crop(1, 254, 60, 1, 1), x, (float)y0, 8.25f, (float)(y1 - y0)));
                const int from = 19;
                if (Px(t, 254, from) != grey || y0 > from) continue;
                page.items.push_back(At(Crop(1, 251, from, 5, y1 - from), x + 3, (float)from));
            }
        page.items.push_back(At(Crop(1, 0, 0, 256, kBarTop), 0, 0));
    }
    else if (caption && !middle)
    {
        // AREA: "<Pokemon>'s AREA" above the map, the page's own colour beside it.
        const float k = (float)(kBarTop - 24) / kBarTop, w = 256 * k, x = 128 - w / 2;
        Fill(page, 0, 32, 160, 0, 0, kBarTop, viewWidth);
        page.items.push_back(Across(Crop(0, 24, 168, 1, 24), L - 1, 0, viewWidth + 2));
        page.items.push_back(At(Crop(0, 24, 168, 208, 24), 24, 0));
        page.items.push_back(At(Crop(1, 0, 0, 256, kBarTop), x, 24, k));
    }
    else if (!caption && words(8, 76, 28, 164) + words(180, 248, 28, 164) < 10)
    {
        // CRY: the Pokemon and its name left of its voice.
        const float left = R - 256 - L, w = 104, k = std::min(1.0f, left / w), x = L + (left - w * k) / 2;
        // (On one grid, in step with the page's, whose strip along the top goes on too: the name's panel is framed, and the
        // Pokemon, at its own size, comes without the grid it has there.)
        const float y = (kBarTop - 132 * k) / 2;
        Fill(page, 0, 24, 32, R - 256, 0, kBarTop, viewWidth);
        Sides(page, 1, 0, 13, R - 256, R, 0, 1, viewWidth, 8);
        const uint8_t grid = Layer(screens[0], 78, 150), over = (uint8_t)(0x7F & ~grid);
        const Rect mon = grid && Layer(screens[0], 178, 80) == grid ? Bounds(screens[0], over, 76, 66, 180, 164) : Rect();
        if (mon.any())
        {
            page.items.push_back(At(Crop(0, 81, 34, 94, 28), x + 5 * k, y + 2 * k, k));
            const float mk = std::min(1.0f, (left - 4) / mon.w());
            page.items.push_back(Drop(At(Crop(0, mon.x0, mon.y0, mon.w(), mon.h()), x + ((mon.x0 + mon.x1) / 2.0f - 76) * k - mon.w() * mk / 2, y + ((mon.y0 + mon.y1) / 2.0f - 32) * k - mon.h() * mk / 2, mk), grid));
        }
        else page.items.push_back(At(Crop(0, 76, 32, 104, 132), x, y, k));
        page.items.push_back(At(Crop(1, 0, 0, 256, kBarTop), R - 256, 0));
    }
    else if (Layer(screens[0], 40, 120) != Layer(screens[0], 40, 60) && Layer(screens[0], 40, 120) == Layer(screens[0], 220, 160))
    {
        // FORMS: the heading at the top left, the page under it at the view's right, and the other screen's card (what
        // was seen of the Pokemon) over the empty left end of the page's band.
        const int head = 24;
        const float k = (float)(kBarTop - head) / kBarTop, x = R - 256 * k, ck = 0.66f;
        // (The page's own grid and strip go on, and the band's arrowheads, 64 apart, from where nothing stands on them.)
        Sides(page, 1, 0, kBarTop, x, R, head, k, viewWidth, 8);
        for (float at = x; at > L; at -= 64 * k) page.items.push_back(At(Crop(1, 0, 91, 64, 62), at - 64 * k, head + 91 * k, k));
        page.items.push_back(At(Crop(1, 0, 0, 256, kBarTop), x, head, k));
        // (The heading, its line and the grid over it as far as the edge.)
        for (float at = L + 256; at < R; at += 8) page.items.push_back(At(Crop(0, 248, 0, 8, head), at, 0));
        page.items.push_back(At(Crop(0, 0, 0, 256, head), L, 0));
        page.items.push_back(At(Crop(0, 0, 105, 256, 87), L + 3, 40, ck));
    }
    else
    {
        // Both pages side by side on their pattern.
        const float k = viewWidth / 512, y = (kBarTop - 192 * k) / 2;
        Fill(page, 0, 24, 32, 0, 0, kBarTop, viewWidth);
        page.items.push_back(At(Crop(0, 0, 0, 256, 192), L, y, k));
        page.items.push_back(At(Crop(1, 0, 0, 256, kBarTop), 128, y, k));
    }
    if (!BottomBar(page, screens[1], viewWidth, 160)) return false;
    sc = page;
    return true;
}

// --- The X menu in Black and White ---
// The menu's buttons over the world at the view's lower right, in the game's two columns, above its bar with the
// cross: as Black 2's are drawn (Gen5Strip::FieldMenu), with Black's own buttons, whose tab at the top left leaves the
// menu's white grid showing beside it (not drawn). As large as keeps clear of the player in the middle.
inline float MenuScale(float viewWidth, float width)
{
    return std::min(0.8f, (viewWidth / 2 - 11) / width);
}
inline bool BlackMenu(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    const ScreenImage& touch = screens[1];
    if (!touch.pixels || sc.items.empty()) return false;
    struct Slot { int row, col; } slots[6];
    int n = 0, rows = 0;
    for (int row = 0; row < 3; row++)
        for (int col = 0; col < 2; col++)
        {
            const int bx = col ? 131 : 3, by = 24 + row * 48;
            int dark = 0, light = 0;
            for (int x = bx; x < bx + 123; x++) dark += Lum(Px(touch, x, by + 20)) <= 150;
            for (int y = by + 8; y < by + 35; y += 2)
                for (int x = bx + 8; x < bx + 115; x += 2) light += Lum(Px(touch, x, y)) > 200;
            if (dark * 10 >= 123 * 3 && light >= 8) { slots[n++] = { row, col }; rows = row + 1; }
        }
    if (!n) return false; // opening or closing: the world alone
    sc.items.resize(1);
    sc.items[0].drop = LAYER_BG1;
    const float L = ViewL(viewWidth), R = ViewR(viewWidth), s = MenuScale(viewWidth, 123 + 128), foot = 192 - 24 * s;
    Element dim = FillRect(L, 0, (int)std::ceil(viewWidth), 192, 0x000000);
    dim.alpha = 77;
    sc.items.push_back(dim);
    for (int i = 0; i < n; i++)
    {
        const Slot& b = slots[i];
        const float x = R - 2 * s - (b.col ? 123 : 251) * s, y = foot - 5 * s - ((rows - b.row) * 48 - 7) * s;
        Element shadow = FillRect(x + 2 * s, y + 9 * s, 123, 35, 0x000000);
        shadow.scale = s;
        shadow.alpha = 96;
        sc.items.push_back(shadow);
        Element e = At(Crop(1, b.col ? 131 : 3, 24 + b.row * 48, 123, 41), x, y, s);
        e.keys[0] = 0xFBFBFB;
        e.keys[1] = 0xD3D3D3;
        e.keyRing = 7;
        sc.items.push_back(e);
    }
    sc.items.push_back(Across(Crop(1, 0, kBarTop, 1, kBarH), L, foot, viewWidth, s));
    sc.items.push_back(At(Crop(1, 212, kBarTop, 44, kBarH), R - 44 * s, foot, s));
    return true;
}

// --- Saving ---
// Over the world, as the games' other questions are: the box from edge to edge along the foot, the saved game's card
// (with when it was last saved under it) in the upper right corner, and YES and NO at their own size under the card.
inline bool Save(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    const ScreenImage& touch = screens[1];
    if (!touch.flags || Lum(Px(touch, 20, 108)) <= 200) return false;
    const float R = ViewR(viewWidth), k = 0.64f;
    sc.items.erase(std::remove_if(sc.items.begin(), sc.items.end(), [](const Element& e) { return e.screen == 1; }), sc.items.end());
    // YES and NO, on the box's background over the card's corner.
    // (Once the message is up: before it the screen is still being drawn.)
    Box b;
    const bool message = FindBox(touch, true, b);
    const uint8_t glass = Layer(touch, 12, 24);
    int ax0 = 256, ay0 = 192, ay1 = 0;
    for (int y = 47; y < 168; y++)
        for (int x = 150; x < 256; x++)
            if (Layer(touch, x, y) == glass && (glass & kBgs)) { ax0 = std::min(ax0, x); ay0 = std::min(ay0, y); ay1 = std::max(ay1, y + 1); }
    const bool answers = message && ax0 < 232 && ay1 - ay0 >= 20;
    const int x0 = 12, x1 = 243, y0 = 49, rim = 6;
    const float x = R - 4 - (x1 - x0) * k, y = 4;
    auto piece = [&](Element e, int atX, int atY) { sc.items.push_back(At(e, x + (atX - x0) * k, y + (atY - y0) * k, k)); };
    Element back = FillRect(x, y, x1 - x0, 192 - y0, 0x000000);
    back.scale = k;
    back.border = true;
    sc.items.push_back(back);
    if (answers)
    {
        const int cut = ax0 - 2;
        piece(Crop(1, x0, y0, cut - x0, ay1 - y0), x0, y0);
        Element plain = Crop(1, cut - 1, y0, 1, ay1 - y0);
        plain.stretchX = (float)(x1 - rim - cut + 1);
        plain.crisp = true;
        piece(plain, cut, y0);
        Element rimR = Crop(1, x0, y0, rim, ay1 - y0);
        rimR.flipX = true;
        piece(rimR, x1 - rim, y0);
        piece(Crop(1, x0, ay1, x1 - x0, 192 - ay1), x0, ay1);
        Element ask = At(Crop(1, ax0, ay0, 256 - ax0, ay1 - ay0), R - (256 - ax0), y + (192 - y0) * k + 4);
        ask.drop = Only(glass);
        sc.items.push_back(ask);
    }
    else piece(Crop(1, x0, y0, x1 - x0, 192 - y0), x0, y0);
    if (message) WidenBox(sc, touch, 1, b, viewWidth, 192.0f - 2 - b.y1);
    return true;
}

// --- The Bag ---
// The list at the view's right at the DS's size, the bag beside it, and what the other screen says of the chosen item:
// its card right of the bag and its description under them. With an item chosen, its message is above them and the
// choices are where the game has them, over the list.
inline bool Bag(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    const ScreenImage &top = screens[0], &touch = screens[1];
    if (!top.flags || !touch.flags) return false;
    const float L = ViewL(viewWidth), R = ViewR(viewWidth);
    const int cut = 110;
    Scene page = sc;
    page.items.clear();
    page.bgScreen = -1;
    const float listX = R - (256 - cut), left = listX - L;
    for (float x = listX; x > L; x -= 8) page.items.push_back(At(Crop(1, cut, 0, 8, kBarTop), x - 8, 0)); // (the pattern between the bag and the list)
    Box b;
    const bool chosen = FindBox(touch, true, b);
    const bool item = Layer(top, 128, 70) & LAYER_OBJ;
    page.items.push_back(At(Crop(1, cut, 0, 256 - cut, kBarTop), listX, 0));
    const float room = left - 8, dk = std::min(1.0f, room / 232), descH = 60 * dk, descY = kBarTop - 5 - descH;
    const float cardW = 116, artK = std::clamp((room - cardW - 6) / 108, 0.5f, 1.0f), above = chosen ? 48.0f : 4.0f;
    // The bag (its picture alone, without the pattern).
    Element art = At(Crop(1, 0, 24, 108, 128), L, above + (descY - above - 128 * artK) / 2, artK); // (cut off at the screen's edge there: at the view's)
    if (chosen) art = At(Crop(1, 0, 47, 108, 105), L, above + (descY - above - 105 * artK) / 2, artK);
    art.drop = LAYER_BG0 | LAYER_BG1 | LAYER_BG3 | LAYER_BACKDROP | Layer(touch, 12, 24) * chosen;
    page.items.push_back(art);
    if (item)
    {
        // Its card: the panel's two ends and as much of its middle as holds the name and the picture.
        const float x = L + 4 + (room + 108 * artK) / 2 - cardW / 2 + 3, y = above + (descY - above - 66) / 2;
        page.items.push_back(At(Crop(0, 14, 30, 8, 66), x, y));
        Element mid = Across(Crop(0, 24, 30, 48, 66), x + 8, y, cardW - 16);
        page.items.push_back(mid);
        page.items.push_back(At(Crop(0, 234, 30, 8, 66), x + cardW - 8, y));
        // (The picture's frame from the card; the name, the picture and the number over it.)
        page.items.push_back(At(Crop(0, 101, 59, 54, 35), x + cardW / 2 - 27, y + 29));
        Element name = At(Crop(0, 56, 40, 144, 56), x + cardW / 2 - 72, y + 10);
        name.drop = Only(kWords); // (and how many there are)
        page.items.push_back(name);
        page.items.push_back(At(Crop(0, 12, 99, 232, 60), L + 4, descY, dk));
        page.items.back().border = true;
        page.items.back().borderColor = 0x0A4FB4;
        page.items.back().borderRadius = 2;
    }
    if (chosen) WidenBox(page, touch, 1, b, viewWidth);
    // (The choices, on the box's background, over the list.)
    if (!BottomBar(page, touch, viewWidth, 128)) return false;
    sc = page;
    return true;
}

// --- The summary ---
// Its two pages side by side as large as the view allows, under the top screen's heading at the DS's size. The other
// screen's page is cut to its words' columns (a background of their own, so that how far they reach is known).
inline bool Summary(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    const ScreenImage& top = screens[0];
    if (!top.flags) return false;
    const int headH = 24;
    int x0 = 256, x1 = 0;
    for (int y = 30; y < 188; y++)
        for (int x = 0; x < 256; x++)
            if (Layer(top, x, y) == LAYER_BG0) { x0 = std::min(x0, x); x1 = std::max(x1, x + 1); }
    if (x1 <= x0) return false;
    // (In steps, so that the page does not breathe from one Pokemon to the next.)
    int cols = x1 - std::min(x0, 32) + 8;
    cols = cols <= 160 ? 160 : cols <= 192 ? 192 : 256;
    int from = std::min(x0, 32) - 6;
    from = std::clamp(from, 0, 256 - cols);
    if (x1 > from + cols - 2) from = 256 - cols;
    const float L = ViewL(viewWidth), R = ViewR(viewWidth), H = kBarTop - headH;
    const float k = std::min(viewWidth / (256 + cols), H / kBarTop);
    const float touchX = R - 256 * k, topW = touchX - L;
    // (Wider views show more of the other page.)
    const int show = std::min(256, (int)std::ceil(topW / k));
    from = std::max(0, std::min(from, 256 - show));
    Scene page = sc;
    page.items.clear();
    const float y = headH + (H - kBarTop * k) / 2;
    page.bgColor = Px(screens[1], 250, 100);
    page.items.push_back(Across(Crop(0, 130, 0, 1, headH), L - 1, 0, viewWidth + 2));
    page.items.push_back(At(Crop(0, 0, 0, 110, headH), L, 0));
    // (The page's name, right of the heading: from its first to its last column, clear of the title.)
    int name0 = 118, name1 = 254;
    while (name0 < 200 && SameColumn(top, name0, 114, 12, 20)) name0++;
    while (name1 > name0 && SameColumn(top, name1 - 1, 114, 12, 20)) name1--;
    const int nameW = name1 - name0 + 2;
    page.items.push_back(At(Crop(0, name0 - 1, 8, nameW, headH - 8), std::max(touchX - 2 - nameW, L + 114), 8));
    page.items.push_back(At(Crop(0, from, 192 - kBarTop, show, kBarTop), L, y, k));
    if (Layer(screens[1], 70, 163) == LAYER_OBJ && Layer(screens[1], 70, 180) == LAYER_OBJ)
    {
        // A fifth move, the one to be learned, over the bar.
        const int fifth = 158;
        page.items.push_back(At(Crop(1, 0, 0, 256, kBarTop), touchX, y, k));
        page.items.push_back(Across(Crop(1, 146, fifth, 1, kBarTop - fifth), touchX, y + fifth * k, 147 * k, k)); // (its top there)
        page.items.push_back(Across(Crop(1, 200, kBarTop, 1, 192 - kBarTop), L - 1, kBarTop, viewWidth + 2));
        page.items.push_back(At(Crop(1, 216, kBarTop, 40, 192 - kBarTop), R - 40, kBarTop));
        page.items.push_back(Drop(At(Crop(1, 0, fifth, 150, 192 - fifth), touchX, 191.5f - (192 - fifth) * k, k), Only(LAYER_OBJ)));
        sc = page;
        return true;
    }
    page.items.push_back(At(Crop(1, 0, 0, 256, kBarTop), touchX, y, k));
    if (!BottomBar(page, screens[1], viewWidth, 76)) return false;
    sc = page;
    return true;
}

// --- The battle's band ---
// With the battle's buttons as a strip (BATTLE BUTTONS: STRIP), they take the message box's rows across the whole
// view on a band of one colour, large enough to read: the question the box asks ("What will Tepig do?") is what the
// buttons answer. Messages keep the games' own glass.
//   Its colour, one per pair of games: Black and White [0], Black 2 and White 2 [1]. The near-black of the DS's
// status bar over both, on which the light rims of the games' own buttons show (white swallowed Black's) and beside
// which the glass of the messages does not flash.
constexpr uint32_t kBandColour[2] = { 0x181818, 0x181818 };
// Its edge against the battle, from the top: the rim of each pair's HP gauges.
constexpr uint32_t kBandEdge[2][3] = { { 0x202020, 0xFBFBFB, 0x616161 }, { 0x101010, 0xF3F3F3, 0x9A929A } };
constexpr float kBandTop = 147.25f, kRowTop = 149.75f, kRowH = 19.25f, kRowGap = 2.25f; // two rows of buttons on it


inline void Band(Scene& sc, float x, float viewWidth, bool black)
{
    const float w = ViewR(viewWidth) + 1 - x;
    auto line = [&](float y, float h, uint32_t colour) {
        Element e = FillRect(x, y, 1, 1, colour);
        e.scale = h;
        e.stretchX = w / h;
        sc.items.push_back(e);
    };
    const uint32_t* edge = kBandEdge[!black];
    line(kBandTop, 48, kBandColour[!black]);
    line(kBandTop - 1.25f, 1, edge[0]);
    line(kBandTop - 0.25f, 1, edge[1]);
    line(kBandTop + 0.75f, 0.75f, edge[2]);
}
// One of the touch screen's long buttons (its frame and inside on BG0 and BG1) in the view's rectangle x, y, w, h: its
// ends as wide as they are high there, its middle stretched between them, and over its words (not drawn) its plain
// inside, in one colour.
constexpr int kPlateEnd = 20;
inline void Plate(Scene& sc, const ScreenImage& touch, const Rect& r, float x, float y, float w, float h)
{
    const float k = h / r.h(), end = kPlateEnd * k;
    unsigned c[3] = {}, n = 0;
    for (int j = r.y0 + r.h() * 2 / 5; j < r.y0 + r.h() * 3 / 5; j++)
        for (int i = r.x0 + 12; i < r.x1 - 12; i++)
            if (Layer(touch, i, j) == LAYER_BG1)
            {
                n++;
                for (int b = 0; b < 3; b++) c[b] += (Px(touch, i, j) >> (16 - 8 * b)) & 0xFF;
            }
    n = std::max(1u, n);
    const uint32_t inside = (c[0] / n) << 16 | (c[1] / n) << 8 | (c[2] / n);
    auto fill = [&](float fx, float fy, float fw, float fh) {
        Element e = FillRect(fx, fy, 1, 1, inside);
        e.scale = fh;
        e.stretchX = fw / fh;
        sc.items.push_back(e);
    };
    fill(x + end / 2, y + h * 0.28f, w - end, h * 0.44f);
    for (int part : { 1, 0, 2 })
    {
        const int from = part == 0 ? r.x0 : part == 1 ? r.x0 + kPlateEnd : r.x1 - kPlateEnd, sw = part == 1 ? r.w() - 2 * kPlateEnd : kPlateEnd;
        Element e = At(Crop(1, from, r.y0, sw, r.h()), part == 0 ? x : part == 1 ? x + end - 0.4f : x + w - end, y, k);
        if (part == 1) e.stretchX = (w - 2 * end + 0.8f) / (sw * k); // (a little under both ends: no seam)
        e.drop = Only(LAYER_BG0 | LAYER_BG1);
        sc.items.push_back(e);
    }
    fill(x + end, y + 8 * k, w - 2 * end, h - 16 * k);
}
inline void Piece(Scene& sc, const Rect& r, uint8_t layers, float x, float midY, float k)
{
    sc.items.push_back(At(Crop(1, r.x0, r.y0, r.w(), r.h()), x, midY - r.h() * k / 2, k));
    sc.items.back().drop = Only(layers);
}
// A click on the view's rectangle, onto the middle of the game's button.
inline void Press(Scene& sc, const Rect& r, float x, float y, float w, float h)
{
    const int t[4] = { r.x0 + 8, r.y0 + 6, r.w() - 16, r.h() - 12 };
    Gen5Strip::TouchArea(sc, t, x, y, w, h);
}

// The moves (two by two: type, name and PP on one line each) or the Pokemon a move can be aimed at (two or three
// across, the foes' above), and right of them the buttons the touch screen has below them.
inline void BandButtons(Scene& sc, const ScreenImage& touch, float viewWidth, bool black)
{
    using namespace Gen5Strip;
    const uint32_t cursor = black ? 0xFB0092 : 0xC31028;
    const float L = ViewL(viewWidth) + 4, R = ViewR(viewWidth) - 4, gap = 3;
    const BelowButton* below[3];
    int n = 0;
    if (Layer(touch, 39, 175) == LAYER_BG0)
        below[n++] = Layer(touch, 39, black ? 140 : 150) == LAYER_BG0 ? &(black ? BlackShift() : Black2Shift()) : &(black ? BlackTurn(0) : Black2Turn(0));
    if (Layer(touch, 120, 175) == LAYER_BG0) below[n++] = &(black ? BlackTurn(1) : Black2Turn(1));
    if (Layer(touch, 216, 175) == LAYER_BG0) below[n++] = &(black ? BlackBack() : Black2Back());
    const float ks = n > 2 ? 0.45f : 0.55f;
    float end = R;
    for (int i = 0; i < n; i++) end -= below[i]->width * ks + gap;
    Below(sc, touch, below, n, R + gap, kRowTop, 2 * kRowH + kRowGap, ks, gap, cursor);

    const bool targets = Bounds(touch, LAYER_BG0, 20, 40, 236, 124).any();
    const int across = targets && !(Layer(touch, 4, 56) & kBgs) ? 3 : 2, split = targets ? 87 : 80;
    const float w = (end - L - (across - 1) * gap) / across;
    int cx0, cy0, cx1, cy1;
    const bool on = CursorBox(touch.pixels, cursor, cx0, cy0, cx1, cy1);
    struct Cell { Rect box, icon, name, pp, count; } cells[6];
    int widest = 0;
    for (int i = 0; i < across * 2; i++)
    {
        Cell& c = cells[i];
        const int col = i % across, x0 = across == 3 ? 8 + 80 * col : 128 * col, x1 = x0 + (across == 3 ? 80 : 128);
        const int y0 = i < across ? 32 : split, y1 = i < across ? split : 128;
        c.box = Bounds(touch, LAYER_BG0 | LAYER_BG1, x0, y0, x1, y1);
        if (!c.box.any() || c.box.h() < 24) { c.box = Rect(); continue; }
        if (targets) { c.name = Bounds(touch, kWords, x0, y0, x1, y1); continue; }
        c.icon = Bounds(touch, LAYER_OBJ, x0 + 15, y0 + 22, x0 + 54, y1 - 4);
        c.name = Bounds(touch, kWords, x0, y0, x1, y0 + 27);
        c.pp = Bounds(touch, kWords, x0, y0 + 27, x1, y1);
        // ("PP" and the numbers, apart on the touch screen.)
        for (int x = c.pp.x0 + 4, run = 0; x < c.pp.x1; x++)
        {
            run = Bounds(touch, kWords, x, c.pp.y0, x + 1, c.pp.y1).any() ? 0 : run + 1;
            if (run == 5)
            {
                c.count = Bounds(touch, kWords, x, c.pp.y0, c.pp.x1, c.pp.y1);
                c.pp = Bounds(touch, kWords, c.pp.x0, c.pp.y0, x, c.pp.y1);
                break;
            }
        }
        widest = std::max(widest, c.icon.w() * c.icon.any() + 4 + c.name.w() * c.name.any() + 8 + c.pp.w() * c.pp.any() + 4 + c.count.w() * c.count.any());
    }
    const float cap = 11, k = std::min(1.0f, (w - 2 * cap) / std::max(1, widest));
    for (int i = 0; i < across * 2; i++)
    {
        const Cell& c = cells[i];
        if (!c.box.any()) continue;
        const float x = L + (i % across) * (w + gap), y = kRowTop + (i / across) * (kRowH + kRowGap), mid = y + kRowH / 2;
        Plate(sc, touch, c.box, x, y, w, kRowH);
        if (targets)
        {
            const float tk = c.name.any() ? std::min(1.0f, (w - 2 * cap) / c.name.w()) : 1;
            if (c.name.any()) Piece(sc, c.name, kWords, x + (w - c.name.w() * tk) / 2, mid, tk);
        }
        else if (c.name.any())
        {
            float at = x + cap;
            if (c.icon.any()) Piece(sc, c.icon, LAYER_OBJ, at, mid, k), at += (c.icon.w() + 4) * k;
            Piece(sc, c.name, kWords, at, mid, k);
            float right = x + w - cap;
            if (c.count.any()) Piece(sc, c.count, kWords, right -= c.count.w() * k, mid, k), right -= 4 * k;
            if (c.pp.any()) Piece(sc, c.pp, kWords, right - c.pp.w() * k, mid, k);
        }
        Press(sc, c.box, x, y, w, kRowH);
    }
    for (int i = 0; i < across * 2 && on; i++)
    {
        const Rect& b = cells[i].box;
        const int mx = (cx0 + cx1) / 2, my = (cy0 + cy1) / 2;
        if (b.any() && mx >= b.x0 && mx < b.x1 && my >= b.y0 && my < b.y1)
            Brackets(sc, cx0, cy0, cx1, cy1, L + (i % across) * (w + gap), kRowTop + (i / across) * (kRowH + kRowGap), w, kRowH, 0.5f);
    }
}
inline void BandCommands(Scene& sc, const ScreenImage& touch, float viewWidth, bool black)
{
    using namespace Gen5Strip;
    CommandLook look = black ? BlackCommands() : Black2IsStudio(touch) ? Black2StudioCommands() : Black2Commands();
    const float s = 0.5f;
    const int w = (int)((viewWidth - 8) / s), h = (int)std::lround(kRowH / s), y = (int)std::lround((kRowH + kRowGap) / s), third = (w - 12) / 3;
    const int cell[4][4] = { { 0, 0, w, h }, { 0, y, third, h }, { third + 6, y, w - 2 * third - 12, h }, { w - third, y, third, h } };
    std::copy(&cell[0][0], &cell[0][0] + 16, &look.cell[0][0]);
    for (RoundButton& b : look.button) b.labelScale = 1 / s;
    Commands(sc, touch, look, ViewL(viewWidth) + 4, kRowTop, s);
}
// Is this piece one of the parties' rows of balls (Gen5Strip::PartyRows)?
inline bool IsPartyRow(const Element& e)
{
    return e.screen == 1 && (e.drop & (kBgs | LAYER_BACKDROP)) == (kBgs | LAYER_BACKDROP) && ((e.sw <= 50 && e.sh <= 11 && e.sy < 46 && e.sx == 104) || (e.sw >= 96 && e.sw <= 97 && e.sh == 16));
}
// The battle as its last frames showed it: its top screen's holes and HP boxes (for the pages that open over it), how
// long ago, and when the band last had buttons, over which question.
struct BattleSeen { Element top; std::vector<Element> boxes; int age = 1000, since = 1000, question = 0; };
inline BattleSeen& Seen() { static BattleSeen s; return s; }
inline void BattleBand(Scene& sc, const ScreenImage* screens, float viewWidth, bool black)
{
    const ScreenImage& touch = screens[1];
    // (From one menu to the next the touch screen's Ball closes and opens: the band stays, empty, for those frames; and
    // after the last one until the question behind it has gone.)
    int &since = Seen().since, &question = Seen().question;
    since++;
    const int message = Gen5Strip::MessageEnd(screens[0]);
    const size_t before = sc.items.size();
    std::vector<Element> keep;
    for (const Element& e : sc.items)
        if ((e.screen == 0) || IsPartyRow(e) || (e.screen == -1 && e.sw > 200)) keep.push_back(e);
    const bool shown = keep.size() != before;
    if (!touch.flags || (!shown && since > (message == question ? 50 : 3))) return;
    sc.items = keep;
    Band(sc, ViewL(viewWidth) - 1, viewWidth, black);
    if (!shown) return;
    since = 0;
    question = message;
    // Buttons (BG1) two or three across, with nothing between them at the screen's edges (or the blinking cursor); else
    // the command menu.
    auto clear = [&](int x) { const uint8_t l = Layer(touch, x, 80); return l == LAYER_BACKDROP || l == LAYER_OBJ; };
    if (clear(0) && clear(255) && Layer(touch, 40, 74) == LAYER_BG1 && Layer(touch, 216, 74) == LAYER_BG1) BandButtons(sc, touch, viewWidth, black);
    else BandCommands(sc, touch, viewWidth, black);
}
// The Bag or the party in a battle: the page over the battle, at the view's right clear of the foe's HP box, and its
// lowest buttons (rows 152-191: the pages, USE, SUMMARY, back) at the DS's size on the band.
inline bool BattlePage(Scene& sc, const ScreenImage* screens, float viewWidth, bool black)
{
    const ScreenImage &top = screens[0], &touch = screens[1];
    if (!top.flags || !touch.flags) return false;
    BattleSeen& seen = Seen();
    seen.since = 0;
    seen.question = Gen5Strip::MessageEnd(top);
    const float L = ViewL(viewWidth), R = ViewR(viewWidth);
    if (Gen5Strip::OneColour(touch))
    {
        // (As it fades in and out: the battle with its band.)
        if (!sc.items.empty() && sc.items[0].screen == 0) Band(sc, L - 1, viewWidth, black);
        return true;
    }
    int world = 0;
    for (int x = 4; x < 256; x += 8) world += Layer(top, x, 70) == LAYER_3D && Lum(Px(top, x, 70)) > 24;
    if (world < 8) return false;
    const int foot = 152;
    const float k = std::min((kBandTop - 3) / foot, (viewWidth - 126) / 256), y = kBandTop - 1.25f - (foot - 1) * k;
    sc.items = { FullScreen(0) };
    sc.wide = true;
    sc.softBars = false;
    if (seen.age < 600 && !seen.boxes.empty()) seen.age = 0; // (as long as the page is open)
    else
    {
        // (Not seen, a state loaded here: as the battle has them. pickSceneBw2, BattleBoxes.)
        const bool one = Gen5Strip::BattleKindByBoxes(top.flags) == 1;
        const int hole[2][4] = { { 0, one ? 26 : 4, 128, one ? 54 : 72 }, { one ? 132 : 134, one ? 106 : 82, 256, one ? 142 : 147 } };
        seen.top = FullScreen(0);
        seen.top.holeCount = 2;
        std::copy(&hole[0][0], &hole[0][0] + 8, &seen.top.holes[0][0]);
        Element foe = At(Crop(0, 0, hole[0][1], 128, hole[0][3] - hole[0][1]), L, hole[0][1] - (one ? 4.0f : 0.0f));
        foe.drop = LAYER_3D | LAYER_BACKDROP;
        foe.crisp = foe.wideOnly = true;
        seen.boxes = { foe };
        seen.age = 0;
    }
    Gen5Strip::KeepBoxes(sc, seen.top, { seen.boxes[0] }, 1);
    Element page = At(Crop(1, 0, 0, 256, foot), R - 256 * k, y, k);
    page.border = true;
    page.borderColor = kBandEdge[!black][0];
    sc.items.push_back(page);
    Band(sc, L - 1, viewWidth, black);
    const uint8_t back = Layer(touch, 255, 148) & kBgs; // (the page's background)
    const int split = 213;
    sc.items.push_back(Drop(At(Crop(1, 0, foot, split, 192 - foot), L, 150.5f), back | LAYER_BACKDROP));
    sc.items.push_back(Drop(At(Crop(1, split, foot, 256 - split, 192 - foot), R - (256 - split), 150.5f), back | LAYER_BACKDROP));
    return true;
}
// The touch screen's two answers (rows 34-77 and 82-125) one above the other, `w` x `h` each, and the cursor's brackets.
inline void Answers(Scene& sc, const ScreenImage& touch, float x, float y, float w, float h, float gap, bool black)
{
    Rect box[2], words[2];
    int most = 1;
    for (int i = 0; i < 2; i++)
    {
        box[i] = Bounds(touch, LAYER_BG0 | LAYER_BG1, 0, i ? 80 : 32, 256, i ? 128 : 80);
        words[i] = Bounds(touch, kWords, 0, i ? 80 : 32, 256, i ? 128 : 80);
        most = std::max(most, words[i].w());
        if (box[i].h() < 24) return;
    }
    const float k = std::min(1.0f, (w - 20) / most);
    for (int i = 0; i < 2; i++)
    {
        const float at = y + i * (h + gap);
        Plate(sc, touch, box[i], x, at, w, h);
        if (words[i].any()) Piece(sc, words[i], kWords, x + (w - words[i].w() * k) / 2, at + h / 2, k);
        Press(sc, box[i], x, at, w, h);
    }
    int cx0, cy0, cx1, cy1;
    if (Gen5Strip::CursorBox(touch.pixels, black ? 0xFB0092 : 0xC31028, cx0, cy0, cx1, cy1))
        Gen5Strip::Brackets(sc, cx0, cy0, cx1, cy1, x, y + ((cy0 + cy1) / 2 >= 80) * (h + gap), w, h, 0.5f);
}
// A question with its two answers on the touch screen: its words stay on the glass, the answers at the view's right
// on the band, one above the other as the D-pad moves.
inline void BattleChoice(Scene& sc, const ScreenImage* screens, float viewWidth, bool black)
{
    const ScreenImage& touch = screens[1];
    if (!touch.flags || std::none_of(sc.items.begin(), sc.items.end(), [](const Element& e) { return e.screen == 1; })) return;
    if (Layer(touch, 128, 70) != LAYER_BG1 || Layer(touch, 128, 118) != LAYER_BG1 || Layer(touch, 0, 80) != LAYER_BACKDROP) return;
    sc.items.erase(std::remove_if(sc.items.begin(), sc.items.end(), [](const Element& e) { return e.screen == 1; }), sc.items.end());
    int most = 0;
    for (int i = 0; i < 2; i++) most = std::max(most, Bounds(touch, kWords, 0, i ? 80 : 32, 256, i ? 128 : 80).w());
    const float R = ViewR(viewWidth) - 4, from = Gen5Strip::MessageEnd(screens[0]) + 8.0f;
    const float w = std::clamp(R - from, 70.0f, most + 40.0f);
    Band(sc, R - w - 4, viewWidth, black);
    Answers(sc, touch, R - w, kRowTop, w, kRowH, kRowGap, black);
}

// --- A Pokemon caught, and names ---
// The Pokemon before its glow, as wide as the view, the question ("Give a nickname to the caught Lillipup?") from edge to
// edge, and the touch screen's two answers over its right end.
inline void Register(Scene& sc, const ScreenImage* screens, float viewWidth, bool black)
{
    const ScreenImage &top = screens[0], &touch = screens[1];
    Scene page = sc;
    page.items.clear();
    page.softBars = false;
    page.bgScreen = -1;
    Sides(page, 0, 0, 192, 0, 256, 0, 1, viewWidth, 8);
    page.items.push_back(At(Crop(0, 0, 0, 256, 192), 0, 0));
    Box b;
    if (FindBox(top, false, b))
    {
        // (The glow's own background where the box's ends were.)
        page.items.push_back(Across(Crop(0, 0, 140, 1, 1), ViewL(viewWidth) - 1, (float)b.y0 - 2, viewWidth + 2));
        page.items.back().scale = 192.0f - b.y0 + 2;
        page.items.back().stretchX = (viewWidth + 2) / page.items.back().scale;
        WidenBox(page, top, 0, b, viewWidth);
    }
    if (touch.flags && Layer(touch, 128, 70) == LAYER_BG1 && Layer(touch, 128, 118) == LAYER_BG1 && Layer(touch, 0, 80) == LAYER_BACKDROP)
        Answers(page, touch, ViewR(viewWidth) - 4 - 104, (b.y0 > 60 ? b.y0 : 146) - 52.0f, 104, 23, 2.5f, black);
    sc = page;
}
// Typing a name: the question from edge to edge, the keyboard under it, its rows' own ends carried on.
inline bool Naming(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    Box b;
    if (!FindBox(screens[0], false, b)) return false;
    Scene page = sc;
    page.items.clear();
    page.softBars = false;
    page.bgScreen = -1;
    const int from = 2, rows = 184, y = 40;
    const float k = (192.0f - y) / rows, x = 128 - 128 * k;
    Fill(page, 0, 64, 128, 0, 0, 41, viewWidth);
    Sides(page, 1, from, from + rows, x, 256 - x, y, k, viewWidth, 8);
    page.items.push_back(At(Crop(1, 0, from, 256, rows), x, y, k));
    WidenBox(page, screens[0], 0, b, viewWidth, 2.0f - b.y0);
    sc = page;
    return true;
}

// --- The PC's boxes ---
// The Box (or the party over it) and right of it the choices, as the game has them, at the view's right; at its left the
// chosen Pokemon's card from the other screen: its name, nature, ability and item, and, while the place for the choices
// is empty, its picture and moves there. The card's heading at the top, the bar or a message across the foot.
inline bool Boxes(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    const ScreenImage& touch = screens[1];
    if (!screens[0].flags || !touch.flags) return false;
    const float L = ViewL(viewWidth), R = ViewR(viewWidth);
    const int head = 24, card = 139, gap = 163; // the card's left half; the plain columns between Box and choices
    const uint8_t plain = Layer(touch, gap + 1, 100);
    Scene page = sc;
    page.items.clear();
    page.softBars = false;
    page.bgScreen = -1;
    if (!(plain & kBgs) || Layer(touch, gap + 1, 40) != plain || Layer(touch, gap + 1, 150) != plain)
    {
        // Another page (searching the Boxes): both screens side by side on the pattern.
        const float k = viewWidth / 512, y = (kBarTop - 192 * k) / 2;
        page.bgScreen = 0, page.bgX = 250, page.bgY = 10;
        page.items.push_back(At(Crop(0, 0, 0, 256, 192), L, y, k));
        page.items.push_back(At(Crop(1, 0, 0, 256, kBarTop), 128, y, k));
        if (!BottomBar(page, touch, viewWidth, 60)) return false;
        sc = page;
        return true;
    }
    for (int i = 0; i * 4 < viewWidth; i++)
    {
        page.items.push_back(At(Crop(1, gap, 8, 4, 144), L + i * 4, 24));
        page.items.push_back(At(Crop(1, gap, 8, 4, 24), L + i * 4, 0));
    }
    Box message;
    const bool words = FindBox(touch, false, message, 176);
    int rows = kBarTop; // (or as far as a message, or a shorter one beside the bar, leaves it)
    const bool spoken = Lum(Px(touch, 8, 184)) > 200;
    if (spoken)
        for (rows = 184; rows > 140 && Layer(touch, 8, rows - 1) == Layer(touch, 8, 184);) rows--;
    const float k = std::min((float)(kBarTop - head) / kBarTop, viewWidth / (card + 256)), x = R - 256 * k;
    page.items.push_back(At(Crop(0, 0, 2, 156, head), L, 0));
    // (Down to its last line, the held item, above where a message's box starts, and the same with none: it stays put.)
    const int boxTop = 160;
    page.items.push_back(At(Crop(0, 0, 28, card, 164), L, head + 1, std::min(k, (boxTop - head - 1) / 164.0f)));
    const int from = Layer(touch, 30, 8) == LAYER_OBJ ? 3 : 6; // (Black 2's tabs; Black's are out of sight but for a line)
    page.items.push_back(At(Crop(1, 0, from, 256, rows - from), x, head + from * k, k));
    bool choices = false;
    for (int y = 8; y < 156 && !choices; y += 2)
        for (int sx = 172; sx < 252 && !choices; sx += 4) choices = Layer(touch, sx, y) != plain;
    if (!choices)
    {
        const int left = 140, w = 256 - left, sy = 14, end = words ? boxTop : kBarTop;
        const float px = x + 166 * k, pk = std::min((R - px) / w, (float)(end - 8) / (192 - sy));
        // (Its picture is right of the heading and of the species' card, whose ends reach into these columns.)
        const float at = R - w * pk, foot = end - 192 * pk;
        page.items.push_back(At(Crop(0, 155, sy, 101, 68 - sy), at + (155 - left) * pk, foot + sy * pk, pk));
        page.items.push_back(At(Crop(0, 147, 68, 109, 32), at + (147 - left) * pk, foot + 68 * pk, pk));
        page.items.push_back(At(Crop(0, left, 100, w, 92), at, foot + 100 * pk, pk));
    }
    if (words)
    {
        page.items.push_back(FillRect(L - 1, 162, (int)std::ceil(viewWidth) + 2, 30, 0x000000));
        WidenBox(page, touch, 1, message, viewWidth);
    }
    else
    {
        if (!BottomBar(page, touch, viewWidth, 100)) return false;
        int end = 8;
        while (end < 255 && Layer(touch, end + 1, 184) == Layer(touch, 8, 184)) end++;
        if (spoken) page.items.push_back(At(Crop(1, 0, rows, end + 2, 192 - rows), L, (float)rows)); // (in one piece)
    }
    sc = page;
    return true;
}

// The Town Map: the map at the DS's size, the other screen's own blue beside it, the bar across the foot.
inline bool TownMap(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    Scene page = sc;
    page.items.clear();
    page.softBars = false;
    page.bgScreen = -1;
    page.bgColor = Px(screens[0], 1, 1) & 0xFFFFFF;
    page.items.push_back(At(Crop(1, 0, 0, 256, kBarTop), 0, 0));
    if (!BottomBar(page, screens[1], viewWidth)) return false;
    // What the other screen's card says of the place, on a piece of that card at the bar's empty left end.
    const Rect words = Bounds(screens[0], LAYER_BG0, 0, 70, 256, 192);
    if (words.any() && words.h() < 90)
    {
        const float k = std::min(1.0f, 166.0f / words.w()), h = words.h() * k + 5, x = ViewL(viewWidth) + 3, y = 190 - h;
        Element card = FillRect(x, y, 1000, (int)std::lround(1000 * h / (words.w() * k + 8)), Px(screens[0], words.x0, words.y0 - 2) & 0xFFFFFF);
        card.scale = (words.w() * k + 8) / 1000;
        card.border = true;
        page.items.push_back(card);
        page.items.push_back(Drop(At(Crop(0, words.x0, words.y0, words.w(), words.h()), x + 4, y + 2.5f, k), Only(LAYER_BG0)));
    }
    sc = page;
    return true;
}

// An evolution: the light behind the Pokemon to the view's edges (its outer columns wider, so that the bows go on
// without a bend) and what is said of it from edge to edge.
inline bool Evolution(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    const ScreenImage& top = screens[0];
    if (!top.flags) return false;
    const int outer = 64;
    const float L = ViewL(viewWidth), w = outer - L;
    Scene page = sc;
    page.items.clear();
    page.softBars = false;
    page.bgScreen = -1;
    page.bgColor = 0x000000;
    page.items.push_back(At(Across(Crop(0, 0, 0, outer, 192), 0, 0, w + 0.25f), L, 0));
    page.items.push_back(At(Across(Crop(0, 256 - outer, 0, outer, 192), 0, 0, w + 0.25f), 256.0f - outer - 0.25f, 0));
    page.items.push_back(At(Crop(0, outer, 0, 256 - 2 * outer, 192), (float)outer, 0));
    Box b;
    if (FindBox(top, false, b, 168))
    {
        page.items.push_back(FillRect(L - 1, (float)b.y0, (int)std::ceil(viewWidth) + 2, 192 - b.y0, 0x000000));
        WidenBox(page, top, 0, b, viewWidth);
    }
    sc = page;
    return true;
}

// The title: its legendary Pokemon at the view's whole height against the right edge, the logo left of it, and the
// logo's background fading into the other screen's over the first part of it.
inline bool Title(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    const ScreenImage &top = screens[0], &touch = screens[1];
    if (!top.flags || !touch.flags) return false;
    for (int x : { 4, 128, 252 })
        if (LayerClass(touch.flags[20 * 256 + x]) != LAYER_3D || LayerClass(touch.flags[120 * 256 + x]) != LAYER_3D) return false;
    const uint8_t back = Layer(top, 4, 4), maker = Layer(touch, 8, 186) & kBgs;
    const Rect logo = Bounds(top, kBgs & ~back, 0, 0, 256, 192);
    if (!(back & kBgs) || !logo.any() || logo.w() < 150 || logo.h() < 80) return false;
    const float L = ViewL(viewWidth), R = ViewR(viewWidth), beside = viewWidth - 256; // (the first width without the Pokemon)
    // (A size at which the screen's foot falls between two rows of pixels.)
    const float k = std::min(1.0f, std::floor((beside + 85) / logo.w() * 24) / 24), x = L + 4 - logo.x0 * k, y = 0;
    Scene page = sc;
    page.items.clear();
    page.softBars = false;
    page.bgScreen = -1;
    page.bgColor = Px(top, 2, 190) & 0xFFFFFF;
    page.items.push_back(At(Crop(1, 0, 0, 256, 192), R - 256, 0));
    // The logo's screen: whole beside the Pokemon's, then fainter column by column. Each piece reaches from the left
    // edge a little less far than the one before it, over it: no seams.
    const int whole = std::clamp((int)((R - 256 - x) / k), 1, 256), fade = std::min(256 - whole, 48), step = 3;
    auto strip = [&](int w, uint8_t alpha) {
        // (Its last rows, all one colour, are carried to the view's foot.)
        Element e = At(Crop(0, 0, 0, w, 192), x, y, k);
        Element foot = FillRect(x, 192 * k, 1, (int)std::ceil(192 - 192 * k) + 1, page.bgColor);
        foot.stretchX = w * k;
        e.drop = kBgs & ~back;
        e.alpha = foot.alpha = alpha;
        page.items.push_back(e);
        if (k < 1) page.items.push_back(foot);
    };
    if (x > L) page.items.push_back(At(Across(Crop(0, 0, 0, 1, 192), 0, 0, x - L + 0.5f), L, y, k));
    for (int i = fade / step; i > 0; i--) strip(whole + i * step, (uint8_t)std::max(1, 255 / (i + 1))); // (evenly, one over another)
    strip(whole, 255);
    page.items.push_back(Drop(At(Crop(0, logo.x0, 0, 256 - logo.x0, 192), x + logo.x0 * k, y, k), back | LAYER_BACKDROP));
    if (maker) page.items.push_back(Drop(At(Crop(1, 0, 176, 160, 16), R - 256, 176), Only(maker)));
    sc = page;
    return true;
}

// Black 2's Pokedex search: the other screen's heading and what it asks side by side over the page, as on the list.
inline bool DexSearch(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    const ScreenImage &top = screens[0], &touch = screens[1];
    if (!top.flags || !touch.flags || Layer(top, 4, 4) != LAYER_BG0 || Layer(top, 4, 36) != LAYER_BG0 || Layer(top, 250, 36) != LAYER_BG0 ||
        Layer(top, 128, 100) != LAYER_BG2 || Lum(Px(top, 250, 38)) < 150 || Layer(touch, 128, 180) != LAYER_BG0) return false;
    const int headH = 26, askY = 23;
    const float L = ViewL(viewWidth), R = ViewR(viewWidth), k = (float)(kBarTop - headH) / kBarTop, x = 128 - 128 * k;
    Scene page = sc;
    page.items.clear();
    page.softBars = false;
    page.bgScreen = -1;
    int plain = 0, most = -1; // (a column between two lines of its grid)
    for (int c = 0; c < 3; c++) // (RESET's outline starts at the next)
    {
        int sum = 0;
        for (int row = 0; row < kBarTop; row++) sum += Lum(Px(touch, c, row));
        if (sum > most) most = sum, plain = c;
    }
    page.items.push_back(Across(Crop(1, plain, 0, 1, kBarTop), L - 1, headH, x - L + 1.5f, k));
    // (Its grid's upright lines, eight apart: one of them is among those columns, above RESET.)
    for (int c = 0; c < 3; c++)
        if (Lum(Px(touch, c, 100)) * 4 < Lum(Px(touch, plain, 100)) * 3)
            for (float at = x + (c - 8) * k; at > L - k; at -= 8 * k) page.items.push_back(At(Crop(1, c, 0, 1, 146), at, headH, k));
    // (The boxes' lighter last columns stay their ends, at the view's edge: what is before them is drawn wider.)
    constexpr int wide = 246;
    page.items.push_back(Across(Crop(1, wide, 0, 1, kBarTop), x + wide * k - 0.5f, headH, R - x - 256 * k + 1.5f, k));
    page.items.push_back(At(Crop(1, 0, 0, wide, kBarTop), x, headH, k));
    page.items.push_back(At(Crop(1, wide, 0, 256 - wide, kBarTop), R - (256 - wide) * k, headH, k));
    page.items.push_back(Across(Crop(0, 250, askY, 1, headH), L - 1, 0, viewWidth + 2));
    const int title = 158, ask = 190;
    const float askK = std::min(1.0f, (viewWidth - title - 6) / ask);
    // (From under the heading's shadow, rows 24-27.)
    page.items.push_back(At(Crop(0, 4, askY + 5, ask, headH - 9), L + title + 5, 2 + 3 * askK + (headH - 6) * (1 - askK) / 2, askK));
    page.items.push_back(Across(Crop(0, 180, 0, 1, 22), L - 1, 0, title + 1));
    page.items.push_back(At(Crop(0, 0, 0, title, 22), L, 0));
    if (!BottomBar(page, touch, viewWidth, 100)) return false;
    sc = page;
    return true;
}

// Black 2's Unova Link (the Key System, the Memory Link): its list and what the chosen entry does side by side on the
// pages' own pattern, under the heading.
inline bool UnovaLink(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    const ScreenImage &top = screens[0], &touch = screens[1];
    if (!top.flags || !touch.flags || Layer(top, 20, 14) != LAYER_BG2 || Layer(top, 8, 60) != LAYER_BG3 || Layer(top, 250, 60) != LAYER_BG3 ||
        Layer(top, 60, 39) != LAYER_BG1 || Layer(touch, 2, 100) != LAYER_BG3) return false;
    for (int x : { 14, 128, 240 })
        if (Layer(touch, x, 170) != LAYER_BG0 || Lum(Px(touch, x, 170)) < 200) return false;
    const int listX = 14, listW = 228, listY = 24, boxX = 8, boxW = 240, headH = 22;
    const float L = ViewL(viewWidth), k = std::min((viewWidth - 16) / (listW + boxW), (184.0f - headH) / 180), gap = (viewWidth - (listW + boxW) * k) / 3;
    const float y = headH + (192 - headH - 180 * k) / 2;
    Scene page = sc;
    page.items.clear();
    page.softBars = false;
    page.bgScreen = -1;
    Tile(page, 0, 240, 16, 0, 192, L, L, 0, 1, viewWidth);
    page.items.push_back(Drop(At(Crop(0, 0, 0, 128, headH + 6), L, 0), Only(LAYER_BG2 | LAYER_BG0)));
    page.items.push_back(Drop(At(Crop(0, listX, listY, listW, 192 - listY), L + gap, y, k), Only(LAYER_BG1)));
    page.items.push_back(Drop(At(Crop(1, boxX, 6, boxW, 180), L + 2 * gap + listW * k, y, k), Only(LAYER_BG0)));
    sc = page;
    return true;
}

// --- All of them ---
// black: Black and White; the others are Black 2 and White 2 (and hacks of it). strip: the battle's buttons are the
// strip, in a game whose touch screen is the original's.
inline void Adjust(Scene& sc, const ScreenImage* screens, float viewWidth, bool black, bool strip)
{
    if (viewWidth < kMinWidth || !screens || !screens[0].pixels || !screens[1].pixels || sc.items.empty()) return;
    auto is = [&](const char* name) { return !std::strcmp(sc.name, name); };
    BattleSeen& seen = Seen();
    seen.age++;
    if (is("battle"))
    {
        std::vector<Element> boxes;
        for (const Element& e : sc.items)
            if (e.wideOnly) boxes.push_back(e);
        if (!boxes.empty()) seen.top = sc.items[0], seen.boxes = boxes, seen.age = 0;
        if (strip) BattleBand(sc, screens, viewWidth, black);
    }
    else if (is("battle-list")) { if (strip) BattlePage(sc, screens, viewWidth, black); }
    else if (is("battle-choice")) { if (strip) BattleChoice(sc, screens, viewWidth, black); }
    else if (is("top")) Talk(sc, screens, viewWidth);
    else if (is("intro")) Intro(sc, screens, viewWidth);
    else if (is("party")) PatternPage(sc, screens, viewWidth, 180, true);
    else if (is("trainer-card")) PatternPage(sc, screens, viewWidth, 24, false);
    else if (is("options")) Options(sc, screens, viewWidth);
    else if (is("pokedex-list")) DexList(sc, screens, viewWidth);
    else if (is("pokedex-entry") || is("pokedex-area") || is("pokedex-page")) DexEntry(sc, screens, viewWidth);
    else if (is("start-menu") && black) BlackMenu(sc, screens, viewWidth);
    else if (is("save")) Save(sc, screens, viewWidth);
    else if (is("bag")) Bag(sc, screens, viewWidth);
    else if (is("summary")) Summary(sc, screens, viewWidth);
    else if (is("dex-register") || is("dex-register-ask")) Register(sc, screens, viewWidth, black);
    else if (is("naming")) Naming(sc, screens, viewWidth);
    else if (is("pc-box")) Boxes(sc, screens, viewWidth);
    else if (is("evolution")) Evolution(sc, screens, viewWidth);
    else if (is("spread")) Title(sc, screens, viewWidth) || DexSearch(sc, screens, viewWidth) || UnovaLink(sc, screens, viewWidth);
    else if (is("town-map")) TownMap(sc, screens, viewWidth);
}
} // namespace Gen5Wide
