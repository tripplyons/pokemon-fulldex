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
