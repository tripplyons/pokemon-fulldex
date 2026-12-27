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

// --- Pages drawn wider ---
// Many of the DS games' pages have a place where every row is one colour for a few columns: between a list's names and its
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

// The party: the touch screen's page from edge to edge, both columns of cards wider, and the message under them, whose
// box is one of three: a short one with CANCEL beside it, one across the page, and, with a Pokemon picked, a short one
// with QUIT, all their pieces at the DS's own size. The room between that one and QUIT has the item the Pokemon holds,
// which the top screen says.
inline Scene Party(const ScreenImage* screens, float viewWidth)
{
    Scene sc;
    sc.name = "party";
    if (!screens || !screens[1].pixels)
    {
        sc.items.push_back(TouchAtRight(viewWidth));
        return sc;
    }
    const ScreenImage& s = screens[1];
    const float L = ViewL(viewWidth), more = viewWidth - 256;
    const Cut left = { 121, 118, 122, 0.5f }, right = { 249, 246, 250, 0.5f };
    // (The taller boxes' outline is on row 145, where the short one has the page's plain background still; the one across
    // the page is alike at its two ends, whatever the frame.)
    bool tall = true, across = true;
    for (int x = 20; x <= 100; x += 20) tall &= Px(s, x, 145) != Px(s, x, 144);
    for (int y = 145; y < 151; y++) across &= Px(s, 100, y) == Px(s, 180, y);
    across &= tall;
    const int top = tall ? 145 : 152; // (the last card ends at row 151)
    // (Under it all, the page stretched: its pieces can end part of a pixel short of the view's right edge or foot.)
    sc.items.push_back(Across(FullScreen(1), L - 0.5f, 0, viewWidth + 1));
    const Band cards = { 0, top, 2, { left, right } };
    Open(sc, screens, 1, viewWidth, &cards, 1);

    // The box is opened right of its words, by eight columns of it as often as they fit (a frame may have a pattern).
    int at = across ? 236 : tall ? 121 : 177;
    const int lo = at - 60, end = tall && !across ? 142 : 256;
    auto bare = [&](int c) {
        for (int y = tall ? 150 : 166; y < 185; y++)
            for (int x = c - 8; x < c; x++) if (Px(s, x, y) != Px(s, c, y)) return false;
        return true;
    };
    for (int c = at; c > lo; c--)
        if (bare(c)) { at = c; break; }
    const float wide = end == 256 ? more : more / 2;
    auto put = [&](int x0, int x1, float x) { sc.items.push_back(At(Crop(1, x0, top, x1 - x0, 192 - top), x, top)); };
    put(0, at + 1, L);
    for (float x = 0; x < wide; x += 8)
        put(at - 8, at - 7 + std::min(8, (int)std::ceil(wide - x)), L + at + x); // (a column over the one before: no seam)
    put(at + 1, end, L + at + 1 + wide);
    if (end == 256) return sc;

    // Right of it the foot of the last card, and under that the background as far as QUIT.
    const float x = L + end + wide;
    const int foot = 152, quit = 201;
    auto piece = [&](int x0, int x1, int y0, int y1, float dx) { sc.items.push_back(At(Crop(1, x0, y0, x1 - x0, y1 - y0), dx, y0)); };
    sc.items.push_back(Across(Crop(1, right.at, top, 1, foot - top), x + right.at - end - 0.5f, top, wide + 1));
    piece(end, right.at, top, foot, x);
    piece(right.at, 256, top, foot, L + right.at + more);
    sc.items.push_back(Across(Crop(1, 172, foot, 1, 192 - foot), x, foot, quit - end + wide + 0.5f));
    piece(quit, 256, foot, 192, L + quit + more);

    // (The panel is up from the foot of the top screen only while a Pokemon is picked, and one colour at column 244.)
    const ScreenImage& t = screens[0];
    const int plain = 244;
    if (!t.pixels || (t.flags && LayerClass(t.flags[150 * 256 + plain]) == LAYER_BG1)) return sc;
    const float room = quit - end + wide, w = std::min(room - 6, 112.0f), cx = x + (room - w) / 2, cy = 154;
    const uint32_t panel = Px(t, plain, 185);
    // (Its colours are the panel's own, so it fades with the screen.)
    Element back = FillRect(cx, cy, 100, 36, panel);
    back.stretchX = w / 100;
    back.border = true;
    back.borderColor = (panel >> 1 & 0x7F7F7F) + (panel >> 2 & 0x3F3F3F);
    back.borderWidth = 8;
    back.borderRadius = 2;
    sc.items.push_back(back);
    // (ITEM over the item's name, a word drawn narrower only if it does not fit.)
    auto word = [&](int x0, int x1, int y0, int y1, int ground, float dy) {
        int a, b;
        if (!Extent(t, x0, x1, y0, y1, ground, a, b)) return;
        a = std::max(x0, a - 1);
        b = std::min(x1, b + 2);
        sc.items.push_back(Across(Crop(0, a, y0, b - a, y1 - y0), cx + 5, cy + dy, std::min((float)(b - a), w - 8)));
    };
    word(135, 186, 152, 168, 134, 2);
    word(132, 240, 174, 190, plain, 18);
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

// The keyboard for names: its checked background, the same every two columns, goes on to the view's edges.
inline void NamingToEdges(Scene& sc, float viewWidth)
{
    if (viewWidth < kMinWidth || sc.items.size() != 1) return;
    const Element page = sc.items[0];
    const int w = 4, screen = page.screen;
    const float x1 = page.dx + 256;
    for (float x = page.dx - w; x > ViewL(viewWidth) - w; x -= w) sc.items.push_back(At(Crop(screen, 0, 0, w, 192), x, page.dy));
    for (float x = x1; x < ViewR(viewWidth); x += w) sc.items.push_back(At(Crop(screen, 256 - w, 0, w, 192), x, page.dy));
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

// The band under the battle (rows 144-191 of the view): white behind its buttons in every place, as Diamond and Pearl's
// touch screen is (this one's own colours are green, blue or brown by place). Between it and the battle an edge as the
// gauges have, dark over grey, going over into the white.
constexpr uint32_t kBandWhite = 0xFBFBFB, kBandEdge[3] = { 0x383838, 0xA8A8A8, 0xE0E0E0 };
inline void BattleBand(Scene& sc, float viewWidth)
{
    sc.edgeFillFoot = kBoxTop;
    auto across = [&](float y, float scale, int h, uint32_t colour) {
        Element e = FillRect(ViewL(viewWidth), y, (int)std::ceil((viewWidth + 1) / scale), h, colour);
        e.scale = scale;
        sc.items.push_back(e);
    };
    across(144, 1, 48, kBandWhite);
    across(143, 1, 1, kBandEdge[0]);
    across(144, 1, 1, kBandEdge[1]);
    across(145, 0.75f, 1, kBandEdge[2]);
}

// A button's edge on that white: an outline of its own colour, deep enough for any of them, and inside it a line of the
// same colour, pale. (Grey and white, as on the DS's coloured screen, ran into the white round it.)
inline uint32_t Mix(uint32_t a, uint32_t b, float t)
{
    uint32_t out = 0;
    for (int k : { 16, 8, 0 }) out |= (uint32_t)std::lround(((a >> k) & 0xFF) * (1 - t) + ((b >> k) & 0xFF) * t) << k;
    return out;
}
inline void Rim(Element& back, uint32_t face)
{
    back.borderColor = Mix(face, 0x000000, 0.62f);
    back.keys[0] = Mix(face, 0xFFFFFF, 0.6f);
}

// A button of the battle's touch screen (its box there: sx, sy, sw, sh; its word in rows ly to ly + 14) made as small as
// the band's: the outline and the face of the commands beside the message box, and the word at the DS's own size.
struct SmallButton { int sx, sy, sw, sh, ly; int iconY = 0, iconH = 0; };
inline bool WordOf(const ScreenImage& t, const SmallButton& b, int y0, int h, int& x0, int& x1)
{
    return Extent(t, b.sx + 14, b.sx + b.sw - 14, y0, y0 + h, b.sx + 12, x0, x1);
}
constexpr int kWordH = 14;
inline void AddButton(Scene& sc, const ScreenImage& t, const SmallButton& b, float x, float y, float w, float h)
{
    auto fill = [&](float rx, float ry, float rw, float rh, uint32_t colour, float radius) {
        Element e = FillRect(rx, ry, 1000, std::max(1, (int)std::lround(1000 * rh / rw)), colour);
        e.scale = rw / 1000;
        e.borderRadius = radius;
        sc.items.push_back(e);
    };
    auto face = [&](int row) { return Px(t, b.sx + 12, row); };
    fill(x, y, w, h, 0xFBFBFB, 2.2f);
    sc.items.back().border = true;
    sc.items.back().borderWidth = 8;
    Rim(sc.items.back(), face(b.ly));
    const float ix = x + 0.6f, iy = y + 0.6f, iw = w - 1.2f, ih = h - 1.2f, wy = std::floor(y + (h - kWordH) / 2 + 0.5f);
    // (The lower half's colour under it all, the upper one's down to where the button changes, row by row there.)
    fill(ix, iy, iw, ih, face(std::min(191, b.sy + b.sh - 6)), 1.6f);
    int split = 0;
    while (split < kWordH && face(b.ly + split) == face(b.ly)) split++;
    fill(ix, iy, iw, std::min(ih - 2, wy + split - iy), face(b.ly), 1.6f);
    for (int r = split; r < kWordH; r++) fill(ix, wy + r, iw, 1.05f, face(b.ly + r), 0);
    int a, z;
    float left = ix + 2, room = iw - 4;
    if (b.iconH && WordOf(t, b, b.iconY, b.iconH, a, z))
    {
        // (What there is of it stays inside the outline: nearly as tall as the button, its feet stood on the edge.)
        int i0 = -1, i1 = 0, l, r;
        for (int row = 0; row < b.iconH; row++)
            if (WordOf(t, b, b.iconY + row, 1, l, r)) { if (i0 < 0) i0 = row; i1 = row + 1; }
        const float inset = 1.8f, most = h - 2 * inset, k = std::min(1.0f, most / (i1 - i0));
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
        sc.items.push_back(Across(Crop(1, a, b.ly, z + 1 - a, kWordH), std::floor(left + (room - ww) / 2), wy, ww));
        sc.items.back().crisp = true;
    }
    if (split == kWordH) // (its word is all in the upper half: the edge between the two under it, and over the word's last row)
        for (int r = b.ly + kWordH; r < b.sy + b.sh - 8; r++)
            if (face(r) != face(b.ly)) { fill(ix, wy + kWordH, iw, 1.05f, face(r), 0); break; }
    // (A press anywhere on it is a press on the button.)
    Element touch = { 1, b.sx, b.sy, b.sw, b.sh, x, y, h / b.sh, 0, 0, false };
    touch.stretchX = w / (b.sw * touch.scale);
    sc.items.push_back(touch);
    // The game's cursor, red corners, round the button it is on.
    int red = 0;
    for (int py = std::max(0, b.sy - 3); py < b.sy + 6; py++)
        for (int px = std::max(0, b.sx - 4); px < b.sx + 10; px++)
        {
            const uint32_t c = Px(t, px, py);
            red += (c >> 16) > 220 && ((c >> 8) & 0xFF) < 40 && (c & 0xFF) < 40;
        }
    if (red < 10) return;
    const float armX = 5.5f, armY = 4.3f, thick = 1.25f, rim = 0.5f;
    for (int right : { 0, 1 })
        for (int foot : { 0, 1 })
        {
            const float cx = right ? x + w + 0.8f : x - 0.8f, cy = foot ? y + h + 0.8f : y - 0.8f;
            const float hx = right ? cx - armX : cx, hy = foot ? cy - thick : cy, vx = right ? cx - thick : cx, vy = foot ? cy - armY : cy;
            fill(hx - rim, hy - rim, armX + 2 * rim, thick + 2 * rim, 0xFFFFFF, 0);
            fill(vx - rim, vy - rim, thick + 2 * rim, armY + 2 * rim, 0xFFFFFF, 0);
            fill(hx, hy, armX, thick, 0xF82828, 0);
            fill(vx, vy, thick, armY, 0xF82828, 0);
        }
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
    BattleBand(sc, viewWidth);
    const float pad = 3, gap = 3, cancel = 58, L = ViewL(viewWidth) + pad, h = (48 - 2 * pad - gap) / 2;
    const float w = (viewWidth - 2 * pad - 2 * gap - cancel) / 2;
    const SmallButton at[4] = { { 2, 9, 117, 69, 25, 48, 22 }, { 138, 9, 117, 69, 25, 48, 22 },
                                { 2, 90, 117, 53, 109 }, { 138, 90, 117, 53, 109 } };
    for (int i = 0; i < 4; i++) AddButton(sc, screens[1], at[i], L + (i & 1) * (w + gap), 144 + pad + (i >> 1) * (h + gap), w, h);
    AddButton(sc, screens[1], { 11, 154, 235, 38, 168 }, L + 2 * (w + gap), 144 + pad, cancel, 48 - 2 * pad);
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
