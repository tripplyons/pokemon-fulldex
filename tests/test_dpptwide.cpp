// frontend/dpptwide.h: Diamond's, Pearl's and Platinum's buttons known by where they are, each drawn whole and clear of the
// next at every width, pages opened without a gap, the games' windows at the view's edges, and the d-pad on the row.
#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include "dpptwide.h"

using namespace DpptWide;

struct Picture
{
    std::vector<uint32_t> px = std::vector<uint32_t>(256 * 192, 0x80C080);
    std::vector<uint8_t> fl = std::vector<uint8_t>(256 * 192, LAYER_BG2);
    void Box(int x, int y, int w, int h, uint32_t c, uint8_t layer)
    {
        for (int r = std::max(0, y); r < std::min(192, y + h); r++)
            for (int k = std::max(0, x); k < std::min(256, x + w); k++) { px[r * 256 + k] = c; fl[r * 256 + k] = layer; }
    }
    ScreenImage Image() const { return { px.data(), fl.data() }; }
};
static bool Covers(const Element& e, float x, float y)
{
    return x >= e.dx && x < e.dx + e.sw * e.scale * e.stretchX && y >= e.dy && y < e.dy + e.sh * e.scale;
}
// Every place of the view in these rows is under some piece of the scene.
static void Covered(const Scene& sc, float width, float y0, float y1)
{
    for (float y = y0; y < y1; y += 1.75f)
        for (float x = ViewL(width) + 0.25f; x < ViewR(width); x += 0.75f)
        {
            bool in = false;
            for (const Element& e : sc.items) in |= e.alpha && Covers(e, x, y);
            assert(in);
        }
}
static std::vector<const Element*> Touches(const Scene& sc)
{
    std::vector<const Element*> out;
    for (const Element& e : sc.items) if (!e.alpha) out.push_back(&e);
    return out;
}
static const float kWidths[] = { 307.2f, 341.33f, 448.0f, 683.0f };

