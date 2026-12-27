// frontend/hgsswide.h: the message box found only where there is one and widened edge to edge, and the d-pad on the
// battle's rows of buttons.
#include <cmath>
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
    // A sprite in the box's first row only, clear above its frame, is the picture behind it (the light on the first Pokemon):
    // left out of the wider box, not moved to its right end as a gauge is.
    for (int x = 60; x < 196; x++) fl[144 * 256 + x] = LAYER_OBJ;
    {
        Scene sc;
        assert(HgssWide::WidenBox(sc, screens, 0, 341.33f));
        for (const Element& e : sc.items) assert(e.sh > 1 && (e.drop & LAYER_OBJ));
    }
    // A question's answers: each button's rows reach under the next, so that no line of the world shows between them.
    {
        std::vector<uint32_t> ap(256 * 192, 0x28DB92);
        std::vector<uint8_t> af(256 * 192, LAYER_BG3);
        for (int top : { 27, 75, 123 })
            for (int y = top; y < top + 42; y++)
                for (int x = 3; x < 253; x++)
                {
                    ap[y * 256 + x] = x >= 16 && x < 90 && y >= top + 15 && y < top + 27 ? 0x414141 : 0xFBFBFB;
                    af[y * 256 + x] = LAYER_BG0;
                }
        const ScreenImage bars = { ap.data(), af.data() };
        HgssWide::Answers answers;
        Scene sc;
        assert(HgssWide::FindAnswers(bars, answers) && answers.n == 3);
        HgssWide::AddAnswers(sc, answers, 341.33f);
        assert(sc.items.size() == 30);
        for (int i = 0; i < 30; i += 10)
        {
            const Element &head = sc.items[i], &middle = sc.items[i + 3], &foot = sc.items[i + 7];
            assert(head.dy + head.sh == middle.dy + 1 && middle.dy + middle.sh == foot.dy + 1);
            assert(foot.sy + foot.sh == 27 + 48 * (i / 10) + 42); // (nothing past the button itself)
            assert(i == 20 || foot.dy + foot.sh < sc.items[i + 10].dy);
        }
    }
    // A double battle's targets: a press in the middle of each button is in that button's box on the touch screen.
    for (float width : { 307.2f, 341.33f, 448.0f })
    {
        Scene sc;
        HgssWide::Targets(sc, screens, width);
        std::vector<Element> touch;
        for (const Element& e : sc.items)
            if (e.screen == 1 && !e.alpha) touch.push_back(e);
        assert(touch.size() == 5);
        for (const Element& e : touch)
        {
            int tx, ty;
            assert(MergedTouch(sc, e.dx + e.sw * e.scale * e.stretchX / 2, e.dy + e.sh * e.scale / 2, tx, ty));
            assert(tx >= e.sx && tx < e.sx + e.sw && ty >= e.sy && ty < e.sy + e.sh);
        }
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
    // A menu in two columns (a PC's): five buttons with a word each, the fifth alone at the right of its row.
    {
        std::vector<uint32_t> gp(256 * 192, 0x28DB92);
        std::vector<uint8_t> gf(256 * 192, LAYER_BG3);
        const int at[5][2] = { { 3, 27 }, { 131, 27 }, { 3, 75 }, { 131, 75 }, { 131, 123 } };
        for (const auto& b : at)
            for (int y = b[1]; y < b[1] + 42; y++)
                for (int x = b[0]; x < b[0] + 122; x++)
                {
                    const bool word = x >= b[0] + 13 && x < b[0] + 63 && y >= b[1] + 10 && y < b[1] + 20;
                    gp[y * 256 + x] = word ? 0x414141 : 0xFBFBFB;
                    gf[y * 256 + x] = LAYER_BG0;
                }
        const ScreenImage grid = { gp.data(), gf.data() };
        HgssWide::Answers answers;
        assert(!HgssWide::FindAnswers(grid, answers)); // no bars across the screen
        for (float width : { 307.2f, 341.33f, 448.0f })
        {
            Scene sc;
            assert(HgssWide::AddGrid(sc, grid, width) && sc.items.size() == 10);
            for (int i = 0; i < 10; i += 2)
            {
                const Element &left = sc.items[i], &right = sc.items[i + 1];
                const float x0 = left.dx, x1 = right.dx + right.sw, y0 = left.dy, y1 = left.dy + left.sh;
                assert(x0 >= 128 - width / 2 && x1 <= 128 + width / 2 && y0 >= 0 && y1 <= 144);
                assert(left.sw >= 63 && std::abs(left.dx + left.sw - 1 - right.dx) < 0.01f); // the whole word; no gap, at any size
                // A press anywhere on it is in the game's own button.
                int found = -1;
                for (float fx : { 0.05f, 0.5f, 0.95f })
                    for (float fy : { 0.05f, 0.5f, 0.95f })
                    {
                        int tx, ty, hit = -1;
                        assert(MergedTouch(sc, x0 + (x1 - x0) * fx, y0 + (y1 - y0) * fy, tx, ty));
                        for (int b = 0; b < 5; b++)
                            if (tx >= at[b][0] && tx < at[b][0] + 122 && ty >= at[b][1] && ty < at[b][1] + 42) hit = b;
                        assert(hit >= 0 && (found < 0 || found == hit));
                        found = hit;
                    }
            }
        }
        // One button or an empty screen is no such menu.
        std::fill(gf.begin(), gf.end(), (uint8_t)LAYER_BG3);
        Scene none2;
        assert(!HgssWide::AddGrid(none2, grid, 341.33f) && none2.items.empty());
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
    // Up or down goes to that button from any move at once, and back to the move it came from; without it, nowhere.
    for (int from : { 0, 1 })
        for (int dir : { 2, 3 })
        {
            assert(HgssWide::RowMove(false, from, dir, some) == 4);
            assert(HgssWide::RowMove(false, 4, dir, some, from) == from);
        }
    auto noMega = [](int i) { return i < 4; };
    for (int from = 0; from < 4; from++)
        for (int dir : { 2, 3 }) assert(HgssWide::RowMove(false, from, dir, noMega) == from);

    // The X menu's panel ends at the view's right edge, clear of the player in the middle; the Running Shoes
    // button is beside its foot at the panel's own scale, inside the view and with room for its line under it.
    for (float width : { 307.2f, 341.33f, 448.0f })
    {
        Scene menu;
        HgssWide::MenuPanel(menu, nullptr, width);
        const Element& p = menu.items.back();
        const float right = p.dx + p.sw * p.scale;
        assert(std::fabs(right - HgssWide::ViewR(width)) < 0.01f);
        assert(p.dx > 128 + 8 && (width < 341 || p.scale == 1));
        const HgssWide::ShoesPlace at = HgssWide::PlaceShoes(p, 38, 4.5f);
        assert(at.beside && at.bw == 74 && at.bh == 42 && at.scale == p.scale);
        assert(at.x > HgssWide::ViewL(width) && at.x + at.bw * at.scale < p.dx && at.y + at.bh * at.scale + 10 < 192);
    }
    // Under a panel of another width (the narrow views') it stays a bar as wide as the panel.
    Element narrowPanel = HgssWide::At(Crop(1, 0, 0, 170, 150), 10, 0, 0.8f);
    const HgssWide::ShoesPlace bar = HgssWide::PlaceShoes(narrowPanel, 38, 4.5f);
    assert(!bar.beside && bar.bw == 170 && bar.bh == 38 && bar.x == 10 && bar.scale == 0.8f);
    // The band under the battle: white from edge to edge, and its own edge over it, line under line without a gap.
    for (float width : { 307.2f, 341.33f, 448.0f })
    {
        Scene band;
        HgssWide::BattleBand(band, width);
        assert(band.items.size() == 4 && band.edgeFillFoot == 144 && band.items[0].dy == 144 && band.items[0].sh == 48);
        float y = 143;
        for (const Element& e : band.items)
        {
            assert(e.dx <= HgssWide::ViewL(width) && e.dx + e.sw * e.scale >= HgssWide::ViewR(width));
            if (&e == &band.items[0]) continue;
            assert(e.dy == y);
            y += e.sh * e.scale;
        }
        assert(y < 146); // (clear of the buttons)
    }
    // The party: the page whole and at the DS's own size in the middle, whatever message is on it and whichever card is
    // chosen (the third at the left, whose red outline ends where a taller message's box begins, once had the box cut
    // off), its edge colour on both sides, and the item's words only with a Pokemon picked.
    for (int box = 0; box < 3; box++)
        for (int chosen = -1; chosen < 6; chosen++)
        {
            std::vector<uint32_t> page(256 * 192, 0x8ADBDB), top(256 * 192, 0x384949);
            std::vector<uint8_t> panel(256 * 192, LAYER_BG0);
            auto fill = [](std::vector<uint32_t>& to, int x0, int y0, int x1, int y1, uint32_t c) {
                for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) to[y * 256 + x] = c;
            };
            for (int c = 0; c < 6; c++)
            {
                const int x = c & 1 ? 129 : 1, y = 14 + c / 2 * 48 + (c & 1) * 8;
                if (c == chosen) fill(page, x - 1, y - 2, x + 127, std::min(y + 35, 153), 0xFB2020);
                fill(page, x, y, x + 126, std::min(y + 34, 152), 0x009238);
            }
            fill(page, 0, 182, 256, 192, 0x49C3CB);
            const int y0 = box ? 146 : 162, x1 = box == 0 ? 198 : box == 1 ? 142 : 254;
            fill(page, 2, y0, x1, 190, 0x494141);
            fill(page, 5, y0 + 3, x1 - 3, 187, 0xFBFBFB);
            fill(page, 16, 165, 90, 180, 0x515159); // (its words)
            if (box < 2) fill(page, box ? 202 : 200, box ? 156 : 165, 254, 190, 0xFBC338);
            fill(top, 140, 154, 160, 162, 0xFBFBFB);
            fill(top, 132, 176, 200, 188, 0xFBFBFB);
            const ScreenImage both[2] = { { top.data(), panel.data() }, { page.data(), nullptr } };
            for (float width : { 307.2f, 341.33f, 448.0f, 683.0f })
            {
                const Scene sc = HgssWide::Party(both, width);
                assert(sc.items.size() == (box == 1 ? 5u : 2u));
                const Element &side = sc.items[0], &whole = sc.items[1];
                assert(side.screen == -1 && (side.keys[0] & 0xFFFFFF) == 0x49C3CB && side.dx <= -(width / 2 - 128) && side.dx + side.sw >= 128 + width / 2);
                assert(whole.screen == 1 && whole.sx == 0 && whole.sy == 0 && whole.sw == 256 && whole.sh == 192);
                assert(whole.dx == 0 && whole.dy == 0 && whole.scale == 1 && whole.stretchX == 1);
                // (The item's card between the message's box and QUIT.)
                for (size_t i = 2; i < sc.items.size(); i++)
                {
                    const Element& e = sc.items[i];
                    assert(e.dx >= 142 && e.dx + e.sw * e.scale * e.stretchX <= 200 && e.dy >= 152 && e.dy + e.sh * e.scale <= 190);
                }
            }
        }

    // The keyboard for names: its question over it, whole, and its background to both of the view's edges.
    {
        std::vector<uint32_t> top(256 * 192, 0), keys(256 * 192, 0xD3E349);
        const ScreenImage both[2] = { { top.data(), nullptr }, { keys.data(), nullptr } };
        for (float width : { 307.2f, 341.33f, 448.0f })
        {
            Scene sc;
            HgssWide::Naming(sc, both, width);
            const Element &back = sc.items[0], &question = sc.items[1], &page = sc.items.back();
            assert(back.screen == -1 && back.dy <= 0 && back.dy + back.sh >= page.dy);
            assert(question.screen == 0 && question.sy == 144 && question.sw == 256 && question.sh == 48 && question.dy >= -0.01f);
            assert(page.screen == 1 && page.sw == 256 && page.sh == 192 && question.dy + 48 * question.scale <= page.dy + 0.01f && page.dy + 192 * page.scale <= 192.01f);
            for (float x = 128 - width / 2 + 0.1f; x < 128 + width / 2; x += 0.5f)
            {
                bool covered = false;
                for (const Element& e : sc.items) covered |= e.screen == 1 && x >= e.dx && x < e.dx + e.sw * e.scale * e.stretchX;
                assert(covered);
            }
        }
        Scene narrow;
        HgssWide::Naming(narrow, both, 256);
        assert(narrow.items.empty());
    }

    // The opponent's party: under the lowest of the opponent's HP boxes, in trainer battles only.
    {
        std::vector<uint32_t> tp(256 * 192, 0x40A040), bp(256 * 192, 0xB08880);
        std::vector<uint8_t> tf(256 * 192, LAYER_3D), bf(256 * 192, LAYER_BG3);
        const ScreenImage battle[2] = { { tp.data(), tf.data() }, { bp.data(), bf.data() } };
        for (int foot : { 51, 60 })
        {
            for (int y = 20; y <= foot; y++)
                for (int x = 0; x < 110; x++) tf[y * 256 + x] = LAYER_OBJ;
            Scene wild;
            std::fill(bf.begin(), bf.end(), (uint8_t)LAYER_BG3);
            assert(!HgssWide::FoeParty(wild, battle, 341.33f) && wild.items.empty());
            for (int i = 0; i < 6; i++)
                for (int y = 6; y < 13; y++)
                    for (int x = 184 + 12 * i; x < 190 + 12 * i; x++) bf[y * 256 + x] = LAYER_OBJ;
            for (float width : { 307.2f, 341.33f, 448.0f })
            {
                Scene sc;
                assert(HgssWide::FoeParty(sc, battle, width) && sc.items.size() == 1);
                const Element& e = sc.items[0];
                assert(e.dy > foot + 1 && e.dy < foot + 4 && e.dx > HgssWide::ViewL(width) && e.sx + e.sw <= 256);
                assert(!(e.drop & LAYER_OBJ) && (e.drop & LAYER_BG3));
            }
            bf[20 * 256 + 200] = LAYER_OBJ; // (a button's own sprite under them is no matter; one among them is)
            Scene sc;
            assert(HgssWide::FoeParty(sc, battle, 341.33f));
            bf[2 * 256 + 200] = LAYER_OBJ;
            assert(!HgssWide::FoeParty(sc, battle, 341.33f));
        }
    }
    // A button's edge: darker than its face, the line inside it lighter, both of its own hue; grey stays grey.
    Element back;
    HgssWide::Rim(back, 0x2890C8);
    auto part = [](uint32_t c, int k) { return (int)((c >> k) & 0xFF); };
    for (int k : { 16, 8, 0 })
        assert(part(back.borderColor, k) < part(0x2890C8, k) && part(back.keys[0], k) > part(0x2890C8, k));
    assert(part(back.borderColor, 0) > part(back.borderColor, 8) && part(back.borderColor, 8) > part(back.borderColor, 16));
    HgssWide::Rim(back, 0x808080);
    assert(back.borderColor == 0x313131 && back.keys[0] == 0xCCCCCC);
    puts("ok");
}
