// frontend/hgsswide.h -- HeartGold's and SoulSilver's screens on a wide view, put together from the game's own pictures.
//
// The layouts pickScene (main.cpp) and the native games (scene_gen4.h) share: the message box as wide as the view, the
// menus with the other screen's part of the page beside them, the overworld's questions and the save over the world.
// Everything is ordinary pieces (merged.h's Element) of the two screens as they are now, so they follow the game's
// fades, its languages and its text frames, and every compositor draws them. Used on views at least kMinWidth wide;
// each function that has to recognise something on the screens returns false, having added nothing, where it does not.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include "merged.h"

namespace HgssWide
{
constexpr float kMinWidth = 300;

inline uint32_t Px(const ScreenImage& s, int x, int y) { return s.pixels[y * 256 + x] & 0xFFFFFF; }
inline float ViewL(float viewWidth) { return 128 - viewWidth / 2; }
inline float ViewR(float viewWidth) { return 128 + viewWidth / 2; }
inline Element At(Element e, float x, float y, float scale = 1.0f)
{
    e.dx = x;
    e.dy = y;
    e.scale = scale;
    return e;
}
// A piece drawn `w` wide whatever its own width (a plain column, a pattern).
inline Element Across(Element e, float x, float y, float w, float scale = 1.0f)
{
    e = At(e, x, y, scale);
    e.stretchX = w / (e.sw * scale);
    e.crisp = e.sw == 1;
    return e;
}
// The columns of x0..x1 (exclusive), rows y0..y1, that are not all the colour of column `plain`: false if none.
inline bool Extent(const ScreenImage& s, int x0, int x1, int y0, int y1, int plain, int& a, int& b)
{
    a = x1;
    b = x0 - 1;
    for (int x = x0; x < x1; x++)
        for (int y = y0; y < y1; y++)
            if (Px(s, x, y) != Px(s, plain, y)) { a = std::min(a, x); b = x; break; }
    return b >= a;
}

// --- The message box ---
// Every text frame the game has is drawn from the same tiles in the same places: rows 144-191, the left end in columns
// 0-15, the right end (with the arrow) in 232-255, and between them one tile repeated along the top (rows 144-151)
// and one along the foot (184-191) round a plain window. So the box is told by that repetition, in a background of
// its own, and can be made wider by more of the same tiles.
constexpr int kBoxTop = 144, kBoxL = 16, kBoxR = 232;
// Whether the game has something of its own over the box at (x, y): a sprite or another background, near its top edge.
// In a double battle the gauge of the second Pokémon hangs over that edge, and so does the window with a Pokémon's
// new stats.
inline bool OverBox(const ScreenImage& s, uint8_t layer, int x, int y)
{
    if (!s.flags || x < kBoxL + 32 || y >= kBoxTop + 24) return false;
    // (Not the background the box itself is on, which shows round its corners.)
    const uint8_t behind = LayerClass(s.flags[kBoxTop * 256]) & 0x0F;
    return LayerClass(s.flags[y * 256 + x]) & (LAYER_OBJ | (0x0F & ~(layer | behind)));
}
inline bool FindBox(const ScreenImage& s, uint8_t* boxLayer = nullptr)
{
    if (!s.pixels) return false;
    // (Its layer; a frame can leave out some of its pixels, the picture behind showing there.)
    const uint8_t layer = s.flags ? LayerClass(s.flags[(kBoxTop + 5) * 256 + 20]) : 0;
    if (s.flags && !(layer & 0x0F)) return false;
    auto box = [&](int x, int y) { return !s.flags || LayerClass(s.flags[y * 256 + x]) == layer; };
    for (int y = kBoxTop; y < 192; y++)
    {
        if (y == kBoxTop + 8) y = 184;
        const bool inside = y > kBoxTop + 3 && y < 188;
        for (int x = kBoxL; x + 8 < kBoxR; x++)
        {
            if (OverBox(s, layer, x, y) || OverBox(s, layer, x + 8, y)) continue;
            const bool here = box(x, y);
            if (here != box(x + 8, y) || (inside && !here) || (here && Px(s, x, y) != Px(s, x + 8, y))) return false;
        }
    }
    bool frame = false; // (not a band of one colour)
    for (int y = kBoxTop + 2; y < kBoxTop + 9 && !frame; y++) frame = Px(s, 20, y) != Px(s, 20, kBoxTop + 1);
    if (!frame) return false;
    // (Its two ends: a background shaded in bands across the whole screen has none.)
    auto ends = [&](int x0, int x1) {
        for (int x = x0; x < x1; x++)
        {
            bool side = true;
            for (int y = 160; y < 176 && side; y += 3) side = Px(s, x, y) != Px(s, kBoxR - 1, y);
            if (side) return true;
        }
        return false;
    };
    if (!ends(1, 14) || !ends(234, 255)) return false;
    if (boxLayer) *boxLayer = layer;
    if (!s.flags) return true;
    int above = 0, samples = 0;
    for (int x = kBoxL; x < kBoxR; x += 4, samples++) above += box(x, kBoxTop - 1); // (a picture that runs on above it is no box)
    return above * 2 < samples;
}
// Drawn over the scene, from one edge of the view to the other: the text at the left, the arrow at the right.
inline bool WidenBox(Scene& sc, const ScreenImage* screens, int screen, float viewWidth)
{
    uint8_t layer = 0;
    if (!screens || viewWidth < kMinWidth || !FindBox(screens[screen], &layer)) return false;
    const ScreenImage& s = screens[screen];
    const float L = ViewL(viewWidth), R = ViewR(viewWidth), y = kBoxTop;
    if (!screen) sc.edgeFillFoot = kBoxTop;
    auto bare = [&](int x) {
        for (int r = 153; r < 184; r++)
            if (Px(s, x, r) != Px(s, x, 152)) return false;
        return true;
    };
    // Where it is cut: before its right end, or, with a question's two small signs of the buttons to press (columns
    // 210-226, right of any words), before those, so that they stay at the box's right end.
    // (`over`: the first column with something over the box's top edge, down to row `foot`: see OverBox.)
    int cut = kBoxR, plain = kBoxR - 1, over = 256, end = 0, foot = 0;
    for (int r = kBoxTop; r < kBoxTop + 24; r++)
        for (int x = 0; x < 256; x++)
            if (OverBox(s, layer, x, r)) { over = std::min(over, x); end = std::max(end, x + 1); foot = r + 1; }
    // (Only in the box's first row, clear above its frame: the picture behind it, the light on the first Pokemon.)
    const bool behind = foot == kBoxTop + 1;
    if (behind) over = 256;
    for (int x = kBoxR - 1; x > (over < 256 ? kBoxL + 8 : 200); x--)
        if (bare(x)) { plain = x; break; }
    if (bare(kBoxR - 1) && !bare(218))
        for (int x = 209, run = 0; x > 196; x--)
        {
            run = bare(x) ? run + 1 : 0;
            if (run == 7) { cut = x + 7; plain = x + 3; break; }
        }
    auto add = [&](Element e) {
        e.drop = layer ? (uint8_t)(0x7F & ~(layer | (behind ? 0 : LAYER_OBJ))) : (uint8_t)LAYER_3D;
        sc.items.push_back(e);
    };
    const float x0 = L + cut, gap = viewWidth - 256;
    add(Across(Crop(screen, plain, kBoxTop + 8, 1, 32), x0 - 0.5f, y + 8, gap + 1));
    // (As many whole tiles as come nearest to the gap, drawn a little narrower or wider to fit it.)
    const int tiles = std::max(1, (int)std::lround(gap / 8)), most = std::min(25, (over - kBoxL - 8) / 8);
    for (int t = 0; t < tiles; t += most)
    {
        const int n = std::min(most, tiles - t);
        for (int r : { 0, 40 })
            add(Across(Crop(screen, kBoxL + cut % 8, kBoxTop + r, n * 8, 8), x0 + gap * t / tiles, y + r, gap * n / tiles + 0.25f));
    }
    if (over == 256)
    {
        add(At(Crop(screen, 0, kBoxTop, cut, 48), L, y));
        add(At(Crop(screen, cut, kBoxTop, 256 - cut, 48), R - (256 - cut), y));
        return true;
    }
    // The top edge from its clean columns and the plain colour under the rest, then what was over the box over it again
    // where the battle has it, at the view's right edge.
    add(Across(Crop(screen, plain, kBoxTop + 8, 1, 32), L + kBoxL, y + 8, viewWidth - kBoxL - (256 - kBoxR)));
    const int clean = (over - kBoxL) / 8 * 8;
    add(At(Crop(screen, 0, kBoxTop, kBoxL, 8), L, y));
    for (int x = kBoxL; x < cut; x += clean) add(At(Crop(screen, kBoxL, kBoxTop, std::min(clean, cut - x), 8), L + x, y));
    for (int x = cut; x < kBoxR; x += clean)
        add(At(Crop(screen, kBoxL + (x - kBoxL) % 8, kBoxTop, std::min(clean - 8, kBoxR - x), 8), R - (256 - x), y));
    // (The corner's pixels under the gauge: the left corner's, turned round.)
    for (int x = 0; x < 256 - kBoxR; x++)
        add(At(Crop(screen, std::min(x, kBoxL - 1), kBoxTop, 1, 8), R - 1 - x, y));
    add(At(Crop(screen, kBoxR, kBoxTop, 256 - kBoxR, 8), R - (256 - kBoxR), y));
    add(At(Crop(screen, 0, kBoxTop + 8, cut, 40), L, y + 8));
    add(At(Crop(screen, cut, kBoxTop + 8, 256 - cut, 40), R - (256 - cut), y + 8));
    // (Something that ends before the box does, a list's blinking arrow, stays where it is.)
    Element above = At(Crop(screen, over, kBoxTop, end - over, foot - kBoxTop), end > kBoxR ? R - (end - over) : L + over, y);
    above.drop = (uint8_t)(layer | LAYER_3D | LAYER_BACKDROP);
    sc.items.push_back(above);
    return true;
}

// --- The overworld ---
// The sign with an area's name, which slides in at the top left of the screen (a background of its own, columns
// 3-133): moved to the view's left edge, the world going on where it was. Only over the widened world.
inline bool AreaSign(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    if (!screens || !screens[0].flags || viewWidth < kMinWidth || !sc.wide || sc.items.empty() || sc.items[0].holeCount) return false;
    const uint8_t* fl = screens[0].flags;
    uint8_t layer = 0;
    int x0 = 256, x1 = -1, y1 = -1, n = 0;
    for (int y = 0; y < 48; y++)
        for (int x = 0; x < 200; x++)
        {
            const uint8_t c = LayerClass(fl[y * 256 + x]) & 0x0F;
            if (!c) continue;
            if (layer && c != layer) return false;
            layer = c;
            x0 = std::min(x0, x); x1 = std::max(x1, x); y1 = std::max(y1, y); n++;
        }
    if (!layer || x0 < 1 || x0 > 8 || x1 - x0 < 100 || x1 > 190 || y1 > 44) return false;
    if (n * 10 < (x1 - x0 + 1) * std::min(y1 + 1, 24) * 6) return false;
    Element sign = At(Crop(0, x0, 0, x1 - x0 + 1, y1 + 1), ViewL(viewWidth) + x0, 0);
    sign.drop = LAYER_3D | LAYER_OBJ | LAYER_BACKDROP;
    sign.wideOnly = true;
    Element& world = sc.items[0];
    world.holes[0][0] = x0; world.holes[0][1] = 0; world.holes[0][2] = x1 + 1; world.holes[0][3] = y1 + 1;
    world.holeCount = 1;
    sc.items.push_back(sign);
    return true;
}

// A question's answers: bars across the whole touch screen (YES and NO, and the like), one above another. Each is
// made as small as its word: its ends and corners, the word and as much of its plain face as goes round it, all at
// the DS's size, stacked at the view's right edge above the message box.
struct Answers { int n = 0, y0[5] = {}, y1[5] = {}, ly0[5] = {}, ly1[5] = {}, lx0 = 256, lx1 = -1, x0 = 0, x1 = 0; };
// (A column of a bar with nothing on it: right of its rounded end, left of its words, which can start at column 16.)
constexpr int kAnswerPlain = 12;
inline bool FindAnswers(const ScreenImage& s, Answers& a)
{
    if (!s.pixels || !s.flags) return false;
    a = Answers();
    auto on = [&](int x, int y) { return !(LayerClass(s.flags[y * 256 + x]) & (LAYER_BG2 | LAYER_BG3 | LAYER_BACKDROP)); };
    int start = -1;
    for (int y = 0; y <= 192; y++)
    {
        // (Two buttons side by side, as at a PC, are AddGrid's.)
        const bool bar = y < 192 && on(24, y) && on(127, y) && on(232, y);
        if (bar && start < 0) start = y;
        if (bar || start < 0) continue;
        if (a.n == 5 || y - start < 24 || y - start > 48) return false;
        a.y0[a.n] = start;
        a.y1[a.n++] = y;
        start = -1;
    }
    if (a.n < 2) return false;
    const int mid = (a.y0[0] + a.y1[0]) / 2;
    int x0 = 0, x1 = 255;
    while (x0 < 24 && !on(x0, mid)) x0++;
    while (x1 > 232 && !on(x1, mid)) x1--;
    if (x0 > 12 || x1 < 243) return false;
    a.x0 = x0;
    a.x1 = x1 + 1;
    for (int i = 0; i < a.n; i++)
    {
        int l, r;
        if (!Extent(s, kAnswerPlain, 243, a.y0[i] + 8, a.y1[i] - 8, kAnswerPlain, l, r)) return false;
        a.lx0 = std::min(a.lx0, l);
        a.lx1 = std::max(a.lx1, r + 1);
        int t = a.y1[i] - 8, b = a.y0[i] + 8;
        for (int y = a.y0[i] + 8; y < a.y1[i] - 8; y++)
            for (int x = l; x <= r; x++)
                if (Px(s, x, y) != Px(s, kAnswerPlain, y)) { t = std::min(t, y); b = std::max(b, y + 1); break; }
        a.ly0[i] = t;
        a.ly1[i] = b;
    }
    return true;
}
inline void AddAnswers(Scene& sc, const Answers& a, float viewWidth)
{
    const int end = 10, corner = 7;
    const float word = (float)(a.lx1 - a.lx0), w = std::max(74.0f, word + 2 * end + 8), x = ViewR(viewWidth) - 4 - w, gap = 3;
    auto top = [&](int i) { return std::max(a.y0[i] + corner, a.ly0[i] - 2); };
    auto foot = [&](int i) { return std::min(a.y1[i] - corner, a.ly1[i] + 2); };
    float y = kBoxTop - 4;
    for (int i = 0; i < a.n; i++) y -= 2 * corner + foot(i) - top(i) + (i ? gap : 0);
    y = std::max(2.0f, y);
    for (int i = 0; i < a.n; i++)
    {
        const int rows[3][2] = { { a.y0[i], a.y0[i] + corner }, { top(i), foot(i) }, { a.y1[i] - corner, a.y1[i] } };
        for (const auto& r : rows)
        {
            // (A row more than each part's own, under the next: at a size between whole pixels they do not quite meet.)
            const int h = r[1] - r[0] + (&r != &rows[2]);
            auto add = [&](Element e) { e.drop = LAYER_BG2 | LAYER_BG3 | LAYER_BACKDROP; sc.items.push_back(e); };
            add(Across(Crop(1, kAnswerPlain, r[0], 1, h), x + end - 0.25f, y, w - 2 * end + 0.5f));
            add(At(Crop(1, a.x0, r[0], end, h), x, y));
            add(At(Crop(1, a.x1 - end, r[0], end, h), x + w - end, y));
            if (&r == &rows[1]) add(At(Crop(1, a.lx0, r[0], a.lx1 - a.lx0, h), x + (w - word) / 2, y));
            y += r[1] - r[0];
        }
        y += gap;
    }
}

// A menu of buttons in two columns (a Pokemon Center's PC): the same buttons in the same places at the DS's size, each
// only as wide as the longest words need, at the view's right edge above the message box. A row can have one button.
inline bool AddGrid(Scene& sc, const ScreenImage& s, float viewWidth)
{
    if (!s.pixels || !s.flags) return false;
    auto on = [&](int x, int y) { return !(LayerClass(s.flags[y * 256 + x]) & (LAYER_BG2 | LAYER_BG3 | LAYER_BACKDROP)); };
    struct Cell { int col, row, x0, x1, y0, y1; } cells[6];
    int n = 0, rows = 0, word = 0, high = 0, ends[3] = {}, tops[3] = {};
    int inset[2] = { 256, 256 };
    for (int col : { 0, 1 })
    {
        const int probe = col ? 232 : 24;
        int start = -1;
        for (int y = 0; y <= 192; y++)
        {
            const bool bar = y < 192 && on(probe, y);
            if (bar && start < 0) start = y;
            if (bar || start < 0) continue;
            if (y - start < 24 || y - start > 48) return false;
            const int mid = (start + y) / 2;
            int x0 = probe, x1 = probe;
            while (x0 > 0 && on(x0 - 1, mid)) x0--;
            while (x1 < 256 && on(x1, mid)) x1++;
            // Its own half of the screen, and that whole half.
            if (col ? x0 < 128 || x0 > 140 || x1 < 244 : x0 > 12 || x1 < 116 || x1 > 128) return false;
            int row = 0;
            while (row < rows && std::abs(tops[row] - start) > 2) row++;
            if (row == rows)
            {
                if (rows == 3 || (rows && start < ends[rows - 1])) return false;
                tops[rows] = start;
                ends[rows++] = y;
            }
            high = std::max(high, y - start);
            cells[n++] = { col, row, x0, x1, start, y };
            int l, r;
            if (Extent(s, x0 + 9, x1 - 9, start + 8, y - 8, x0 + 9, l, r))
            {
                inset[col] = std::min(inset[col], l - x0);
                word = std::max(word, r + 1 - x0);
            }
            start = -1;
        }
    }
    if (n < 2 || !word || cells[0].col == cells[n - 1].col) return false;
    const int end = 10, gap = 4, pad = std::max(end, std::min(inset[0], inset[1])), w = std::min(word + pad, 122);
    const float x = ViewR(viewWidth) - 4 - (2 * w + gap), top = kBoxTop - 4 - (rows * high + (rows - 1) * gap);
    if (top < 1) return false;
    for (int i = 0; i < n; i++)
    {
        const Cell& c = cells[i];
        const float cx = x + c.col * (w + gap), cy = top + c.row * (high + gap);
        auto add = [&](Element e) { e.drop = LAYER_BG2 | LAYER_BG3 | LAYER_BACKDROP; sc.items.push_back(e); };
        add(At(Crop(1, c.x0, c.y0, w - end + 1, c.y1 - c.y0), cx, cy)); // (a column more, under the next piece)
        add(At(Crop(1, c.x1 - end, c.y0, end, c.y1 - c.y0), cx + w - end, cy));
    }
    return true;
}

// The save: its card (the saved game's place, badges and time), the answers and the message over the world instead of
// the whole touch screen in its place.
inline bool SaveOverWorld(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    if (!screens || !screens[1].pixels || viewWidth < kMinWidth) return false;
    const ScreenImage& b = screens[1];
    auto orange = [&](int x, int y) {
        const uint32_t c = Px(b, x, y);
        const int r = c >> 16, g = (c >> 8) & 0xFF, bl = c & 0xFF;
        return r > 40 && g * 20 > r * 9 && g * 5 < r * 4 && bl * 20 < r * 11; // (however far it has faded in)
    };
    if (!orange(40, 20) || !orange(20, 60) || !orange(236, 20)) return false;
    sc.name = "save";
    sc.items = { FullScreen(0) };
    // (The game has a menu's empty strip, a background, across the foot of the world as this screen comes up and the
    // whole time it writes, when the layout is held as it was: always left out.)
    sc.items[0].drop = LAYER_BG3;
    WidenBox(sc, screens, 1, viewWidth);
    // The card: columns 44-211, rows 13-99. Its right edge is under the YES button: closed with a copy of its left one.
    const float x = ViewR(viewWidth) - 4 - 168, y = 5;
    Element card = At(Crop(1, 44, 13, 164, 87), x, y), edge = At(Crop(1, 44, 13, 4, 87), x + 164, y);
    edge.flipX = true;
    for (Element* e : { &card, &edge })
    {
        e->keys[0] = Px(b, 40, 20); // (the orange round its corners)
        e->keyTolerance = 24;
        e->keyRing = 3;
        sc.items.push_back(*e);
    }
    if (!orange(230, 86)) // (YES and NO are up)
    {
        for (int i : { 0, 1 })
        {
            const int by = 81 + 32 * i;
            Element e = At(Crop(1, 208, by, 47, 30), x + 168 - (i ? 47 : 97), y + 92);
            // (What is behind them at their corners.)
            e.keys[0] = Px(b, 208, by + 29);
            e.keys[1] = Px(b, 254, by + 29);
            e.keys[2] = Px(b, 208, by);
            e.keys[3] = Px(b, 254, by);
            e.keyTolerance = 20;
            e.keyRing = 3;
            sc.items.push_back(e);
        }
    }
    return true;
}

// The X menu's panel (columns 3-164, rows 0-187) at the DS's own size at the view's right edge, hanging from its top
// as it does on the touch screen, in its own frame.
constexpr int kPanelX = 3, kPanelW = 162, kPanelH = 188;
inline void MenuPanel(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    const float scale = std::min(1.0f, (viewWidth / 2 - 8.5f) / kPanelW); // (clear of the player in the middle)
    Element panel = At(Crop(1, kPanelX, 0, kPanelW, kPanelH), ViewR(viewWidth) - kPanelW * scale, 0, scale);
    if (screens && screens[1].pixels)
    {
        // (The touch screen's background outside the frame's rounded corners.)
        const ScreenImage& b = screens[1];
        panel.keys[0] = Px(b, kPanelX, kPanelH - 1);
        panel.keys[1] = Px(b, kPanelX + kPanelW - 1, kPanelH - 1);
        panel.keys[2] = Px(b, kPanelX + kPanelW + 2, kPanelH - 2);
        panel.keys[3] = Px(b, kPanelX + kPanelW + 2, kPanelH - 3);
        panel.keyRing = 3;
    }
    sc.items.push_back(panel);
}
// Where the Running Shoes button goes with the menu's panel: left of the panel's foot beside the wide view's, as a
// bar under the narrow one's. (In the view's units; bw: the bar's width in the button's pixels.)
struct ShoesPlace { float x, y, scale; int bw, bh; bool beside; };
constexpr int kShoesW = 74, kShoesH = 42;
inline ShoesPlace PlaceShoes(const Element& panel, int barH, float gap)
{
    if (panel.sw != kPanelW) return { panel.dx, panel.dy + panel.sh * panel.scale + gap, panel.scale, panel.sw, barH, false };
    // (Room under it for the line that names its key.)
    const float scale = panel.scale;
    return { panel.dx - 3 - kShoesW * scale, panel.dy + panel.sh * scale - kShoesH * scale - 11, scale, kShoesW, kShoesH, true };
}

// --- Menus ---
// The touch screen at the right edge at the DS's size, and the column left free beside it.
inline Element TouchAtRight(float viewWidth) { return At(FullScreen(1), ViewR(viewWidth) - 256, 0); }

// OPTIONS: beside them the top screen's own background and the sample of the text frame chosen.
inline Scene Options(const ScreenImage* screens, float viewWidth)
{
    Scene sc;
    sc.name = "options";
    const float L = ViewL(viewWidth), W = viewWidth - 256, up = 192.0f / 142;
    sc.items.push_back(Across(Crop(0, 0, 0, 1, 142), L, 0, W + 1, up));
    // (Enough of it for the frame's name, smaller where there is little room.)
    const float s = std::min({ 1.0f, std::max(0.78f, (W - 1) / 254), (W - 1) / 108 });
    const int all = 254, end = 12, w = std::min(all, (int)((W - 1) / s));
    const float x = L + (W - w * s) / 2, y = 96 - 46 * s / 2;
    const uint32_t behind = screens && screens[0].pixels ? Px(screens[0], 0, 146) : 0;
    auto add = [&](Element e) {
        e.keys[0] = behind;
        e.keyRing = 3;
        sc.items.push_back(e);
    };
    if (w == all) add(At(Crop(0, 1, 146, all, 46), x, y, s));
    else
    {
        add(At(Crop(0, 1, 146, w - end + 1, 46), x, y, s)); // (a column under the other piece: no seam)
        Element right = At(Crop(0, 1, 146, end, 46), x + (w - end) * s, y, s);
        right.flipX = true;
        add(right);
    }
    sc.items.push_back(TouchAtRight(viewWidth));
    return sc;
}

// The party: the touch screen's page at the DS's own size in the middle, all of it as the game draws it, and its plain
// edge colour on both sides. With a Pokemon picked, the item it holds, which the top screen says, is between the message
// and QUIT.
inline Scene Party(const ScreenImage* screens, float viewWidth)
{
    Scene sc;
    sc.name = "party";
    if (!screens || !screens[1].pixels)
    {
        sc.items.push_back(TouchAtRight(viewWidth));
        return sc;
    }
    // (The page's last row is that colour from end to end, under every message and beside every card chosen.)
    sc.items.push_back(FillRect(ViewL(viewWidth) - 1, -1, (int)std::ceil(viewWidth) + 3, 194, Px(screens[1], 0, 191)));
    Element page = FullScreen(1);
    page.crisp = true;
    sc.items.push_back(page);

    // (The panel is up from the foot of the top screen only while a Pokemon is picked, and one colour at column 244.)
    const ScreenImage& t = screens[0];
    const int plain = 244;
    if (!t.pixels || (t.flags && LayerClass(t.flags[150 * 256 + plain]) == LAYER_BG1)) return sc;
    // (Only where the page is bare, between the short message's end at column 141 and QUIT's button from 200 on; the
    // background is seen over the right cards, or between the left ones, too, and from row 173 the page has its frame's foot there.)
    const int x0 = 144, y0 = 154, w = 54, h = 34;
    const uint32_t bare = Px(screens[1], x0, y0);
    if (bare != Px(screens[1], 160, 3) && bare != Px(screens[1], 60, 98)) return sc;
    for (int y = y0; y < 173; y++)
        for (int x = x0; x < x0 + w; x++)
            if (Px(screens[1], x, y) != bare) return sc;
    const uint32_t panel = Px(t, plain, 185);
    // (Its colours are the panel's own, so it fades with the screen.)
    Element back = FillRect(x0, y0, w, h, panel);
    back.border = true;
    back.borderColor = (panel >> 1 & 0x7F7F7F) + (panel >> 2 & 0x3F3F3F);
    back.borderWidth = 8;
    back.borderRadius = 2;
    sc.items.push_back(back);
    // (ITEM over the item's name, a word drawn smaller only if it does not fit.)
    auto word = [&](int from, int to, int top, int foot, int ground, float cy) {
        int a, b;
        if (!Extent(t, from, to, top, foot, ground, a, b)) return;
        a = std::max(from, a - 1);
        b = std::min(to, b + 2);
        const float k = std::min(1.0f, (w - 4.0f) / (b - a));
        sc.items.push_back(At(Crop(0, a, top, b - a, foot - top), x0 + (w - (b - a) * k) / 2, cy - (foot - top) * k / 2, k));
    };
    word(135, 186, 152, 168, 134, y0 + 9);
    word(132, 240, 174, 190, plain, y0 + 24);
    return sc;
}

// The Bag: the description over the list as one page at the right, the trainer with the open bag beside it.
inline Scene Bag(float viewWidth)
{
    Scene sc;
    sc.name = "bag";
    const float k = 192.0f / 242, X = ViewR(viewWidth) - 256 * k, W = X - ViewL(viewWidth);
    constexpr int rows = 141; // (the picture's; row 141 is the white line under it)
    const float f = std::max(192.0f / rows, W / 256);
    const int w = std::min(256, (int)std::ceil(W / f)), h = std::min(rows, (int)std::ceil(192 / f));
    sc.items.push_back(Across(Crop(0, 128 - w / 2, (rows - h) / 2, w, h), ViewL(viewWidth), 0, W + 0.5f, f));
    sc.items.push_back(At(Crop(0, 0, 142, 256, 50), X, 0, k));
    sc.items.push_back(At(Crop(1, 0, 0, 256, 192), X, 50 * k, k));
    return sc;
}

// The Trainer Card's two pages side by side: the pattern of the Badge Case's background, 32 pixels square, goes on
// above and below them (rows 144-191 of it are bare).
inline void CardPattern(Scene& sc)
{
    if (sc.items.size() != 2) return;
    const float k = sc.items[0].scale, top = sc.items[0].dy, foot = top + 192 * k;
    std::vector<Element> more;
    for (const Element& page : sc.items)
    {
        for (float y = top - 32 * k; y > -32 * k && top > 0.5f; y -= 32 * k) more.push_back(At(Crop(0, 0, 160, 256, 32), page.dx, y, k));
        for (float y = foot; y < 192 && top > 0.5f; y += 32 * k) more.push_back(At(Crop(0, 0, 160, 256, 32), page.dx, y, k));
    }
    sc.items.insert(sc.items.begin(), more.begin(), more.end());
}

// The Pokegear and the Mart: the page, plain across at both sides, goes on to the view's edges.
inline void CaseToEdges(Scene& sc, float viewWidth)
{
    const float L = ViewL(viewWidth), R = ViewR(viewWidth);
    const std::vector<Element> pieces = sc.items;
    for (const Element& e : pieces)
    {
        const float x1 = e.dx + e.sw * e.scale;
        if (e.dx > L) sc.items.push_back(Across(Crop(e.screen, e.sx, e.sy, 1, e.sh), L, e.dy, e.dx - L + 0.5f, e.scale));
        if (x1 < R) sc.items.push_back(Across(Crop(e.screen, e.sx + e.sw - 1, e.sy, 1, e.sh), x1 - 0.5f, e.dy, R - x1 + 1, e.scale));
    }
}

// The touch screen with nothing to press on it in a battle or an evolution (a pale Poke Ball on two plain colours),
// however far it has faded in: told by where its colours are the same.
inline bool IdleBall(const ScreenImage& s)
{
    if (!s.pixels) return false;
    const uint32_t edge = Px(s, 10, 10), paper = Px(s, 20, 60);
    return edge != paper && Px(s, 245, 180) == edge && Px(s, 236, 60) == paper && Px(s, 20, 96) == paper &&
           Px(s, 236, 96) == paper && Px(s, 20, 150) == paper && Px(s, 236, 150) == paper && Px(s, 128, 60) != paper;
}

// An evolution: its picture's last column is outside the game's window (black, or the fade's grey), and drawn on to the
// view's edge it was a dark band there: it takes its neighbour's colours. Its message box from edge to edge.
inline bool Evolution(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    if (!screens || !screens[0].pixels || viewWidth < kMinWidth) return false;
    uint32_t* px = const_cast<uint32_t*>(screens[0].pixels);
    for (int y = 0; y < kBoxTop; y++) px[y * 256 + 255] = px[y * 256 + 254];
    return WidenBox(sc, screens, 0, viewWidth);
}

// The keyboard for names under its question, which is in the top screen's box: the keyboard's checked background, the same
// every two columns, goes on to the view's edges, and its top row's colour behind the question.
inline void Naming(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    if (!screens || !screens[0].pixels || !screens[1].pixels || viewWidth < kMinWidth) return;
    sc = Stack("naming", { Crop(0, 0, kBoxTop, 256, 48), Crop(1, 0, 0, 256, 192) }, false, viewWidth);
    // (Round the question's box the top screen is empty, black as a rule.)
    sc.items[0].keys[0] = Px(screens[0], 0, kBoxTop);
    sc.items[0].keyRing = 4;
    const Element page = sc.items[1];
    const float k = page.scale, step = 4 * k, L = ViewL(viewWidth);
    sc.items.insert(sc.items.begin(), FillRect(L - 1, -1, (int)std::ceil(viewWidth) + 3, (int)std::ceil(page.dy) + 2, Px(screens[1], 0, 0)));
    // (Four columns at a time, a little wider: no seam between two.)
    auto add = [&](int from, float x) {
        Element e = At(Crop(1, from, 0, 4, 192), x, page.dy, k);
        e.stretchX = 1.06f;
        sc.items.insert(sc.items.end() - 1, e);
    };
    for (float x = page.dx - step; x > L - step; x -= step) add(0, x);
    for (float x = page.dx + 256 * k; x < ViewR(viewWidth); x += step) add(252, x);
}

// "Pokedex registration completed": the Pokedex's page of a Pokemon just caught, on the battle's screen (told by its
// squared paper, white and grey under the red heading). Its lines go on across the view.
inline bool Registration(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    if (!screens || !screens[0].pixels || viewWidth < kMinWidth || sc.items.empty()) return false;
    const ScreenImage& s = screens[0];
    auto grey = [&](int x, int y) {
        const uint32_t c = Px(s, x, y);
        const int r = (c >> 16) & 0xFF, g = (c >> 8) & 0xFF, b = c & 0xFF;
        return std::max({ r, g, b }) - std::min({ r, g, b }) < 12;
    };
    for (int x : { 0, 255 })
        for (int y = 20; y < 188; y += 12)
            if (!grey(x, y)) return false;
    for (int x : { 0, 255 }) // (red, or orange as it flashes)
        if (((Px(s, x, 5) >> 16) & 0xFF) < 16 || ((Px(s, x, 5) >> 16) & 0xFF) < 2 * (Px(s, x, 5) & 0xFF)) return false;
    sc.edgeFill = false;
    CaseToEdges(sc, viewWidth);
    return true;
}

// The PC's boxes: the heading across the view, the box's page at the right under it and the chosen Pokemon's card
// beside it, its moves over the card from the page's side as they come over it on the DS.
inline Scene Box(const ScreenImage* screens, float viewWidth)
{
    Scene sc;
    sc.name = "pc-box";
    const float L = ViewL(viewWidth), R = ViewR(viewWidth);
    const int headY = 2, headH = 28, cardW = 217, cardY = 36, cardH = 153;
    const float k = std::min(viewWidth / (256 + 0.7f * cardW), 192.0f / (192 + headH + 3)), X = R - 256 * k, Y = 192 - 192 * k;
    // Their background, plain between stripes at both sides, over the whole view.
    const uint32_t plain = screens && screens[0].pixels ? Px(screens[0], 128, 33) : 0;
    sc.items.push_back(FillRect(L - 1, -1, (int)std::ceil(viewWidth) + 3, 194, plain));
    // (From beside the card, rows 38-97, where nothing ever is: one under another, and mirrored at the left.)
    for (float y = 0; y < 192; y += 59 * k)
    {
        Element stripes = At(Crop(0, 222, 38, 34, 60), R - 34 * k, y, k);
        sc.items.push_back(stripes);
        stripes.dx = L;
        stripes.flipX = true;
        sc.items.push_back(stripes);
    }
    if (screens && screens[1].pixels)
    {
        // (The box's screen has stripes of its own at the right, brighter ones: they go on above it, from its row 8.)
        const ScreenImage& t = screens[1];
        bool bare = true;
        for (int x = 222; x < 256; x++) bare = bare && Px(t, x, 8) == Px(t, x, 15);
        for (float y = Y + 7 * k - 8 * k; bare && y > -8 * k; y -= 8 * k) sc.items.push_back(At(Crop(1, 222, 8, 34, 8), R - 34 * k, y, k));
    }
    const float hy = (Y - headH * k) / 2;
    sc.items.push_back(At(Crop(0, 0, headY, 200, headH), L, hy, k));
    sc.items.push_back(Across(Crop(0, 200, headY, 1, headH), L + 200 * k - 0.5f, hy, viewWidth - 216 * k + 1, k));
    sc.items.push_back(At(Crop(0, 240, headY, 16, headH), R - 16 * k, hy, k));
    sc.items.push_back(At(Crop(1, 0, 7, 256, 185), X, Y + 7 * k, k));
    if (screens && screens[1].pixels)
    {
        // (And stripes at its left edge, under the box, in the middle of this view: the plain colour there.)
        const ScreenImage& t = screens[1];
        bool bare = Px(t, 60, 184) == plain;
        for (int x = 40; x < 190; x += 5) bare = bare && Px(t, x, 180) == plain && Px(t, x, 185) == plain && Px(t, x, 190) == Px(t, 2, 180);
        if (bare)
        {
            int top = 180, end = 190;
            while (top > 160 && Px(t, 2, top - 1) == Px(t, 2, 180) && Px(t, 60, top - 1) == plain) top--;
            while (end < 256 && Px(t, end, 190) == Px(t, 2, 180)) end++;
            Element under = FillRect(X, Y + top * k, end, 193 - top, plain);
            under.scale = k;
            sc.items.push_back(under);
        }
    }
    // (Over the row of all the boxes, as one is chosen to move a Pokemon to, is that box's name.)
    Element name = At(Crop(1, 0, 0, 256, 7), X, Y, k);
    name.drop = (uint8_t)(0x7F & ~LAYER_OBJ);
    sc.items.push_back(name);
    // (No card while no Pokemon is under the hand: that background alone.)
    if (!screens || !screens[0].pixels || Px(screens[0], 3, 110) == Px(screens[0], 128, 33)) return sc;
    const float c = std::min((X - L - 2) / cardW, k), y = Y + 16 * k;
    // What an item does, over the card's foot from the screen's foot up: wider than the card, so made a little smaller to
    // end at the box. Its name's tab (columns 2-109) is 17 rows above the rest.
    const int tab = 17;
    int top = 192;
    if (screens[0].flags)
        while (top > 110 && LayerClass(screens[0].flags[(top - 1) * 256 + 50]) == LAYER_BG2) top--;
    if (top < 192)
    {
        const float s = std::min((X - L) / 256, c), iy = y + (top - cardY) * c;
        // (Beside the tab the card goes on: its plain colour as far as the tab is smaller here, then itself.)
        sc.items.push_back(At(Crop(0, 0, cardY, cardW, std::min(cardH, top - cardY)), L, y, c));
        const int beside = std::min(tab, cardY + cardH - top);
        if (beside > 0)
        {
            Element gap = FillRect(L, iy - 0.25f, 113, beside + 1, Px(screens[0], 205, 100));
            gap.scale = c;
            sc.items.push_back(gap);
            sc.items.push_back(At(Crop(0, 112, top, cardW - 112, beside), L + 112 * c, iy, c));
        }
        Element item = At(Crop(0, 0, top, 112, std::min(tab, 192 - top)), L, iy, s);
        item.drop = (uint8_t)(0x7F & ~LAYER_BG2);
        sc.items.push_back(item);
        if (top + tab < 192)
        {
            item = At(Crop(0, 0, top + tab, 256, 192 - top - tab), L, iy + tab * s, s);
            item.drop = (uint8_t)(0x7F & ~(LAYER_BG2 | LAYER_OBJ));
            sc.items.push_back(item);
            // (Its foot, which is the screen's own on the DS: closed with its frame's colour.)
            Element foot = FillRect(L + 2 * s, iy + (192 - top) * s - 0.25f, 252, 2, Px(screens[0], 2, 165));
            foot.scale = s;
            sc.items.push_back(foot);
        }
        return sc;
    }
    sc.items.push_back(At(Crop(0, 0, cardY, cardW, cardH), L, y, c));
    if (!screens[0].flags) return sc;
    // The moves (rows 99-172, a background of their own, from column 162 on once they are out).
    int x0 = 256;
    while (x0 > 120 && LayerClass(screens[0].flags[130 * 256 + x0 - 1]) == LAYER_BG2) x0--;
    if (x0 == 256) return sc;
    const float m = c * 1.15f;
    Element moves = At(Crop(0, x0, 99, 256 - x0, 74), X - (256 - x0) * m, y + (99 - cardY) * c, m);
    moves.drop = (uint8_t)(0x7F & ~LAYER_BG2);
    sc.items.push_back(moves);
    return sc;
}

// The choice of the first Pokemon: the stage it stands on goes on level from the picture's last column to the right
// edge, under the tray of Poke Balls, and the professor's words go across the view.
inline void StarterTable(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    const float R = ViewR(viewWidth);
    const float x = sc.items[0].dx + 256;
    // (Round his words' box: the picture's first column, left of it.)
    sc.items.push_back(Across(Crop(0, 0, 144, 1, 48), x, 144, R - x + 1));
    sc.items.push_back(Across(Crop(0, 255, 0, 1, 144), x, 0, R - x + 1));
    WidenBox(sc, screens, 0, viewWidth);
}

// --- Battle ---
// The Bag, the party and the like in a battle: the touch screen's page at the right above the message box, the battle
// still beside it.
inline Scene BattlePage(const ScreenImage* screens, float viewWidth, bool pageUp)
{
    Scene sc;
    sc.name = "battle-submenu";
    sc.edgeFill = true;
    sc.items = { FullScreen(0) };
    WidenBox(sc, screens, 0, viewWidth);
    if (!pageUp) return sc;
    const float k = 0.75f;
    Element page = At(Crop(1, 0, 0, 256, 192), ViewR(viewWidth) - 256 * k, 0, k);
    page.border = true;
    page.borderColor = 0x383838;
    page.borderWidth = 10;
    sc.items.push_back(page);
    return sc;
}

// The band under the battle (rows 144-191 of the view): the touch screen's own background there, whatever its colours are
// in that place and at that hour (a plain column of it, drawn as wide as the view), and an edge over it as the gauges
// and the buttons have, dark over white.
constexpr uint32_t kBandEdge[2] = { 0x414141, 0xFBFBFB };
constexpr float kPad = 3, kGap = 3, kBtnY = kBoxTop + 3, kBtnH = 43; // (its buttons: from its ends, between two, their rows)
// (A size between whole pixels: a rectangle of whole ones, scaled.)
inline void Fill(Scene& sc, float x, float y, float w, float h, uint32_t colour)
{
    if (w <= 0 || h <= 0) return;
    Element e = FillRect(x, y, 1000, std::max(1, (int)std::lround(1000 * h / w)), colour);
    e.scale = w / 1000;
    sc.items.push_back(e);
}
inline void BattleBand(Scene& sc, const ScreenImage& t, float viewWidth)
{
    sc.edgeFillFoot = kBoxTop;
    const float L = ViewL(viewWidth) - 0.5f, w = viewWidth + 1;
    sc.items.push_back(Across(Crop(1, 0, kBoxTop, 1, 48), L, kBoxTop, w));
    Fill(sc, L, kBoxTop - 1, w, 1, kBandEdge[0]);
    Fill(sc, L, kBoxTop, w, 1, kBandEdge[1]);
}

inline uint32_t Mix(uint32_t a, uint32_t b, float t)
{
    uint32_t out = 0;
    for (int k : { 16, 8, 0 }) out |= (uint32_t)std::lround(((a >> k) & 0xFF) * (1 - t) + ((b >> k) & 0xFF) * t) << k;
    return out;
}

// The battle's buttons are all drawn alike on the touch screen, pixel for pixel: two pixels of dark rim, a white line, a
// line of the button's darker colour and its face, the corners rounded in steps with a soft pixel at each. Drawn here
// as there, at the DS's size, from plain rectangles inside one another (each of a colour's: so far in from the sides and
// from the top and foot), so that a button can have any width and the game's cursor over a corner is no matter.
struct Inset { int8_t x, y; };
constexpr Inset kRim[5] = { { 5, 0 }, { 3, 1 }, { 2, 2 }, { 1, 3 }, { 0, 5 } }, kSoft[4] = { { 6, 2 }, { 4, 3 }, { 3, 4 }, { 2, 6 } },
                kWhite[5] = { { 7, 2 }, { 5, 3 }, { 4, 4 }, { 3, 5 }, { 2, 7 } }, kLine[4] = { { 7, 3 }, { 5, 4 }, { 4, 5 }, { 3, 7 } },
                kFace[3] = { { 7, 4 }, { 5, 5 }, { 4, 7 } };
template <int N>
inline void Nest(Scene& sc, const Inset (&in)[N], float x, float y, float w, float h, uint32_t colour)
{
    for (const Inset& i : in) Fill(sc, x + i.x, y + i.y, w - 2 * i.x, h - 2 * i.y, colour);
}
// Its outline, in the colours it has now (a press lightens them, a fade darkens them): read in `col`, a column of the
// button with nothing on it, from its top row on the touch screen, `sy`.
inline void Frame(Scene& sc, const ScreenImage& t, int col, int sy, float x, float y, float w, float h)
{
    const uint32_t rim = Px(t, col, sy + 1), white = Px(t, col, sy + 2);
    Nest(sc, kRim, x, y, w, h, rim);
    Nest(sc, kSoft, x, y, w, h, Mix(rim, white, 0.39f));
    Nest(sc, kWhite, x, y, w, h, white);
    Nest(sc, kLine, x, y, w, h, Px(t, col, sy + 3));
}
// Rows from..to (from its top, exclusive) of the face inside that outline, in one colour.
inline void Face(Scene& sc, float x, float y, float w, float h, float from, float to, uint32_t colour)
{
    for (const Inset& i : kFace)
    {
        const float a = std::max(from, (float)i.y), z = std::min(to, h - i.y);
        Fill(sc, x + i.x, y + a, w - 2 * i.x, z - a, colour);
    }
}
// The colours of a button's face from top to bottom: the light half, two steps of shading, the dark half.
struct Shades { uint32_t c[4]; int n; };
inline Shades ShadesOf(const ScreenImage& t, int col, int y0, int y1)
{
    Shades s = { {}, 0 };
    for (int y = y0; y < std::min(192, y1); y++)
    {
        const uint32_t c = Px(t, col, y);
        if (s.n && s.c[s.n - 1] == c) continue;
        if (s.n < 4) s.n++;
        s.c[s.n - 1] = c;
    }
    return s;
}
inline void Shade(Scene& sc, float x, float y, float w, float h, int split, const Shades& s)
{
    Face(sc, x, y, w, h, 0, h, s.c[s.n - 1]);
    if (s.n > 1) Face(sc, x, y, w, h, 0, (float)split, s.c[0]);
    for (int i = 1; i + 1 < s.n; i++) Face(sc, x, y, w, h, split + 2.0f * (i - 1), split + 2.0f * i, s.c[i]);
}
// The game's cursor: red corners with a white line round them.
inline void Cursor(Scene& sc, float x, float y, float w, float h, float out = 1.5f, float arm = 8, float thick = 3)
{
    for (const uint32_t colour : { 0xFBFBFBu, 0xFB0000u })
        for (int right : { 0, 1 })
            for (int foot : { 0, 1 })
            {
                const float more = colour == 0xFB0000 ? 0 : 0.9f, a = arm + more, k = thick + more;
                const float cx = right ? x + w + out : x - out, cy = foot ? y + h + out : y - out;
                Fill(sc, right ? cx - a : cx, foot ? cy - k : cy, a, k, colour);
                Fill(sc, right ? cx - k : cx, foot ? cy - a : cy, k, a, colour);
            }
}
// (Not drawn: a touch anywhere on a button drawn at (x, y) is a touch on the game's.)
inline void Touch(Scene& sc, int sx, int sy, int sw, int sh, float x, float y, float w, float h)
{
    sc.items.push_back(Across(Crop(1, sx, sy, sw, sh), x, y, w, h / sh));
    sc.items.back().alpha = 0;
}

// FIGHT, BAG, POKeMON or RUN: its top row on the touch screen, its face there, a plain column of it, the columns its
// label is within and the row its word stands on.
struct CommandAt { int top, sx, sy, sw, sh, plain, x0, x1, base; };
constexpr CommandAt kCommands[4] = { { 40, 30, 45, 196, 79, 40, 41, 216, 88 }, { 145, 7, 149, 66, 39, 11, 13, 69, 174 },
                                     { 145, 183, 149, 66, 39, 187, 189, 246, 173 }, { 153, 95, 157, 66, 34, 99, 101, 156, 181 } };
inline void Command(Scene& sc, const ScreenImage& t, const CommandAt& c, float x, float w)
{
    const int split = 23, base = 28; // (the row its word stands on, as the last one)
    const Shades s = ShadesOf(t, c.plain, c.sy, c.sy + c.sh);
    Frame(sc, t, c.plain, c.top, x, kBtnY, w, kBtnH);
    Shade(sc, x, kBtnY, w, kBtnH, split, s);
    // (From row base - 19, or higher where FIGHT's icon is taller: Mega Ampharos's was cut flat.)
    int x0, x1, first = c.base - 19;
    while (c.base - first < base - 4 && Extent(t, c.x0, c.x1, first - 1, first, c.plain, x0, x1)) first--;
    if (Extent(t, c.x0, c.x1, first, c.base + 2, c.plain, x0, x1))
    {
        const float ww = std::min((float)(x1 + 1 - x0), w - 10);
        Element word = Across(Crop(1, x0, first, x1 + 1 - x0, c.base + 2 - first), x + (w - ww) / 2, kBtnY + base - (c.base - first), ww);
        word.crisp = ww >= x1 + 1 - x0;
        for (int i = 0; i < s.n; i++) word.keys[i] = s.c[i];
        sc.items.push_back(word);
    }
    Touch(sc, c.sx, c.sy, c.sw, c.sh, x, kBtnY, w, kBtnH);
}

// One of the four moves (its button's top left corner on the touch screen: sx, sy), a card of the type's colour as there:
// the name on its white half and the type and PP under it, smaller where they do not fit side by side.
// (The game writes on each of the four a little higher or lower: kMoveUp.)
constexpr int kMoveX[4] = { 1, 129, 1, 129 }, kMoveY[4] = { 25, 25, 89, 89 }, kMoveUp[4] = { 0, 1, 1, 2 };
inline void MoveCard(Scene& sc, const ScreenImage& t, int slot, float x, float w)
{
    const float y = kBtnY, h = kBtnH;
    const int sx = kMoveX[slot], sy = kMoveY[slot], plain = sx + 13;
    // (A pressed button's words jump up two pixels, then one: they are found by the type's sign, whose top edge is a line.)
    int up = kMoveUp[slot];
    for (int u = 0; u <= 4; u++)
    {
        bool line = true;
        for (int c = sx + 18; c < sx + 44 && line; c++) line = Px(t, c, sy + 29 - u) != Px(t, plain, sy + 29 - u);
        if (line) up = u;
    }
    const int at = sy - up;
    const float lift = (float)(up - kMoveUp[slot]);
    auto px = [&](int dx, int dy) { return Px(t, sx + dx, sy + dy); };
    Frame(sc, t, plain, sy, x, y, w, h);
    const int split = 20; // (where the card's darker half begins)
    Shade(sc, x, y, w, h, split, ShadesOf(t, sx + 6, sy + 14, sy + 41));
    int x0, x1;
    if (Extent(t, plain, sx + 113, at + 15, at + 28, plain, x0, x1)) // (an empty place is that plate alone)
    {
        // The card in it, a bright line round it. (Its sides are as wide as there where the name has room.)
        const float strip = std::clamp((w - 10 - 88) / 2, 2.0f, 6.0f), bx = x + 5 + strip, bw = w - 10 - 2 * strip, by = y + 6, bh = h - 12;
        const uint32_t light = px(13, 12), shadeA = px(13, 26), foot = px(13, 43);
        Fill(sc, bx - 1, by - 1, bw + 2, bh + 2, px(64, 5));
        Fill(sc, bx - 1, y + h - 6, bw + 2, 1, px(64, 48));
        Fill(sc, bx, by, bw, bh, foot);
        Fill(sc, bx, by, bw, split - 6.0f, light);
        Fill(sc, bx, y + split, bw, 2, shadeA);
        // (The letters: their capitals are rows 15-25, the longest below the line to 27.)
        const float nw = std::min(x1 + 1.0f - x0, bw - 2);
        Element name = Across(Crop(1, x0, at + 15, x1 + 1 - x0, 13), x + (w - nw) / 2, y + 8 - lift, nw);
        name.crisp = nw >= x1 + 1 - x0;
        name.drop = LAYER_BG2;
        name.keys[0] = light;
        name.keys[1] = shadeA;
        name.keys[2] = foot;
        sc.items.push_back(name);
        // (The type's sign ends at the first gap of four columns or more.)
        int t0, p1;
        if (Extent(t, plain, sx + 113, at + 29, at + 43, plain, t0, p1))
        {
            int t1 = t0, p0 = p1 + 1;
            for (int c = t0, empty = 0; c <= p1; c++)
            {
                int l, r;
                const bool some = Extent(t, c, c + 1, at + 29, at + 43, plain, l, r);
                if (some && empty >= 4) { p0 = c; break; }
                empty = some ? 0 : empty + 1;
                if (some) t1 = c;
            }
            t1++;
            p1++;
            const float wide = (float)(t1 - t0 + p1 - p0), k = std::min(1.0f, (bw - 6) / wide), spare = bw - wide * k, in = std::min(spare / 3, 6.0f);
            const float ly = y + split + 2 + (h - 6 - split - 2 - 14 * k) / 2 - lift * k;
            auto part = [&](int l, int r, float px0) {
                if (r <= l) return;
                Element e = At(Crop(1, l, at + 29, r - l, 14), px0, ly, k);
                e.crisp = k == 1;
                e.drop = LAYER_BG2;
                e.keys[0] = foot;
                e.keys[1] = px(13, 30);
                e.keys[2] = px(13, 29);
                e.keys[3] = shadeA;
                sc.items.push_back(e);
            };
            part(t0, t1, bx + in);
            part(p0, p1, bx + bw - in - (p1 - p0) * k);
        }
    }
    Touch(sc, sx + 4, sy + 4, 118, 46, x, y, w, h);
}

// A button of the battle's touch screen (its box there: sx, sy, sw, sh; its word in rows ly to ly + 14) made as small as
// the band's two rows: its outline half as thick, the face and the word at the DS's own size.
struct SmallButton { int sx, sy, sw, sh, ly; int iconY = 0, iconH = 0; };
inline bool WordOf(const ScreenImage& t, const SmallButton& b, int y0, int h, int& x0, int& x1)
{
    return Extent(t, b.sx + 14, b.sx + b.sw - 14, y0, y0 + h, b.sx + 12, x0, x1);
}
constexpr int kWordH = 14;
inline void AddButton(Scene& sc, const ScreenImage& t, const SmallButton& b, float x, float y, float w, float h)
{
    const int col = b.sx + 12;
    auto face = [&](int row) { return Px(t, col, row); };
    const bool tall = h >= 30;
    const uint32_t rim = Px(t, col, b.sy + 1), white = Px(t, col, b.sy + 2);
    int split = 0; // (rows of the word above where the button changes)
    while (split < kWordH && face(b.ly + split) == face(b.ly)) split++;
    const float wy = std::floor(y + (h - kWordH) / 2 + 0.5f);
    const Shades s = ShadesOf(t, col, b.sy + 4, b.sy + b.sh - 5);
    if (tall)
    {
        Frame(sc, t, col, b.sy, x, y, w, h);
        Shade(sc, x, y, w, h, (int)(wy - y) + split, s);
    }
    else
    {
        static constexpr Inset kThinRim[3] = { { 2, 0 }, { 1, 1 }, { 0, 2 } }, kThinWhite[3] = { { 3, 1 }, { 2, 2 }, { 1, 3 } }, kThinFace[2] = { { 3, 2 }, { 2, 3 } };
        Nest(sc, kThinRim, x, y, w, h, rim);
        Nest(sc, kThinWhite, x, y, w, h, white);
        Nest(sc, kThinFace, x, y, w, h, s.c[s.n - 1]);
        const float half = wy - y + split;
        if (s.n > 1)
            for (const Inset& i : kThinFace) Fill(sc, x + i.x, y + i.y, w - 2 * i.x, half - i.y, s.c[0]);
        for (int i = 1; i + 1 < s.n; i++) Fill(sc, x + 2, y + half + i - 1, w - 4, 1, s.c[i]);
    }
    const float in = tall ? 5 : 3;
    int a, z;
    float left = x + in, room = w - 2 * in;
    if (b.iconH && WordOf(t, b, b.iconY, b.iconH, a, z))
    {
        // (What there is of it stays inside the outline: nearly as tall as the button, its feet stood on the edge.)
        int i0 = -1, i1 = 0, l, r;
        for (int row = 0; row < b.iconH; row++)
            if (WordOf(t, b, b.iconY + row, 1, l, r)) { if (i0 < 0) i0 = row; i1 = row + 1; }
        const float inset = 2, most = h - 2 * inset, k = std::min(1.0f, most / (i1 - i0));
        const float iconY = std::clamp(y + (h - b.iconH * k) / 2, y + inset - i0 * k, y + h - inset - i1 * k);
        Element icon = At(Crop(1, a, b.iconY, z + 1 - a, b.iconH), left + 1, iconY, k);
        icon.keys[0] = face(b.iconY + b.iconH / 2);
        icon.keyTolerance = 6;
        sc.items.push_back(icon);
        left += z + 2 - a;
        room -= z + 2 - a;
    }
    if (WordOf(t, b, b.ly, kWordH, a, z))
    {
        const float ww = std::min((float)(z + 1 - a), room);
        Element word = Across(Crop(1, a, b.ly, z + 1 - a, kWordH), std::floor(left + (room - ww) / 2), wy, ww);
        word.crisp = ww >= z + 1 - a;
        for (int i = 0; i < s.n; i++) word.keys[i] = s.c[i];
        sc.items.push_back(word);
    }
    Touch(sc, b.sx, b.sy, b.sw, b.sh, x, y, w, h);
    // The game's cursor, red corners, round the button it is on.
    int red = 0;
    for (int py = std::max(0, b.sy - 3); py < b.sy + 6; py++)
        for (int px = std::max(0, b.sx - 4); px < b.sx + 10; px++)
        {
            const uint32_t c = Px(t, px, py);
            red += (c >> 16) > 220 && ((c >> 8) & 0xFF) < 40 && (c & 0xFF) < 40;
        }
    if (red < 10) return;
    if (tall) Cursor(sc, x, y, w, h);
    else Cursor(sc, x, y, w, h, 1, 5, 2);
}

// The opponent's party in a trainer battle: the six small places (balls, grey dots for the empty ones) at the right end
// of the touch screen's top row, twelve pixels apart, under the opponent's HP box or boxes. A wild battle has none.
inline bool FoeParty(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    const ScreenImage &top = screens[0], &t = screens[1];
    if (!top.flags || !t.flags) return false;
    auto sprite = [](const ScreenImage& s, int x, int y) { return LayerClass(s.flags[y * 256 + x]) == LAYER_OBJ; };
    const int x0 = 182, y0 = 3, w = 70, h = 12;
    for (int i = 0; i < 6; i++)
        if (!sprite(t, 187 + 12 * i, 9)) return false;
    for (int y = 0; y < y0 + h + 2; y++) // (nothing else there: another panel's sprites, or these on their way in)
        for (int x = x0 - 6; x < 256; x++)
            if (sprite(t, x, y) && (x < x0 || x >= x0 + w || y < y0 || y >= y0 + h)) return false;
    int foot = -1;
    for (int y = 20; y < 84; y++)
    {
        int n = 0;
        for (int x = 4; x < 60; x++) n += sprite(top, x, y);
        if (n >= 40) foot = y;
    }
    if (foot < 0) return false;
    Element e = At(Crop(1, x0, y0, w, h), ViewL(viewWidth) + 40, foot + 2.0f);
    e.drop = LAYER_BG0 | LAYER_BG1 | LAYER_BG2 | LAYER_BG3 | LAYER_BACKDROP;
    e.crisp = true;
    sc.items.push_back(e);
    return true;
}

// The targets of a move in a double battle, in the band under the battle as the moves are: the four Pokémon as they
// stand on the touch screen, two over two, and CANCEL beside them.
inline void Targets(Scene& sc, const ScreenImage* screens, float viewWidth)
{
    sc.name = "battle-targets";
    const ScreenImage& t = screens[1];
    BattleBand(sc, t, viewWidth);
    const float cancel = 62, L = ViewL(viewWidth) + kPad, h = (kBtnH - kGap) / 2, w = (viewWidth - 2 * kPad - 2 * kGap - cancel) / 2;
    const SmallButton at[4] = { { 2, 9, 117, 69, 25, 48, 22 }, { 138, 9, 117, 69, 25, 48, 22 },
                                { 2, 89, 117, 54, 109 }, { 138, 89, 117, 54, 109 } };
    for (int i = 0; i < 4; i++) AddButton(sc, t, at[i], L + (i & 1) * (w + kGap), kBtnY + (i >> 1) * (h + kGap), w, h);
    AddButton(sc, t, { 11, 153, 235, 39, 168 }, L + 2 * (w + kGap), kBtnY, cancel, kBtnH);
}

// The d-pad with the commands in one row (FIGHT 0, BAG 1, RUN 3, POKeMON 2) and with the moves in one row: where it
// goes from `sel` for left 0, right 1, up 2, down 3. The Mega Evolution button (4) is right of the last move; up or
// down reaches it from any move at once, and goes back to that move (`from`).
inline bool RowLayout(bool platinum, float viewWidth) { return !platinum && viewWidth >= kMinWidth; }
template <typename F>
inline int RowMove(bool commands, int sel, int dir, F usable, int from = 0)
{
    if (commands)
    {
        static const int8_t to[4][4] = { { 0, 1, 0, 1 }, { 0, 3, 0, 1 }, { 3, 2, 0, 2 }, { 1, 2, 0, 3 } };
        const int t = to[sel & 3][dir & 3];
        return usable(t) ? t : sel;
    }
    if (dir > 1)
    {
        const int t = sel == 4 ? from : 4;
        return usable(t) ? t : sel;
    }
    for (int t = sel + (dir ? 1 : -1); t >= 0 && t <= 4; t += dir ? 1 : -1)
        if (usable(t)) return t;
    return sel;
}
} // namespace HgssWide