// The other trainer's balls as the games draw them ('.' the shadow, o the outline, R and W the ball), drawn over a battle:
// every pixel of the shadow, round a ball and in an empty place, is the one see-through dark, once; every other sprite
// pixel is as it was, a fainted Pokemon's grey ball too; and nothing else is touched.
static void FoeShadows()
{
    static const char* const ball[13] = { "     ...     ", "   ..ooo..   ", "  .ooRRRoo.  ", " .oRRRRRRRo. ", " .oRRRRRRRo. ",
        ".oRRRoooRRRo.", ".oooooWooooo.", ".oWWWoooWWWo.", " .oWWWWWWWo. ", " .oWWWWWWWo. ", "  .ooWWWoo.  ", "   ..ooo..   ", "     ...     " };
    const uint32_t field = 0x40E8D0;
    for (bool platinum : { false, true })
        for (int left : { 0b100100, 0b000000, 0b111111 }) // (which places have a ball; the third of them has fainted)
        {
            if (platinum && !left) continue; // (the game always has one)
            const uint32_t lav = platinum ? 0x696969 : 0xAAAACB;
            Picture touch;
            std::vector<char> is(73 * 13, ' ');
            for (int i = 0; i < 6; i++)
                for (int y = 0; y < 13; y++)
                    for (int x = 0; x < 13; x++)
                    {
                        const bool there = left >> i & 1, faint = i == 2;
                        const int dx = std::abs(x - 6), dy = std::abs(y - 6);
                        const char c = there ? ball[y][x] : ball[y][x] == ' ' ? ' ' : '.';
                        if (c == ' ') continue;
                        char& at = is[y * 73 + 12 * i + x];
                        if (at == ' ' || at == '.') at = c;
                        const bool spot = platinum && !there;
                        if (spot && dx * dx + dy * dy > 18) continue;
                        const uint32_t colour = spot ? (dx + dy < 2 ? 0x828282 : lav) : c == '.' ? lav : c == 'o' ? (faint && !platinum ? 0x717171 : 0x303030) :
                            faint ? 0x8A8A92 : c == 'R' ? 0xFB6969 : 0xFBFBFB;
                        touch.Box(180 + 12 * i + x, 3 + y, 1, 1, colour, LAYER_OBJ);
                    }
            Picture battle;
            const ScreenImage screens[2] = { battle.Image(), touch.Image() };
            const int sizes[5][2] = { { 1280, 720 }, { 1229, 768 }, { 1792, 768 }, { 2560, 1440 }, { 1024, 576 } };
            for (const auto& size : sizes)
            {
                const float width = 192.0f * size[0] / size[1], unit = size[1] / 192.0f;
                Scene sc;
                sc.name = "battle-cmd";
                sc.items = { FillRect(ViewL(width) - 1, -1, (int)width + 3, 194, field) };
                FoeBalls(sc, screens, width);
                assert(sc.items.size() == 3);
                const Element& e = sc.items.back();
                std::vector<uint32_t> out;
                MergedCompose(sc, screens, size[0], size[1], out);
                const MergedView v = MergedMakeView(size[0], size[1]);
                const int x0 = MergedPixel(v.originX + e.dx * v.unit), y0 = MergedPixel(v.originY + e.dy * v.unit);
                const int w = (int)(73 * unit + 0.5f), h = (int)(13 * unit + 0.5f);
                int shaded = 0;
                for (int y = 0; y < size[1]; y++)
                    for (int x = 0; x < size[0]; x++)
                    {
                        char c = ' ';
                        int sx = 0, sy = 0;
                        if (x >= x0 && x < x0 + w && y >= y0 && y < y0 + h)
                        {
                            sx = std::min(72, (int)((x - x0 + 0.5f) / v.unit)), sy = std::min(12, (int)((y - y0 + 0.5f) / v.unit));
                            c = is[sy * 73 + sx];
                        }
                        const uint32_t got = out[(size_t)y * size[0] + x] & 0xFFFFFF;
                        uint32_t want = field;
                        if (c == '.')
                        {
                            want = 0;
                            for (int b : { 0, 8, 16 }) want |= (((field >> b & 0xFF) * (255 - kFoeShadeAlpha) + (kFoeShade >> b & 0xFF) * kFoeShadeAlpha) / 255) << b;
                            shaded++;
                        }
                        else if (c != ' ') want = touch.px[(3 + sy) * 256 + 180 + sx];
                        assert(got != lav || want == lav);
                        // (An output pixel lying over two of the DS's has some of both, as in all the art at such a size.)
                        auto inside = [&](int d) { return std::floor(d / unit + 0.02f) == std::floor((d + 1) / unit - 0.02f); };
                        if (c != ' ' && !(inside(x - x0) && inside(y - y0))) continue;
                        if (c == ' ' && x >= x0 - 1 && x <= x0 + w && y >= y0 - 1 && y <= y0 + h && !(inside(x - x0) && inside(y - y0))) continue;
                        for (int b : { 0, 8, 16 }) assert(std::abs((int)(got >> b & 0xFF) - (int)(want >> b & 0xFF)) <= 1);
                    }
                assert(shaded > 0);
            }
        }
}

