// frontend/gen5wide.h: Black's, White's and their sequels' message boxes found and widened edge to edge, the title and
// an evolution over the whole view, and narrow views left alone.
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
#include "gen5wide.h"

struct Shot
{
    std::vector<uint32_t> px = std::vector<uint32_t>(256 * 192, 0x40A040);
    std::vector<uint8_t> fl = std::vector<uint8_t>(256 * 192, LAYER_3D);
    ScreenImage image() const { return { px.data(), fl.data() }; }
    void box(int x0, int y0, int x1, int y1, uint32_t c, uint8_t layer)
    {
        for (int y = y0; y < y1; y++)
            for (int x = x0; x < x1; x++) px[y * 256 + x] = c, fl[y * 256 + x] = layer;
    }
};
static float W(const Element& e) { return e.sw * e.scale * e.stretchX; }
static bool Covers(const Element& e, float x, float y) { return x >= e.dx && x < e.dx + W(e) && y >= e.dy && y < e.dy + e.sh * e.scale; }
static bool Covered(const Scene& sc, float x, float y)
{
    for (const Element& e : sc.items)
        if (Covers(e, x, y)) return true;
    return false;
}
static void Inside(const Scene& sc)
{
    for (const Element& e : sc.items)
        if (e.screen >= 0) assert(e.sx >= 0 && e.sy >= 0 && e.sw > 0 && e.sh > 0 && e.sx + e.sw <= 256 && e.sy + e.sh <= 192);
}
static Shot Speech(int inset, bool glass)
{
    Shot s;
    const int x1 = 256 - inset, y0 = 146, y1 = 190;
    s.box(inset, y0, x1, y1, glass ? 0xFFFFFF : 0x505050, LAYER_BG1);
    s.box(inset + 4, y0 + 4, x1 - 4, y1 - 4, glass ? 0x101010 : 0xFBFBFB, LAYER_BG1);
    // (Words right in the row that is looked at, as "MON7 is selected." has them.)
    if (!glass) s.box(inset + 9, 164, inset + 60, 176, 0x595151, LAYER_BG1);
    return s;
}

int main()
{
    using namespace Gen5Wide;
    Shot world;
    Box b;
    assert(!FindBox(world.image(), false, b)); // the world alone
    for (bool glass : { false, true })
        for (int inset : { 2, 10 })
        {
            const Shot s = Speech(inset, glass);
            assert(FindBox(s.image(), false, b, -1) == (inset <= 6)); // one further in only where it is asked for
            assert(FindBox(s.image(), false, b, -1, 14));
            assert(b.x0 == inset && b.x1 == 256 - inset && b.y0 == 146 && b.y1 == 190 && b.glass == glass);
            for (float width : { 307.2f, 341.33f, 448.0f })
            {
                Scene sc;
                // (On the glass, the box itself is in the world's picture behind.)
                if (glass) sc.items.push_back(At(Crop(0, inset, 146, 256 - 2 * inset, 44), (float)inset, 146));
                WidenBox(sc, s.image(), 0, b, width);
                Inside(sc);
                for (float y : { 146.5f, 148.5f, 168.0f, 187.5f, 189.5f })
                    for (float x = 128 - width / 2 + 11; x < 128 + width / 2 - 11; x += 0.5f) assert(Covered(sc, x, y));
                // Nothing of the words is drawn twice: the frame's rows hold no letter.
                if (!glass)
                    for (const Element& e : sc.items)
                        assert(e.sh > 10 || e.sy + e.sh <= 164 || e.sy >= 176);
            }
        }
    // A title, a search page, a link page: not on two screens of the world.
    {
        const ScreenImage two[2] = { world.image(), world.image() };
        Scene sc;
        sc.name = "spread";
        sc.items = { Crop(0, 0, 0, 256, 192) };
        assert(!Title(sc, two, 341.33f) && !DexSearch(sc, two, 341.33f) && !UnovaLink(sc, two, 341.33f));
        assert(sc.items.size() == 1);
    }
    // The title: the whole view covered, the Pokemon at the right edge, the logo clear of the left one.
    {
        Shot top, touch;
        top.box(0, 0, 256, 192, 0x000000, LAYER_BG2);
        top.box(29, 33, 225, 150, 0xFFCC00, LAYER_BG3);
        const ScreenImage two[2] = { top.image(), touch.image() };
        for (float width : { 307.2f, 341.33f, 448.0f })
        {
            Scene sc;
            assert(Title(sc, two, width));
            Inside(sc);
            for (float y : { 1.0f, 100.0f, 190.0f })
                for (float x = 128 - width / 2 + 0.25f; x < 128 + width / 2; x += 0.5f) assert(Covered(sc, x, y));
            assert(sc.items[0].screen == 1 && std::fabs(sc.items[0].dx + 256 - (128 + width / 2)) < 0.01f);
            const Element& logo = sc.items.back();
            assert(std::fabs(logo.dx - (128 - width / 2 + 4)) < 0.01f && logo.scale <= 1);
        }
    }
    // Narrow views keep what they had, whatever the scene.
    {
        const Shot s = Speech(2, false);
        const ScreenImage two[2] = { s.image(), s.image() };
        for (const char* name : { "top", "battle", "battle-list", "bag", "party", "save", "summary", "pc-box", "spread", "evolution", "town-map" })
            for (float width : { 256.0f, 288.0f })
            {
                Scene sc;
                sc.name = name;
                sc.items = { Crop(0, 0, 0, 256, 192) };
                Adjust(sc, two, width, false, true);
                assert(sc.items.size() == 1 && sc.items[0].sw == 256);
            }
        // ... and an evolution on a wide one reaches both edges.
        Scene sc;
        sc.name = "evolution";
        sc.items = { Crop(0, 0, 0, 256, 192) };
        Adjust(sc, two, 341.33f, false, true);
        assert(sc.items.size() > 3);
        for (float x = 128 - 341.33f / 2 + 0.25f; x < 128 + 341.33f / 2; x += 0.5f) assert(Covered(sc, x, 80));
    }
    std::puts("gen5wide: ok");
}
