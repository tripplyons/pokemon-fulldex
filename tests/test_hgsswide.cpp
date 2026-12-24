// frontend/hgsswide.h: the message box found only where there is one and widened edge to edge, and the d-pad on the
// battle's rows of buttons.
#include <cassert>
#include <cstdio>
#include <vector>
#include "hgsswide.h"

int main()
{
    std::vector<uint32_t> px(256 * 192, 0x40A040);
    std::vector<uint8_t> fl(256 * 192, LAYER_3D);
    const ScreenImage none = { px.data(), fl.data() }, screens[2] = { none, none };
    assert(!HgssWide::FindBox(none)); // the world alone
    // Bands of colour across the whole screen (a menu's background) are no box.
    for (int y = 144; y < 192; y++)
        for (int x = 0; x < 256; x++) { px[y * 256 + x] = 0x101010 * (y / 8 - 17); fl[y * 256 + x] = LAYER_BG3; }
    assert(!HgssWide::FindBox(none));
    // A frame: its border, and a plain window in columns 10-234.
    for (int y = 144; y < 192; y++)
        for (int x = 0; x < 256; x++)
            px[y * 256 + x] = y < 147 || y > 188 ? 0x404040 : x < 10 || x > 234 || y < 150 || y > 185 ? 0x606068 : 0xF8F8F8;
    assert(HgssWide::FindBox(none));
    for (float width : { 307.2f, 341.33f, 448.0f, 683.0f })
    {
        Scene sc;
        assert(HgssWide::WidenBox(sc, screens, 0, width));
        // Every column of the view is covered on a row of the border and on one of the window.
        for (float y : { 145.0f, 170.0f, 190.0f })
            for (float x = 128 - width / 2 + 0.25f; x < 128 + width / 2; x += 0.5f)
            {
                bool covered = false;
                for (const Element& e : sc.items)
                    covered |= x >= e.dx && x < e.dx + e.sw * e.scale * e.stretchX && y >= e.dy && y < e.dy + e.sh * e.scale;
                assert(covered);
            }
        for (const Element& e : sc.items) assert(e.sx >= 0 && e.sw > 0 && e.sx + e.sw <= 256 && e.sy + e.sh <= 192);
    }
    // The gauge of a double battle's second Pokémon hangs over the box's top edge: still found, still covered from edge to
    // edge, and the gauge drawn last, at the view's right edge.
    for (int y = 144; y < 149; y++)
        for (int x = 134; x < 256; x++) { px[y * 256 + x] = 0xE0E0E0; fl[y * 256 + x] = LAYER_OBJ; }
    {
        Scene sc;
        assert(HgssWide::WidenBox(sc, screens, 0, 341.33f));
        const Element& gauge = sc.items.back();
        assert(gauge.sx == 134 && gauge.sw == 122 && gauge.sh == 5 && std::abs(gauge.dx + 122 - (128 + 341.33f / 2)) < 0.01f);
        for (float y : { 145.0f, 170.0f, 190.0f })
            for (float x = 128 - 341.33f / 2 + 0.25f; x < 128 + 341.33f / 2; x += 0.5f)
            {
                bool covered = false;
                for (const Element& e : sc.items)
                    covered |= &e != &gauge && x >= e.dx && x < e.dx + e.sw * e.scale * e.stretchX && y >= e.dy && y < e.dy + e.sh * e.scale;
                assert(covered);
            }
    }
    // A box on a background of its own (the save's): that is not something over the box.
    for (int y = 144; y < 192; y++)
        for (int x = 0; x < 256; x++)
            fl[y * 256 + x] = y == 144 || x < 2 || x > 253 ? LAYER_BG0 : LAYER_BG1, px[y * 256 + x] = y < 147 || y > 188 ? 0x404040 : x < 10 || x > 234 || y < 150 || y > 185 ? 0x606068 : 0xF8F8F8;
    assert(!HgssWide::OverBox(none, LAYER_BG1, 100, 144) && !HgssWide::OverBox(none, LAYER_BG1, 255, 150));
    // A double battle's targets: a press in the middle of each button is in that button's box on the touch screen.
    for (float width : { 307.2f, 341.33f, 448.0f })
    {
        Scene sc;
        HgssWide::Targets(sc, screens, width);
        std::vector<Element> touch;
        for (const Element& e : sc.items)
            if (e.screen == 1 && !e.alpha) touch.push_back(e);
        assert(touch.size() == 5);
        for (size_t i = 0; i < touch.size(); i++)
        {
            const Element& a = touch[i];
            assert(a.dx >= 128 - width / 2 && a.dx + a.sw * a.scale * a.stretchX <= 128 + width / 2 && a.dy >= 144 && a.dy + a.sh * a.scale <= 192);
            for (size_t j = 0; j < i; j++)
            {
                const Element& c = touch[j];
                assert(a.dx >= c.dx + c.sw * c.scale * c.stretchX || a.dy >= c.dy + c.sh * c.scale || c.dy >= a.dy + a.sh * a.scale || c.dx >= a.dx + a.sw * a.scale * a.stretchX);
            }
        }
    }
    Scene narrow;
    assert(!HgssWide::WidenBox(narrow, screens, 0, 256) && narrow.items.empty());

    // FIGHT, BAG, RUN, POKeMON along the row and back.
    auto all = [](int) { return true; };
    int s = 0;
    for (int want : { 1, 3, 2, 2 }) { s = HgssWide::RowMove(true, s, 1, all); assert(s == want); }
    for (int want : { 3, 1, 0, 0 }) { s = HgssWide::RowMove(true, s, 0, all); assert(s == want); }
    // Moves: empty places skipped; the Mega Evolution button after the last.
    auto some = [](int i) { return i == 0 || i == 1 || i == 4; };
    s = 0;
    for (int want : { 1, 4, 4 }) { s = HgssWide::RowMove(false, s, 1, some); assert(s == want); }
    for (int want : { 1, 0, 0 }) { s = HgssWide::RowMove(false, s, 0, some); assert(s == want); }
    puts("ok");
}