static void Buttons()
{
    const Picture top;
    Picture commands, alone, moves, targets, answers, idle;
    for (const Button& b : kCommands)
    {
        commands.Box(b.x, b.y, b.w, b.h, 0x304080, LAYER_BG0);
        commands.Box(b.x + b.w / 2 - 15, b.wordY + 2, 30, 12, 0xFBFBFB, LAYER_OBJ);
    }
    alone.Box(20, 34, 216, 93, 0x803040, LAYER_BG0);
    for (int i = 0; i < 4; i++)
    {
        moves.Box(kMoveX[i], kMoveY[i], 124, 55, 0x705090, LAYER_BG0);
        moves.Box(kMoveX[i] + 30, kMoveY[i] + 16, 64, 12, 0x282828, LAYER_OBJ);
        targets.Box(i & 1 ? 137 : 1, i > 1 ? 87 : 8, 118, i > 1 ? 55 : 71, 0x705090, LAYER_BG0);
    }
    moves.Box(9, 152, 238, 40, 0x304080, LAYER_BG0);
    targets.Box(9, 152, 238, 40, 0x304080, LAYER_BG0);
    answers.Box(4, 34, 248, 61, 0x803040, LAYER_BG0);
    answers.Box(4, 106, 248, 61, 0x304080, LAYER_BG0);
    const struct { const Picture& p; Panel panel; int touches; const char* name; } all[] = {
        { commands, COMMANDS, 4, "battle-cmd" }, { alone, FIGHT_ALONE, 1, "battle-cmd" }, { moves, MOVES, 4, "battle-moves" },
        { targets, TARGETS, 5, "battle-targets" }, { answers, ANSWERS, 2, "battle-yesno" } };
    assert(PanelUp(idle.Image()) == NONE);
    for (const auto& a : all)
    {
        assert(PanelUp(a.p.Image()) == a.panel);
        for (float width : kWidths)
        {
            const ScreenImage screens[2] = { top.Image(), a.p.Image() };
            Scene sc;
            uint32_t until = 0;
            int unknown = 0;
            const bool cmd = a.panel == COMMANDS || a.panel == FIGHT_ALONE;
            assert(Battle(sc, screens, width, true, a.panel, cmd, 0, a.panel == FIGHT_ALONE, 100, until, unknown));
            assert(!strcmp(sc.name, a.name));
            assert(RowShown(sc) == (cmd || a.panel == MOVES));
            Covered(sc, width, 144, 191.5f);
            // One place to press for each button, all in the view and none over another.
            const auto touches = Touches(sc);
            assert((int)touches.size() == a.touches);
            for (size_t i = 0; i < touches.size(); i++)
            {
                const Element& e = *touches[i];
                const float x1 = e.dx + e.sw * e.scale * e.stretchX, y1 = e.dy + e.sh * e.scale;
                assert(e.dx >= ViewL(width) && x1 <= ViewR(width) + 0.01f && e.dy >= 144 && y1 <= 192.01f);
                for (size_t k = i + 1; k < touches.size(); k++)
                {
                    const Element& o = *touches[k];
                    const float ox1 = o.dx + o.sw * o.scale * o.stretchX, oy1 = o.dy + o.sh * o.scale;
                    assert(x1 + 0.9f <= o.dx || ox1 + 0.9f <= e.dx || y1 + 0.9f <= o.dy || oy1 + 0.9f <= e.dy);
                }
            }
            for (const Element& e : sc.items)
                assert(e.screen < 0 || (e.sx >= 0 && e.sy >= 0 && e.sw > 0 && e.sh > 0 && e.sx + e.sw <= 256 && e.sy + e.sh <= 192));
        }
    }
    // The party's balls: each whole (rows 4-22 of the touch screen), a row's own room round it, and in the band.
    for (int i = 0; i < 6; i++) commands.Box(3 + 19 * i, 4, 19, 19, 0x382830, LAYER_OBJ), commands.Box(5 + 19 * i, 6, 15, 9, 0xE04040, LAYER_OBJ);
    for (float width : kWidths)
    {
        const ScreenImage screens[2] = { top.Image(), commands.Image() };
        Scene sc;
        Commands(sc, screens, width, kPlatinumBand, 0, false);
        int balls = 0;
        for (const Element& e : sc.items)
        {
            if (e.screen != 1 || !e.alpha || e.sy >= 10 || e.sx >= 120) continue;
            balls++;
            assert(e.sy <= 4 && e.sy + e.sh >= 23 && e.sw >= 19 && e.scale == 1);
            assert(e.dy + 4 - e.sy >= 146.5f && e.dy + 23 - e.sy <= 191 && e.dx + e.sw <= ViewR(width) + 0.01f);
        }
        assert(balls == 6);
    }
    // The game's cursor round FIGHT, which reaches the row over BAG and the one under the balls, is in no other button and in
    // no ball; and FIGHT's word stays where it is while the icon beside it moves.
    for (float width : kWidths)
    {
        std::vector<Element> items[2];
        float word[2] = {};
        for (int with : { 0, 1 })
        {
            Picture p = commands;
            p.Box(82 + with * 3, 70, 24, 20, 0xE08020, LAYER_OBJ);
            if (with)
                for (int x : { 0, 246 })
                    for (int y : { 24, 134 }) p.Box(x, y, 10, 10, 0xFB0000, LAYER_OBJ);
            const ScreenImage screens[2] = { top.Image(), p.Image() };
            Scene sc;
            Commands(sc, screens, width, kDiamondBand, 0, false);
            for (const Element& e : sc.items)
            {
                if (e.screen == 1 && e.sy == kCommands[0].wordY && e.drop == Keep(LAYER_OBJ)) word[with] = e.dx - e.sx, assert(e.stretchX == 1);
                else items[with].push_back(e);
                if (with && e.screen == 1 && e.alpha && !(e.drop & LAYER_OBJ))
                    for (int y = e.sy; y < e.sy + e.sh; y++)
                        for (int x = e.sx; x < e.sx + e.sw; x++) assert(p.px[y * 256 + x] != 0xFB0000);
            }
        }
        assert(std::abs(word[0] - word[1]) < 0.001f && items[0].size() == items[1].size());
        for (size_t i = 0; i < items[0].size(); i++)
        {
            const Element &a = items[0][i], &b = items[1][i];
            assert(a.sx == b.sx && a.sy == b.sy && a.sw == b.sw && a.sh == b.sh && a.dx == b.dx && a.dy == b.dy);
        }
    }
    // Another trainer's six small ones: over the first HP box, beside it where two boxes have that room, none when wild.
    for (int i = 0; i < 6; i++) commands.Box(181 + 12 * i, 3, 11, 13, 0x382830, LAYER_OBJ);
    for (bool two : { false, true })
    {
        Picture battle;
        battle.Box(0, two ? 2 : 24, 126, 28, 0x707058, LAYER_OBJ);
        for (float width : kWidths)
        {
            const ScreenImage screens[2] = { battle.Image(), commands.Image() };
            Scene sc;
            Commands(sc, screens, width, kDiamondBand, 0, false);
            const Element &e = sc.items.back(), &shade = sc.items[sc.items.size() - 2];
            assert(shade.shape && shade.dx == e.dx && shade.dy == e.dy && shade.sw == e.sw && shade.sh == e.sh);
            assert(e.screen == 1 && e.scale == 1 && e.sx <= 181 && e.sx + e.sw >= 252 && e.sy <= 3 && e.sy + e.sh >= 16);
            assert(e.dx >= ViewL(width) + (two ? 126 : 0) && e.dx + e.sw <= ViewR(width) && e.dy >= 0 && e.dy + e.sh <= 24);
        }
    }
    // With no buttons up the battle has the view again; while the next slide in the band stays, empty.
    const ScreenImage none[2] = { top.Image(), idle.Image() };
    Scene sc;
    sc.name = "battle";
    uint32_t until = 120;
    int unknown = 0;
    assert(Battle(sc, none, 341.33f, false, NONE, false, 0, false, 100, until, unknown) && !until);
    Picture sliding;
    sliding.Box(20, 100, 60, 40, 0x304080, LAYER_BG0);
    const ScreenImage half[2] = { top.Image(), sliding.Image() };
    until = 120;
    assert(Battle(sc, half, 341.33f, false, NONE, false, 0, false, 100, until, unknown) && !strcmp(sc.name, "battle-strip"));
}

static void Pages()
{
    // Each page whole and at the DS's own size in the middle, its rows going on to both of the view's edges.
    Picture page;
    for (int y = 0; y < 192; y++)
        for (int x = 0; x < 256; x++) page.px[y * 256 + x] = x % 128 < 90 || y % 60 < 3 ? 0x010101 * ((x * 7 + y * 13) & 0xFF) : 0xE0E0E0;
    const ScreenImage screens[2] = { page.Image(), page.Image() };
    for (float width : kWidths)
    {
        Scene options;
        ToEdges(options, screens, "options", 0, width);
        for (const Scene& sc : { Bag(screens, width), Summary(screens, width), options })
        {
            Covered(sc, width, 0, 192);
            const Element& e = sc.items[0];
            assert(e.screen == 0 && e.sw == 256 && e.sh == 192 && e.dx == 0 && e.dy == 0 && e.scale == 1 && e.stretchX == 1);
            // (Nothing drawn over it but at its own edges.)
            for (size_t i = 1; i < sc.items.size(); i++)
            {
                const Element& o = sc.items[i];
                assert(!o.alpha || o.dx + o.sw * o.scale * o.stretchX <= 1.01f || o.dx >= 254.99f);
            }
        }
    }
}

// The red frame round a list's chosen row (the summary's five moves, the move reminder's seven), which touches the page's right edge, does not go on beside it.
static void ChosenRow()
{
    for (int rows : { 5, 7 })
        for (int chosen = 0; chosen < rows; chosen++)
        {
            const int h = rows == 5 ? 32 : 16, top = rows == 5 ? 32 : 28;
            Picture page, framed;
            for (int y = 0; y < 192; y++)
                for (int x = 0; x < 256; x++)
                    page.px[y * 256 + x] = y < top ? 0x4992FB : y >= top + rows * h ? 0x284979 : (y - top) % h < h / 2 ? 0xFB8279 : 0xF3AAA2;
            framed = page;
            framed.Box(136, top + h * chosen, 120, h, 0xFB0000, 0);
            framed.Box(138, top + h * chosen + 2, 116, h - 4, 0xFB8279, 0);
            const ScreenImage screens[2] = { framed.Image(), framed.Image() };
            Scene sc;
            ToEdges(sc, screens, "summary", 0, 341.33f);
            for (int y = 0; y < 192; y++)
            {
                uint32_t c = 0; // (the last piece drawn beside the page in this row)
                for (const Element& e : sc.items)
                    if (e.dx <= 290 && e.dx + e.sw * e.stretchX > 290 && y >= e.dy && y < e.dy + e.sh) c = framed.px[(e.sy + y - (int)e.dy) * 256 + e.sx];
                assert(c == page.px[y * 256 + 255]);
            }
        }
}

// The party is whole and at the DS's own size in the middle, its background's lines going on at the right edge.
static void PartyPage()
{
    Picture page;
    for (int y = 0; y < 192; y++)
        for (int x = 0; x < 256; x++) page.px[y * 256 + x] = y < 7 || y > 177 || x < 16 ? 0x718A59 : y & 1 ? 0xBAB271 : 0x829A69;
    const ScreenImage screens[2] = { page.Image(), page.Image() };
    for (float width : kWidths)
    {
        const Scene sc = Party(screens, width);
        const Element& e = sc.items.back();
        assert(e.screen == 0 && e.sw == 256 && e.sh == 192 && e.dx == 0 && e.dy == 0 && e.scale == 1 && e.stretchX == 1);
        int next = 7;
        for (size_t i = 1; i + 1 < sc.items.size(); i++)
        {
            const Element& line = sc.items[i];
            assert(line.dy == next && ((line.sy ^ next) & 1) == 0 && line.sx == 255 && line.dx <= 256 && line.dx + line.stretchX >= 128 + width / 2 - 0.01f);
            next += line.sh;
        }
        assert(next == 178);
    }
}

// A window with a Pokemon (a sprite over its middle) is one window: moved whole, or in the middle of the screen not at all.
static void Shown()
{
    for (int x : { 88, 160 })
    {
        Picture world;
        world.Box(0, 0, 256, 192, 0x40A040, LAYER_3D);
        world.Box(x, 32, 88, 88, 0xF8F8F8, LAYER_BG3);
        world.Box(x + 24, 56, 40, 40, 0x208020, LAYER_OBJ);
        const ScreenImage screens[2] = { world.Image(), world.Image() };
        Scene sc;
        sc.items = { FullScreen(0) };
        sc.wide = true;
        Windows(sc, screens, 0, 341.33f);
        assert(sc.items[0].holeCount == (x == 160) && sc.items.size() == (x == 160 ? 2u : 1u));
        if (x == 160) assert(sc.items[1].sx <= 160 && sc.items[1].sx + sc.items[1].sw >= 248 && sc.items[1].sy <= 32 && sc.items[1].sy + sc.items[1].sh >= 120);
    }
}

static void Field()
{
    // The save's card at the upper left and YES and NO at the lower right, over the world.
    Picture world;
    world.Box(0, 0, 256, 192, 0x40A040, LAYER_3D);
    world.Box(2, 2, 116, 92, 0xF8F8F8, LAYER_BG3);
    world.Box(194, 98, 60, 44, 0xF8F8F8, LAYER_BG3);
    const ScreenImage screens[2] = { world.Image(), world.Image() };
    for (float width : kWidths)
    {
        Scene sc;
        sc.items = { FullScreen(0) };
        sc.wide = true;
        Windows(sc, screens, 0, width);
        assert(sc.items.size() == 3 && sc.items[0].holeCount == 2);
        // Where they were is all left out of the world's piece, frame and all.
        for (int y = 0; y < 144; y++)
            for (int x = 0; x < 256; x++)
                assert(LayerClass(world.fl[y * 256 + x]) != LAYER_BG3 || sc.items[0].Skips(x, y));
        assert(std::abs(sc.items[1].dx - sc.items[1].sx - ViewL(width)) < 0.01f);
        assert(std::abs(ViewR(width) - sc.items[2].dx - (256 - sc.items[2].sx)) < 0.01f);
        assert(sc.items[1].wideOnly && sc.items[2].wideOnly);
    }
    // No window, or a narrow view: nothing moves.
    Picture bare;
    bare.Box(0, 0, 256, 192, 0x40A040, LAYER_3D);
    const ScreenImage none[2] = { bare.Image(), bare.Image() };
    Scene sc;
    sc.items = { FullScreen(0) };
    sc.wide = true;
    Windows(sc, none, 0, 341.33f);
    Windows(sc, screens, 0, 256);
    assert(sc.items.size() == 1 && !sc.items[0].holeCount);
}

// AREA, CRY and SIZE in the Pokedex: the touch screen's own controls (rows 46-191) are in the view, whole or centred where
// there is little room, clear of the page, with the tabs, and nothing of the view is left bare.
static void DexControls()
{
    Picture page, touch;
    touch.Box(0, 0, 256, 45, 0xC0A050, LAYER_BG1);
    touch.Box(200, 8, 40, 28, 0xE0A0F8, LAYER_BG1);
    touch.Box(20, 70, 90, 100, 0xF0C050, LAYER_BG1);
    const ScreenImage screens[2] = { page.Image(), touch.Image() };
    for (float width : { 307.2f, 341.33f, 448.0f })
    {
        Scene sc;
        assert(DexPage(sc, screens, width) && !std::string(sc.name).compare("pokedex-page"));
        const Element *whole = nullptr, *tabs = nullptr, *top = nullptr;
        for (const Element& e : sc.items)
        {
            if (!e.alpha) continue;
            if (e.screen == 1 && e.sw == 256 && e.sh >= 140) whole = &e;
            if (e.screen == 1 && e.sw == 256 && !e.sy && e.sh >= 45) tabs = &e;
            if (e.screen == 0 && e.sw == 256 && e.sh == 192) top = &e;
        }
        assert(whole && tabs && top);
        assert(whole->dx >= top->dx + 256 * top->scale - 0.01f && whole->dx + 256 * whole->scale <= ViewR(width) + 0.01f);
        assert(whole->dy >= 0 && whole->dy + whole->sh * whole->scale <= 192.01f);
        assert(whole == tabs || tabs->dy + 0.01f >= whole->dy + whole->sh * whole->scale);
        Covered(sc, width, 0, 192);
    }
    // Not a page of the Pokedex: no row of tabs.
    Scene sc;
    const ScreenImage none[2] = { page.Image(), page.Image() };
    assert(!DexPage(sc, none, 341.33f));
}

static void Pad()
{
    int from = 0;
    auto all = [](int i) { return i < 4; };
    auto mega = [](int i) { return i < 5; };
    // FIGHT 0, BAG 1, RUN 3, POKeMON 2 from left to right.
    assert(Move(true, 0, 1, all, from) == 1 && Move(true, 1, 1, all, from) == 3 && Move(true, 3, 1, all, from) == 2);
    assert(Move(true, 2, 0, all, from) == 3 && Move(true, 0, 0, all, from) == 0);
    for (int i = 0; i < 3; i++) assert(Move(false, i, 1, all, from) == i + 1 && Move(false, i + 1, 0, all, from) == i);
    // Up and down: nothing without a fifth button; with one, to it and back to the move they came from.
    for (int i = 0; i < 4; i++)
        for (int dir : { 2, 3 })
        {
            assert(Move(false, i, dir, all, from) == i);
            assert(Move(false, i, dir, mega, from) == 4 && Move(false, 4, dir, mega, from) == i);
        }
    // One layout takes over at once only between the battle's own, and between the Pokedex's.
    assert(AtOnce("battle-cmd", "battle-moves") && AtOnce("battle-moves", "battle") && AtOnce("pokedex", "pokedex-page"));
    assert(!AtOnce("battle-submenu", "battle-cmd") && !AtOnce("top", "battle") && !AtOnce("bag", "party"));
}

int main()
{
    assert(!Wide(256) && !Wide(288) && Wide(307.2f));
    Buttons();
    FoeShadows();
    Pages();
    ChosenRow();
    PartyPage();
    Shown();
    Field();
    DexControls();
    Pad();
    puts("dpptwide: ok");
}
