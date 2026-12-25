// frontend/scene_gen4battle.h -- written by tools/native/make_scene_gen4battle.py from main.cpp: do not edit, run it again.
//
// A Gen 4 battle (Platinum, HeartGold, SoulSilver) choosing a command or a move, as main.cpp's gen4BattleInput lays
// it out, for a program with no melonDS (the native games on libntr: tools/native/ntr_scenes.py). The state it reads
// in main.cpp is handed in by reference.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "dpptwide.h"
#include "hgsswide.h"
#include "merged.h"
#include "platinum.h"
#include "sm_buttons.h"
#include "ds_hack_profiles.h"
#include "gamecode.h"

struct Gen4BattleInput
{
    FuncWatch& funcWatch;
    PtFuncs& pt;
    uint32_t& frame;
    uint32_t& battleStripUntil;
    const std::string& gameCode;
    int& battleSel;
    bool& battleFightOnly;
    bool& battleMega;
    int& battleUnknown;

    Scene operator()(float viewWidth, const ScreenImage* screens)
    {
        Scene sc;
        sc.name = "battle";
        sc.items = { FullScreen(0) };
        sc.edgeFill = true;
        const uint32_t* b = screens[1].pixels;
        auto rgb = [&](int x, int y, int& r, int& g, int& bl) {
            uint32_t c = b[y * 256 + x];
            r = (c >> 16) & 0xFF; g = (c >> 8) & 0xFF; bl = c & 0xFF;
        };
        auto blue = [&](int x, int y) { int r, g, bl; rgb(x, y, r, g, bl); return bl > 150 && r < 110 && g > 90 && g < 200 && bl > r + 60; };
        auto red = [&](int x, int y) { int r, g, bl; rgb(x, y, r, g, bl); return r > 180 && g < 120 && bl < 120; };
        auto orange = [&](int x, int y) { int r, g, bl; rgb(x, y, r, g, bl); return r > 180 && g > 110 && g < 200 && bl < 110; };
        // A button's outline: dark grey (65), or mid grey (178, then 138) for the few frames a press
        // flashes the button white and then a pale tint. (Never the touch screen's background:
        // white, or light green in grass.)
        auto edge = [&](int x, int y) {
            int r, g, bl;
            rgb(x, y, r, g, bl);
            return std::max({ r, g, bl }) - std::min({ r, g, bl }) < 16 && r < 200;
        };
        auto lit = [&](int x, int y) { int r, g, bl; rgb(x, y, r, g, bl); return r > 160 && g > 160 && bl > 160; };
        auto megaFace = [&](int x, int y) {
            int r, g, bl;
            rgb(x, y, r, g, bl);
            return blue(x, y) || (bl > 230 && g > 190 && r > 100);
        };
        // (Platinum's first battle has FIGHT alone: no Bag, no running, no party yet.)
        // (Platinum: which panel the battle drew last, when known. Its "Use next Pokemon?" is a
        // red bar on top like the first battle's FIGHT, with RUN below it in neither colour.)
        const int ptPanel = pt.on ? pt.BattlePanel(funcWatch) : 0;
        // (Diamond and Pearl: the panel drawn last alone, their colours unchecked against these.)
        const bool dpShown = pt.dp && !ScreenBlank(screens[1].pixels);
        battleFightOnly = pt.dp ? dpShown && ptPanel == 2
                                : pt.on && (ptPanel == 0 || ptPanel == 2) &&
                                  red(128, 60) && !orange(40, 160) && !blue(128, 166) && !blue(40, 166);
        // HeartGold and SoulSilver flash a pressed command button white then a pale tint for ~6
        // frames while the other buttons stay in their normal colours. Recognising that press
        // flash keeps the command strip alive right up to the panel swap instead of blinking to
        // an empty strip.
        const bool fightFlash = !pt.on && !red(128, 60) && lit(128, 60) && edge(128, 40);
        const bool bagFlash = !pt.on && !orange(40, 160) && lit(40, 160) && edge(40, 145);
        const bool runFlash = !pt.on && !blue(128, 166) && (lit(128, 166) || megaFace(128, 166)) && edge(128, 153);
        const int hgCmdNorm = (red(128, 60) ? 1 : 0) + (orange(40, 160) ? 1 : 0) + (blue(128, 166) ? 1 : 0);
        const bool hgCmd = !pt.on && hgCmdNorm >= 2 && (red(128, 60) || fightFlash) &&
                           (orange(40, 160) || bagFlash) && (blue(128, 166) || runFlash);
        const bool cmd = pt.dp ? (dpShown && ptPanel == 1) || battleFightOnly
                               : pt.on ? ((red(128, 60) && orange(40, 160) && blue(128, 166) && ptPanel != 4) || battleFightOnly)
                                       : hgCmd;
        // HG-Engine (Heartfelt Gold and the other HeartGold and SoulSilver hacks built on it): when
        // the Pokemon can Mega Evolve, the move list's CANCEL bar is shorter (it ends at x 174) and
        // a button with the Mega Evolution symbol takes the rest of its row (x 177-246, y 153-191;
        // touched at x 176-247, y 152-191). It is CANCEL's blue, but its middle, where (216, 166)
        // was read, is the symbol (a sprite, in greys): the move list was not recognised and the
        // whole touch screen was pasted over the battle instead (battle-menu). For a few frames
        // after a press the button flashes white, then pale blue, while the move list stays up.
        // Between the two buttons are their outlines (edge), CANCEL's at x 173-174 and the
        // button's at 177-178, round two pixels of the touch screen's background (x 175-176):
        // those outlines tell this row from a whole CANCEL bar, blue there (or flashing white or
        // pale blue, never grey). (The background itself did not: light green in grass, it is
        // white in a building's battles, the Gyms' among them, the white the button flashes, so
        // the move list went unrecognised there.)
        auto bar = [&](int x) { return blue(x, 166) && (pt.on || edge(x, 153)); };
        auto barFlash = [&](int x) { return !pt.on && (blue(x, 166) || megaFace(x, 166) || lit(x, 166)) && edge(x, 153); };
        const bool megaButton = !pt.on && (blue(40, 166) || barFlash(40)) && (blue(128, 166) || barFlash(128)) &&
                                edge(174, 166) && edge(177, 166) && megaFace(186, 166) && megaFace(238, 166);
        // (HeartGold and SoulSilver: a button along the bottom, the move list's CANCEL bar or the commands' RUN, has
        // its outline across row 153, above its blue (dark grey, or mid grey while a press flashes it). The touch
        // screen's own background can be that blue too: in the Elite Four's Will's room it is blue all over
        // (65, 121, 154), and between the choices, with no buttons on it, it was taken for the move's targets and
        // shown whole beside the battle the whole time, and for the move list before that.)
        // A move's targets in a double battle (HeartGold, SoulSilver and the hacks built on them, as Heartfelt
        // Gold): the same CANCEL bar along the bottom as the move list, over buttons of one colour (the
        // Pokémon: the other side's orange, those the move cannot reach grey) where a move's button is white
        // where its name is. It was taken for the move list, and the strip showed those buttons cut and one of
        // them as chosen, a move that hits both of the other side's Pokémon among them. It is shown whole, as a
        // card (battle-menu, below). (The first button's name area, left of the name and above and below its
        // letters, is read: the background above the button is the room's own colour, white in a building, blue in
        // Will's room, and was not a move's. A pressed button flashes white for a few frames.)
        auto light = [&](int x, int y) { int r, g, bl; rgb(x, y, r, g, bl); return r > 200 && g > 200 && bl > 200; };
        const bool moveFace = light(16, 34) && light(16, 46);
        const bool targets = !pt.on && !cmd && bar(40) && bar(128) && !moveFace;
        const bool cancelFlash = !pt.on && !cmd && moveFace && edge(16, 25) &&
                                 barFlash(40) && barFlash(128) && (barFlash(216) || megaButton) && !blue(128, 166);
        const bool moves = pt.dp ? dpShown && ptPanel == 3
                                 : !cmd && !targets && ptPanel != 4 &&
                                   ((bar(40) && bar(128) && (blue(216, 166) || megaButton)) || cancelFlash);
        battleMega = moves && megaButton;
        // The Yes / No panel (battle-yesno, below): red above blue. It is read above the labels,
        // whose letters can be where it was read before ("Switch Pokemon" has one at (128, 64): in
        // the Switch battle style that question went unrecognised, and the whole touch screen was
        // pasted over the battle). A press flashes its button white and then a pale tint for a few
        // frames, in a grey outline, the other unchanged.
        const bool yes = red(128, 50) || red(128, 64), no = blue(128, 124) || blue(128, 136);
        const bool yesNo = !pt.dp && !bar(128) && !orange(40, 160) &&
                           ((yes && no) || (yes && lit(128, 124) && edge(128, 112)) || (no && lit(128, 50) && edge(128, 40)));
        const bool idle = ScreenBlank(screens[1].pixels) || (!bar(128) && !red(128, 60) && !cmd && !moves);
        battleUnknown = (cmd || moves || idle || yesNo) ? 0 : battleUnknown + 1;
        // (Another of Platinum's panels, known for what it is: the touch screen shown at once.)
        if (ptPanel == 4 && !cmd && !moves && !ScreenBlank(screens[1].pixels)) battleUnknown = std::max(battleUnknown, 20);
        // Only hold the strip between commands and moves (FIGHT or B/CANCEL), never after BAG,
        // POKeMON, RUN, or choosing a move so battle messages and submenus appear immediately.
        if (pt.on)
        {
            if (cmd) battleStripUntil = frame + 20;
            else if (moves || idle) battleStripUntil = 0;
        }
        else
        {
            if (fightFlash || cancelFlash) battleStripUntil = frame + 18;
            else if (bagFlash || runFlash) battleStripUntil = 0;
            else if (cmd || moves) { /* keep any pending hold set by A on FIGHT or B on CANCEL */ }
            else if (ScreenBlank(screens[1].pixels)) battleStripUntil = 0;
        }
        const float L = 128 - viewWidth / 2;
        auto put = [&](int sx, int sy, int sw, int sh, float x, float y, float scale) {
            sc.items.push_back({ 1, sx, sy, sw, sh, x, y, scale, 0, 255, false });
        };
        // Diamond, Pearl and Platinum on a wide view: the buttons in the band under the battle (dpptwide.h), told by
        // where they are on the touch screen rather than by their colours, which are not the same in the three.
        if (pt.on && DpptWide::Wide(viewWidth) && screens[1].flags)
        {
            const DpptWide::Panel panel = DpptWide::PanelUp(screens[1]);
            const bool commands = panel == DpptWide::COMMANDS || (panel == DpptWide::FIGHT_ALONE && ptPanel != 4);
            if (!commands || !SmButtons::S().on)
            {
                battleFightOnly = panel == DpptWide::FIGHT_ALONE && ptPanel != 4;
                battleMega = false;
                if (DpptWide::Battle(sc, screens, viewWidth, pt.dp, panel, commands, battleSel, battleFightOnly, frame, battleStripUntil, battleUnknown)) return sc;
            }
        }
        if (cmd || moves || frame < battleStripUntil)
        {
            // (Neither: the panel without buttons, while the next ones slide in.)
            sc.name = cmd ? "battle-cmd" : moves ? "battle-moves" : "battle-strip";
            // The bottom band of the view (y 144-191, the message box's rows, below the
            // player's HP box which the wide battle moves to the right edge and which ends
            // at y 139) in two halves: the message box ("What will X do?") in the left half,
            // the buttons in the right half, so that the player's Pokemon and the message
            // stay in sight. (HeartGold and SoulSilver on a wide view: the buttons alone in one
            // row across the band, on the touch screen's own background: `row`, below.) The box is its left part (the text ends by x 146 with the
            // longest name) closed with a mirrored copy of its left edge; the buttons keep
            // the touch screen's arrangement: FIGHT above BAG, RUN and POKeMON; the four
            // moves two by two.
            const float bandY = 144, bandH = 48, viewL = 128 - viewWidth / 2, viewR = 128 + viewWidth / 2;
            // (Another language's message is longer: "¿Qué debería hacer CHIMCHAR?" ends near x 232, so
            // its box takes up to 60% of the view and the buttons the rest.)
            const bool translated = !DsHackProfiles::Find(gameCode) && BaseGameCode(gameCode) != gameCode;
            // A narrow view (4:3, 3:2: under 300 wide) has no room for the message beside the
            // buttons: the buttons take the whole band, the message (the question they answer)
            // left out. Both Pokemon and both HP boxes stay in sight, which the touch screen's
            // panel over the lower left covered there (GitHub #54, #67).
            // BATTLE BUTTONS: SUN AND MOON: the command buttons in Sun and Moon's proportions (1025
            // wide to 375 high) at the band's right end, the message box in the rest of it (on a
            // narrow view too, where there is room for it beside them).
            // (The message keeps at least 150, where the longest "What will ... do?" ends; the buttons
            // are made smaller to fit beside it, and where that leaves them under 80 wide the message
            // goes, as on STRIP's narrow view.)
            const bool sunMoon = cmd && SmButtons::S().on;
            const float smWant = (bandH - 6) * 1025.0f / 375;
            const int smRest = std::max(150, (int)(viewWidth - smWant - 18));
            // HeartGold and SoulSilver: the whole band for the buttons, near the size they have on
            // the touch screen, on that screen's background (hgsswide.h).
            const bool row = !sunMoon && HgssWide::RowLayout(pt.on, viewWidth);
            const bool narrow = row || (sunMoon ? viewWidth - smRest - 18 < 80 : viewWidth < 300);
            const int edgeW = narrow ? 0 : 10, half = (int)(viewWidth / 2) - edgeW;
            const int boxW = narrow ? 0 : sunMoon ? std::min(246, smRest)
                : std::min(246, translated ? std::max(half, std::min(240, (int)(viewWidth * 0.6f) - edgeW)) : half);
            if (!narrow)
            {
                sc.items.push_back({ 0, 0, 144, boxW, 48, viewL, bandY, 1.0f, 0, 255, false });
                Element boxEdge = { 0, 0, 144, edgeW, 48, viewL + boxW, bandY, 1.0f, 0, 255, false };
                boxEdge.flipX = true;
                sc.items.push_back(boxEdge);
            }
            const float panelX = viewL + boxW + edgeW, panelY = bandY, panelR = viewR, panelB = bandY + bandH;
            // (The margins leave room for the outlines, which are drawn outside each button: the
            // chosen one's red outline stays inside the half, clear of the scene above.)
            const bool hgssStyle = !pt.on;
            const float panelW = panelR - panelX, panelH = panelB - panelY, pad = hgssStyle ? 2.5f : 3.0f, gap = 4.0f;
            // (The band's own colour around the message box.)
            if (row)
            {
                HgssWide::BattleBand(sc, viewWidth);
                HgssWide::FoeParty(sc, screens, viewWidth);
            }
            else sc.items.push_back(FillRect(panelX, panelY, (int)std::ceil(panelW) + 1, (int)panelH, 0x202020));
            // Each button's outline is drawn around the item listed here for it (in the order
            // of battleSel).
            std::vector<size_t> outlined;
            struct BtnBox { float x, y, w, h; size_t backIdx; };
            std::vector<BtnBox> hgssBoxes;
            // The buttons fill the half: FIGHT, BAG and RUN from its left (after the message
            // box) and POKeMON to the right edge of the view, the chosen one's outline on it;
            // the moves the same width.
            const float innerX = panelX + pad, innerW = hgssStyle ? (panelW - 2 * pad) : (panelW - pad - 16 / 8.0f);
            const float rowH = (panelH - 2 * pad - gap) / 2, rowY = panelY + pad, row2Y = rowY + rowH + gap;
            auto fillBox = [&](float rx, float ry, float rw, float rh, uint32_t col, float radius = 0.0f) {
                Element e = FillRect(rx, ry, 1000, std::max(1, (int)std::lround(1000 * rh / rw)), col);
                e.scale = rw / 1000;
                e.borderRadius = radius;
                sc.items.push_back(e);
                return sc.items.size() - 1;
            };
            // A button cut from the touch screen (sx, sy, sw x sh) drawn dw wide and rowH
            // high: its label (lx0..lx1, everything that is not plain) stays as it is, and
            // the plain columns tileX..tileX+tileW (the button is one colour across there)
            // are repeated on both sides of it to fill the width. A dark rectangle under it
            // carries its outline.
            struct Cut { int sx, sy, sw, sh, lx0, lx1, tileX, tileW; };
            // (Beside the Mega Evolution button a move can have less room than its button: it is
            // drawn narrower to fit, rather than over its neighbours.)
            bool narrowToFit = false;
            // (FIGHT: its label is drawn in the middle of the button's width whatever the width; see below.)
            bool centreLabel = false;
            auto button = [&](const Cut& c, float dx, float dy, float dw, uint8_t drop) {
                auto rowColour = [&](int y) {
                    uint32_t flat = 0;
                    int bestN = 0;
                    for (int x = c.tileX; x < c.tileX + c.tileW; x++)
                    {
                        const uint32_t col = b[y * 256 + x] & 0xFFFFFF;
                        int n = 0;
                        for (int x2 = c.tileX; x2 < c.tileX + c.tileW; x2++)
                            if ((b[y * 256 + x2] & 0xFFFFFF) == col) n++;
                        if (n > bestN) { bestN = n; flat = col; }
                    }
                    return flat;
                };
                if (hgssStyle)
                {
                    // Authentic HGSS command button: dark charcoal rounded outer border (#383838),
                    // crisp white rounded inner bevel (#FBFBFB), glossy two-tone rounded face read
                    // live from the touch screen, and the crisp DS label centred on top.
                    const size_t bi = fillBox(dx, dy, dw, rowH, 0xFBFBFB, 2.2f);
                    sc.items[bi].border = true;
                    sc.items[bi].borderColor = 0x383838;
                    sc.items[bi].borderWidth = 8;
                    hgssBoxes.push_back({ dx, dy, dw, rowH, bi });
                    const float bevel = 0.6f;
                    const float ix = dx + bevel, iy = dy + bevel, iw = dw - 2 * bevel, ih = rowH - 2 * bevel;
                    const float r = 1.6f;
                    uint32_t flatRow[64];
                    const int rows = std::min(c.sh, 64);
                    for (int y = 0; y < rows; y++) flatRow[y] = rowColour(c.sy + y);
                    const uint32_t topCol = flatRow[std::min(1, rows - 1)];
                    const uint32_t botCol = flatRow[std::max(0, rows - 2)];
                    int hy0 = rows, hy1 = -1;
                    for (int y = 0; y < rows; y++)
                    {
                        if (flatRow[y] != topCol && hy0 == rows) hy0 = y;
                        if (flatRow[y] != botCol) hy1 = y;
                    }
                    fillBox(ix, iy, iw, ih, botCol, r);
                    if (topCol != botCol && hy0 < rows)
                    {
                        const float midY = std::clamp((float)hy0 / rows, 0.2f, 0.72f) * ih;
                        fillBox(ix, iy, iw, std::min(ih - r, midY + r + 0.5f), topCol, r);
                        const float rowStep = ih / rows;
                        for (int y = hy0; y <= std::min(hy1, rows - 1); y++)
                        {
                            const float ty = iy + y * rowStep;
                            if (ty < iy + r || ty + rowStep > iy + ih - r) continue;
                            fillBox(ix, ty, iw, rowStep + 0.35f, flatRow[y], 0.0f);
                        }
                    }
                    int lx0 = c.lx0, lx1 = c.lx1;
                    {
                        auto plain = [&](int x) {
                            for (int y = 0; y < rows; y++)
                                if ((b[(c.sy + y) * 256 + x] & 0xFFFFFF) != flatRow[y]) return false;
                            return true;
                        };
                        const int end = c.sx + c.sw;
                        int a = c.tileX + c.tileW;
                        while (a < end && plain(a)) a++;
                        int rr = end - 1;
                        while (rr > a && !plain(rr)) rr--;
                        int e = rr;
                        while (e > a && plain(e)) e--;
                        if (a < end && rr > a && e >= a && e < rr)
                        {
                            lx0 = std::min(lx0, a);
                            lx1 = std::max(lx1, e + 1);
                        }
                    }
                    const float scl = ih / c.sh;
                    const float maxW = iw - 2 * r;
                    const float lw = (lx1 - lx0) * scl;
                    put(lx0, c.sy, lx1 - lx0, c.sh, ix + (iw - std::min(lw, maxW)) / 2, iy, scl);
                    sc.items.back().drop = drop;
                    if (lw > maxW) sc.items.back().stretchX = maxW / lw;
                    // Invisible full-button touch area so clicking anywhere inside the button works.
                    Element touch = { 1, c.sx, c.sy, c.sw, c.sh, dx, dy, rowH / c.sh, 0, 0, false };
                    touch.stretchX = dw / c.sw / touch.scale;
                    sc.items.push_back(touch);
                    return;
                }
                const float scl = rowH / c.sh;
                // (Sized exactly, not to whole base pixels, so that the edges of buttons
                // above one another line up.)
                Element backing = FillRect(dx, dy, 1000, (int)std::lround(1000 * rowH / dw), 0x101218);
                backing.scale = dw / 1000;
                outlined.push_back(sc.items.size());
                sc.items.push_back(backing);
                auto piece = [&](int sx, int sw, float x) {
                    put(sx, c.sy, sw, c.sh, x, dy, scl);
                    sc.items.back().drop = drop;
                };
                // (A button narrower than its cut: beside the wider message box of a translated game, as
                // in Spanish Platinum, where FIGHT was drawn at its full width, over the buttons beside
                // it, its unshaded ends showing past its outline. It is drawn as a wide one is, its
                // colours across its width and its label in the middle, without the plain ends, the
                // label narrowed only if it is wider still.)
                const bool tight = dw < c.sw * scl - 0.5f;
                if (!centreLabel && dw <= c.sw * scl + 0.5f && (!tight || narrowToFit))
                {
                    piece(c.sx, c.sw, dx + (dw - c.sw * scl) / 2);
                    if (narrowToFit && dw < c.sw * scl)
                    {
                        sc.items.back().dx = dx;
                        sc.items.back().stretchX = dw / (c.sw * scl);
                    }
                    return;
                }
                // The label as drawn, in whatever language the game is: from the first column after
                // the plain ones that is not plain to the last before the plain columns at the right
                // end, measured on the button itself each time. The cuts were measured on one
                // language's labels; a wider label in another was split, its ends drawn at the ends
                // of the button. The cut's own range is kept as the least, so a label that fits it
                // is drawn as before.
                int lx0 = c.lx0, lx1 = c.lx1;
                {
                    uint32_t flatRow[64];
                    const int rows = std::min(c.sh, 64);
                    for (int y = 0; y < rows; y++) flatRow[y] = rowColour(c.sy + y);
                    auto plain = [&](int x) {
                        for (int y = 0; y < rows; y++)
                            if ((b[(c.sy + y) * 256 + x] & 0xFFFFFF) != flatRow[y]) return false;
                        return true;
                    };
                    const int end = c.sx + c.sw;
                    int a = c.tileX + c.tileW;
                    while (a < end && plain(a)) a++;
                    int r = end - 1;
                    while (r > a && !plain(r)) r--; // (past the right end's rounded edge)
                    int e = r;
                    while (e > a && plain(e)) e--;
                    if (a < end && r > a && e >= a && e < r)
                    {
                        lx0 = std::min(lx0, a);
                        lx1 = std::max(lx1, e + 1);
                    }
                }
                for (int y0 = c.sy; y0 < c.sy + c.sh;)
                {
                    const uint32_t col = rowColour(y0);
                    int y1 = y0 + 1;
                    while (y1 < c.sy + c.sh && rowColour(y1) == col) y1++;
                    const float top = (y0 - c.sy) * scl;
                    const float bottom = y1 < c.sy + c.sh ? (y1 - c.sy) * scl + 0.5f : rowH;
                    Element body = FillRect(dx, dy + top, 1000, (int)std::lround(1000 * (bottom - top) / dw), col);
                    body.scale = dw / 1000;
                    sc.items.push_back(body);
                    y0 = y1;
                }
                if (!centreLabel && !tight)
                {
                    piece(c.sx, lx0 - c.sx, dx);
                    piece(lx1, c.sx + c.sw - lx1, dx + dw - (c.sx + c.sw - lx1) * scl);
                }
                piece(lx0, lx1 - lx0, dx + (dw - (lx1 - lx0) * scl) / 2);
                if (tight && (lx1 - lx0) * scl > dw)
                {
                    sc.items.back().dx = dx;
                    sc.items.back().stretchX = dw / ((lx1 - lx0) * scl);
                }
            };
            auto partyBalls = [&](float partyX, float partyW, float partyY, float partyH) {
                // The party: the balls on the touch screen's top row (a ball for each
                // Pokemon, a grey dot for an empty place; sprites, taken without their
                // background), three over three with room between them. Each is cut on its
                // own, 19 pixels apart from x 3 (both games; cutting three at a time put the
                // second three a pixel off and clipped their tops; the outer pixel all round is
                // left out, part of the outline anyway), and drawn without its dark
                // outline (0x383030 in Platinum, 0x414141 in SoulSilver), which showed as a
                // grey ring on the panel: the panel shows through it instead.
                const uint8_t drop = LAYER_BG0 | LAYER_BG1 | LAYER_BG2 | LAYER_BG3 | LAYER_BACKDROP;
                // (The ball of the Pokemon whose turn it is rocks from side to side, up to 4 pixels
                // out of its place: cut to its place alone, it lost that side. The cut takes the
                // columns between it and the next ball while the ball is in them. In HGSS
                // the whole animation fits in rows 5–21. The game's Fight cursor is also a
                // sprite and can reach row 22, directly below the first ball.)
                auto putBall = [&](int i, int size, float x, float y, float scale) {
                    const uint8_t* fl = screens[1].flags;
                    if (row && fl)
                    {
                        // (More than one rocks in a double battle or with low HP, up against each other: cut between
                        // two balls where there is least of either, near the middle of the gap between their places.)
                        auto between = [&](int k) {
                            const int mid = 4 + 19 * k + 17;
                            if (k < 0) return 0;
                            if (k > 4) return mid + 4;
                            int best = mid, least = 99;
                            for (int d : { 0, 1, -1, 2, -2, 3, -3, 4, -4, 5, -5 })
                            {
                                int n = 0;
                                for (int cy = 5; cy < 5 + size; cy++) n += LayerClass(fl[cy * 256 + mid + d]) == LAYER_OBJ;
                                if (n < least) { least = n; best = mid + d; }
                            }
                            return best;
                        };
                        const int a = between(i - 1), z = between(i);
                        put(a, 5, z - a, size, x + (a - 4 - 19 * i) * scale, y, scale);
                        return;
                    }
                    const int x0 = 4 + 19 * i, gapW = 19 - size;
                    const int rowPad = hgssStyle ? 0 : 2;
                    auto column = [&](int cx) {
                        if (!fl || cx < 0 || cx > 255) return false;
                        for (int cy = 5 - rowPad; cy < 5 + size + rowPad; cy++)
                            if (LayerClass(fl[cy * 256 + cx]) == LAYER_OBJ) return true;
                        return false;
                    };
                    // (Moved right: its first column is empty. Moved left: its last one.)
                    auto movedRight = [&](int k) { return k >= 0 && k < 6 && !column(4 + 19 * k) && column(4 + 19 * k + size); };
                    auto movedLeft = [&](int k) { return k >= 0 && k < 6 && !column(4 + 19 * k + size - 1) && column(4 + 19 * k - 1); };
                    int left = 0, right = 0;
                    if (movedLeft(i) && !movedRight(i - 1))
                        while (left < gapW && column(x0 - left - 1)) left++;
                    if (movedRight(i))
                        while (right < gapW && column(x0 + size + right)) right++;
                    const int rows = left || right ? rowPad : 0;
                    put(x0 - left, 5 - rows, size + left + right, size + 2 * rows, x - left * scale, y - rows * scale, scale);
                };
                const float ball = 17, ballGapX = 4, ballGapY = 4; // (source pixels)
                const float ps = std::min(partyW / (3 * ball + 2 * ballGapX), (partyH - 1) / (2 * ball + ballGapY));
                const float px = partyX + (partyW - (3 * ball + 2 * ballGapX) * ps) / 2;
                const float py = partyY + (partyH - (2 * ball + ballGapY) * ps) / 2;
                for (int i = 0; i < 6; i++)
                {
                    putBall(i, (int)ball, px + (i % 3) * (ball + ballGapX) * ps, py + (i / 3) * (ball + ballGapY) * ps, ps);
                    sc.items.back().drop = drop;
                    if (row) continue; // (on the touch screen's own background: with their outlines, as there)
                    sc.items.back().keys[0] = 0x383030;
                    sc.items.back().keys[1] = 0x414141;
                }
            };
            auto megaCell = [&](float mx, float my, float mw, float mh) {
                // The Mega Evolution button (battleSel 4): its colours top to bottom over the
                // height of the cell (a plain column of its inside, x 185, y 157-191: blue,
                // darker towards the bottom, as the moves are; white, then pale blue, for a
                // moment after it is pressed), with its symbol in the middle. The symbol is a
                // sprite (x 204-221, y 164-181, its outline included), taken without the button
                // under it; pressing the button changes it to the coloured one that says the
                // Pokemon will Mega Evolve.
                const size_t bi = fillBox(mx, my, mw, mh, 0xFBFBFB, 2.2f);
                sc.items[bi].border = true;
                sc.items[bi].borderColor = 0x303030;
                sc.items[bi].borderWidth = 8;
                hgssBoxes.push_back({ mx, my, mw, mh, bi });
                const float bevel = 0.6f;
                const float ix = mx + bevel, iy = my + bevel, iw = mw - 2 * bevel, ih = mh - 2 * bevel;
                const int top = 157, bottom = 192, colX = 185;
                const uint32_t topCol = b[top * 256 + colX] & 0xFFFFFF;
                const uint32_t botCol = b[(bottom - 1) * 256 + colX] & 0xFFFFFF;
                if (row) HgssWide::Rim(sc.items[bi], topCol);
                fillBox(ix, iy, iw, ih, botCol, 1.6f);
                if (topCol != botCol)
                    fillBox(ix, iy, iw, ih * 0.54f, topCol, 1.6f);
                const float k = ih / (bottom - top);
                for (int y0 = top; y0 < bottom;)
                {
                    const uint32_t col = b[y0 * 256 + colX] & 0xFFFFFF;
                    int y1 = y0 + 1;
                    while (y1 < bottom && (b[y1 * 256 + colX] & 0xFFFFFF) == col) y1++;
                    const float t = (y0 - top) * k, end = y1 < bottom ? (y1 - top) * k + 0.5f : ih;
                    if (t >= 1.6f && end <= ih - 1.6f)
                        fillBox(ix, iy + t, iw, end - t, col, 0.0f);
                    y0 = y1;
                }
                // (Touched anywhere in the cell: the button's inside, x 181-242, y 157-191,
                // laid over it and not drawn, so a click beside the symbol presses it too.)
                Element touch = { 1, 181, 157, 62, 35, mx, my, mh / 35, 0, 0, false };
                touch.stretchX = mw / 62 / touch.scale;
                sc.items.push_back(touch);
                const float s = std::min({ (mw - 6) / 22, (mh - 6) / 22, 1.5f });
                put(202, 162, 22, 22, mx + (mw - 22 * s) / 2, my + (mh - 22 * s) / 2, s);
                sc.items.back().drop = LAYER_BG0 | LAYER_BG1 | LAYER_BG2 | LAYER_BG3 | LAYER_BACKDROP;
            };
            if (cmd && SmButtons::S().on)
            {
                // BATTLE BUTTONS: SUN AND MOON (sm_buttons.h): FIGHT across the top, POKeMON, BAG
                // and RUN under it, in the room the buttons and the party take; each over its game
                // button (FIGHT's the whole upper part of the touch screen). Platinum's first battle:
                // FIGHT alone.
                static const int hgTouch[SmButtons::COUNT][4] = { { 30, 40, 196, 90 }, { 182, 151, 68, 34 }, { 6, 152, 66, 34 }, { 94, 158, 68, 34 } };
                static const int ptTouch[SmButtons::COUNT][4] = { { 39, 40, 178, 90 }, { 188, 154, 56, 33 }, { 12, 154, 56, 33 }, { 100, 162, 56, 30 } };
                // (Sun and Moon's proportions: lower, in the band's middle, where the room is narrower.)
                const float bandRoom = 2 * rowH + gap, smWide = std::min(innerW, bandRoom * 1025.0f / 375), smH = smWide * 375 / 1025;
                SmButtons::Draw(sc, innerX + innerW - smWide, rowY + (bandRoom - smH) / 2, smWide, smH, pt.on ? ptTouch : hgTouch, battleFightOnly);
            }
            else if (cmd && row)
            {
                // FIGHT, BAG, RUN and POKeMON in one row, all four of one shape: the same height,
                // the darker half beginning at the same line and the words, as large as on the touch
                // screen, on one line; FIGHT the widest. (There each has its own size and place, and cut out
                // as they are they did not match beside one another.) Their colours are read off the
                // game's buttons, so a press flashes them as it does there. The party is at the
                // right end.
                struct Command { int sx, sy, sw, sh, plain, x0, x1, base; }; // (base: the row its word stands on)
                static const Command commands[4] = { { 30, 45, 196, 79, 40, 41, 216, 88 }, { 7, 149, 66, 39, 11, 13, 69, 174 },
                                                     { 183, 149, 66, 39, 187, 189, 246, 173 }, { 95, 157, 66, 35, 99, 101, 156, 181 } };
                const float room = innerW - 4 * gap, party = std::clamp(room * 0.145f, 40.0f, 60.0f), all = room - party;
                const float fightW = all * 0.34f, bagW = all * 0.21f, partyBtnW = all - fightW - 2 * bagW; // (RUN as BAG)
                const float by = panelY + 3.5f, bh = panelH - 7;
                auto command = [&](const Command& c, float bx, float bw) {
                    const size_t bi = fillBox(bx, by, bw, bh, 0xFBFBFB, 2.2f);
                    sc.items[bi].border = true;
                    sc.items[bi].borderWidth = 8;
                    hgssBoxes.push_back({ bx, by, bw, bh, bi });
                    // Its colours from top to bottom: the light half, a step or two of shading, the dark half.
                    std::vector<uint32_t> cols;
                    for (int y = c.sy; y < c.sy + c.sh; y++)
                    {
                        const uint32_t v = b[y * 256 + c.plain] & 0xFFFFFF;
                        if (cols.empty() || cols.back() != v) cols.push_back(v);
                    }
                    HgssWide::Rim(sc.items[bi], cols.front());
                    const float bevel = 0.6f, ix = bx + bevel, iy = by + bevel, iw = bw - 2 * bevel, ih = bh - 2 * bevel;
                    const float split = std::floor(ih * 0.54f);
                    fillBox(ix, iy, iw, ih, cols.back(), 1.6f);
                    if (cols.size() > 1) fillBox(ix, iy, iw, split, cols.front(), 1.6f);
                    for (size_t k = 1; k + 1 < cols.size() && k < 3; k++) fillBox(ix, iy + split + 2 * (k - 1.0f) - 1, iw, 2.2f, cols[k], 0);
                    int x0, x1;
                    // (From row base - 19, or higher where FIGHT's icon is taller: Mega Ampharos's was cut flat.)
                    int first = c.base - 19;
                    while (c.base - first < (int)split + 4 && HgssWide::Extent(screens[1], c.x0, c.x1, first - 1, first, c.plain, x0, x1)) first--;
                    if (HgssWide::Extent(screens[1], c.x0, c.x1, first, c.base + 2, c.plain, x0, x1))
                    {
                        const float w = std::min((float)(x1 + 1 - x0), iw - 4);
                        Element word = HgssWide::Across(Crop(1, x0, first, x1 + 1 - x0, c.base + 2 - first), ix + (iw - w) / 2, iy + split + 5 - (c.base - first), w);
                        for (size_t k = 0; k < cols.size() && k < 4; k++) word.keys[k] = cols[k];
                        sc.items.push_back(word);
                    }
                    // (Not drawn: a touch anywhere on it touches the game's button.)
                    sc.items.push_back(HgssWide::Across(Crop(1, c.sx, c.sy, c.sw, c.sh), bx, by, bw, bh / c.sh));
                    sc.items.back().alpha = 0;
                };
                // (Listed in the order of battleSel; RUN stands before POKeMON.)
                command(commands[0], innerX, battleFightOnly ? all + 3 * gap : fightW);
                if (!battleFightOnly)
                {
                    command(commands[1], innerX + fightW + gap, bagW);
                    command(commands[2], innerX + fightW + 2 * bagW + 3 * gap, partyBtnW);
                    command(commands[3], innerX + fightW + bagW + 2 * gap, bagW);
                }
                partyBalls(innerX + all + 4 * gap, party, by, bh);
            }
            else if (cmd)
            {
                // FIGHT above BAG and RUN, as wide as the two; the party beside it, above
                // POKeMON. Each button is the coloured inside of the touch screen's button
                // with its label, cut to the same height (the buttons are one colour across,
                // apart from the label).
                static const Cut cuts[4] = { { 30, 60, 196, 34, 80, 147, 33, 4 }, { 6, 152, 66, 34, 30, 51, 9, 4 },
                                             { 182, 151, 68, 34, 192, 241, 185, 4 }, { 94, 158, 68, 34, 118, 139, 97, 4 } };
                // (Platinum's buttons are shaded towards their edges: their flat insides only. The
                // label is all of it but the plain columns at each end, as "BOLSA" and "HUIR" in
                // Spanish Diamond are wider than "BAG" and "RUN" and were split across the button.)
                static const Cut ptCuts[4] = { { 39, 64, 178, 34, 54, 202, 50, 4 }, { 12, 154, 56, 33, 18, 62, 14, 4 },
                                               { 188, 154, 56, 33, 192, 240, 188, 4 }, { 100, 162, 56, 30, 106, 150, 102, 4 } };
                const Cut* cut = pt.on ? ptCuts : cuts;
                const float cellW = (innerW - 2 * gap) / 3;
                // FIGHT's label, the Pokemon's icon and the word, in the middle of the button. The
                // game puts the word in the middle of its tall button and the icon left of it, so
                // the two together are left of the middle and above it: cut to the strip's height
                // the label stood left of centre and against the top edge, which the outline round
                // the chosen button made plain. The cut's rows are centred on the label (wherever
                // the icon reaches: everything on the button that is not its colour of that row)
                // and the label is drawn in the middle of the button's width, over its colours.
                Cut fight = cut[0];
                if (!pt.on)
                {
                    int x0 = 256, x1 = -1, y0 = 192, y1 = -1;
                    for (int y = 48; y < 121; y++)
                    {
                        const uint32_t face = b[y * 256 + 40] & 0xFFFFFF;
                        for (int x = 41; x < 216; x++)
                            if ((b[y * 256 + x] & 0xFFFFFF) != face)
                            {
                                x0 = std::min(x0, x);
                                x1 = std::max(x1, x);
                                y0 = std::min(y0, y);
                                y1 = std::max(y1, y);
                            }
                    }
                    if (x1 >= x0 && x1 - x0 < 140 && y1 - y0 < fight.sh - 2)
                    {
                        fight.lx0 = x0 - 2;
                        fight.lx1 = x1 + 3;
                        fight.sy = std::clamp((y0 + y1 + 1) / 2 - fight.sh / 2, 45, 124 - fight.sh);
                    }
                    centreLabel = true;
                }
                button(fight, innerX, rowY, 2 * cellW + gap, 0);                            // FIGHT
                centreLabel = false;
                if (!battleFightOnly)
                {
                    button(cut[1], innerX, row2Y, cellW, 0);                                    // BAG
                    button(cut[2], innerX + 2 * (cellW + gap), row2Y, innerW - 2 * (cellW + gap), 0); // POKeMON
                    button(cut[3], innerX + cellW + gap, row2Y, cellW, 0);                      // RUN
                }
                partyBalls(innerX + 2 * (cellW + gap), innerW - 2 * (cellW + gap), rowY, rowH);
            }
            else if (moves && row)
            {
                // The four moves in one row, each a card in its button's colours: the name as large
                // as on the touch screen, its type and PP on a line of their own under it, made
                // smaller to fit beside one another. There is no CANCEL bar; B cancels. HG-Engine's
                // Mega Evolution button, where the touch screen has it, is the row's right end.
                const float megaW = battleMega ? 30.0f : 0;
                const float cellW = (innerW - 3 * gap - (battleMega ? megaW + gap : 0)) / 4;
                const float my = panelY + 3.5f, mh = panelH - 7;
                static const int slotX[4] = { 1, 129, 1, 129 }, slotY[4] = { 25, 25, 89, 89 };
                for (int i = 0; i < 4; i++)
                {
                    const int sx = slotX[i], sy = slotY[i], plain = sx + 13;
                    const float mx = innerX + i * (cellW + gap);
                    auto px = [&](int dx, int dy) { return b[(sy + dy) * 256 + sx + dx] & 0xFFFFFF; };
                    const size_t bi = fillBox(mx, my, cellW, mh, 0xFBFBFB, 2.2f);
                    sc.items[bi].border = true;
                    sc.items[bi].borderWidth = 8;
                    hgssBoxes.push_back({ mx, my, cellW, mh, bi });
                    // The sides: the button's two shades of the type's colour, dark along its edge.
                    const float bevel = 0.8f, ix = mx + bevel, iy = my + bevel, iw = cellW - 2 * bevel, ih = mh - 2 * bevel;
                    const uint32_t side = px(6, 14), sideFoot = px(6, 40);
                    HgssWide::Rim(sc.items[bi], side);
                    fillBox(ix, iy, iw, ih, sideFoot, 1.6f);
                    if (side != sideFoot) fillBox(ix, iy, iw, ih * 0.52f, side, 1.6f);
                    // (An empty place is that plate alone.)
                    int x0, x1;
                    const bool any = HgssWide::Extent(screens[1], plain, sx + 113, sy + 12, sy + 27, plain, x0, x1);
                    if (any)
                    {
                        const float bx = ix + 3, by = iy + 1.6f, bw = iw - 6, bh = ih - 3.2f;
                        const uint32_t foot = px(13, 43);
                        const size_t fi = fillBox(bx, by, bw, bh, foot, 0.7f);
                        sc.items[fi].border = true;
                        sc.items[fi].borderColor = px(64, 5);
                        sc.items[fi].borderWidth = 4;
                        // Its light half with the name in the middle of it, and under two rows of shading
                        // the darker half with the type at its left and the PP at its right, the same
                        // margin outside both, in the middle of its height.
                        const uint32_t light = px(13, 12), shadeA = px(13, 26), shadeB = px(13, 30);
                        const float split = std::floor(bh * 0.48f), margin = 3.5f, room = bw - 2 * margin;
                        fillBox(bx, by, bw, split, light, 0.7f);
                        fillBox(bx, by + split - 1, bw, 2, shadeA, 0);
                        // (The letters: their capitals are rows 15-25, the longest below the line to 27; the type's sign starts in 28.)
                        x0--;
                        x1 += 2;
                        const float w = std::min((float)(x1 - x0), bw - 2);
                        Element name = HgssWide::Across(Crop(1, x0, sy + 13, x1 - x0, 15), bx + (bw - w) / 2, by + (split - 1 - 11) / 2 - 2, w);
                        // (Row 27 only where a letter runs on into it: the lower buttons' signs start there.)
                        name.sh = 14;
                        name.drop = LAYER_BG2;
                        name.keys[0] = light;
                        name.keys[1] = shadeA;
                        name.keys[2] = foot;
                        sc.items.push_back(name);
                        for (int x = x0; x < x1; x++)
                        {
                            int l, r, end = x;
                            while (end < x1 && HgssWide::Extent(screens[1], end, end + 1, sy + 26, sy + 27, plain, l, r)) end++;
                            if (end == x) continue;
                            Element tail = name;
                            tail.sx = x;
                            tail.sw = end - x;
                            tail.sy = sy + 27;
                            tail.sh = 1;
                            tail.dx = name.dx + (x - x0) * name.stretchX;
                            tail.dy = name.dy + 14;
                            sc.items.push_back(tail);
                            x = end;
                        }
                        // (The type's sign ends at the first gap of four columns or more.)
                        int t0, p1;
                        if (HgssWide::Extent(screens[1], plain, sx + 113, sy + 32, sy + 44, plain, t0, p1))
                        {
                            int t1 = t0, p0 = p1 + 1;
                            for (int x = t0, empty = 0; x <= p1; x++)
                            {
                                int l, r;
                                const bool some = HgssWide::Extent(screens[1], x, x + 1, sy + 32, sy + 44, plain, l, r);
                                if (some && empty >= 4) { p0 = x; break; }
                                empty = some ? 0 : empty + 1;
                                if (some) t1 = x;
                            }
                            t1++;
                            p1++;
                            const float k = std::min(1.0f, (room - 4) / (t1 - t0 + p1 - p0));
                            const float ly = by + split + 1 + (bh - split - 1 - 15 * k) / 2;
                            auto part = [&](int l, int r, float x) {
                                if (r <= l) return;
                                Element e = HgssWide::At(Crop(1, l, sy + 29, r - l, 15), x, ly, k);
                                e.drop = LAYER_BG2;
                                e.keys[0] = foot;
                                e.keys[1] = shadeB;
                                e.keys[2] = px(13, 29);
                                sc.items.push_back(e);
                            };
                            part(t0, t1, bx + margin);
                            part(p0, p1, bx + bw - margin - (p1 - p0) * k);
                        }
                    }
                    Element touch = { 1, sx + 4, sy + 4, 118, 46, mx, my, mh / 46.0f, 0, 0, false };
                    touch.stretchX = cellW / 118.0f / touch.scale;
                    sc.items.push_back(touch);
                }
                if (battleMega) megaCell(innerX + innerW - megaW, my, megaW, mh);
            }
            else if (moves)
            {
                // The four moves two by two, each its button's rows 9-46 of 54 (name, type
                // and PP, between the frame's rounded corners), widened with the plain
                // columns just inside its sides. There is no room for the CANCEL bar; B
                // cancels.
                // HG-Engine's Mega Evolution button, where the touch screen has it (see
                // megaButton above), is the panel's right end, as tall as both rows, as it is
                // the right end of the touch screen's bottom row: the moves keep the room their
                // buttons need (at 16:9) and the button the rest, from 26 to 40 wide (where that
                // leaves the moves less than their buttons' width, at 16:10, they are narrowed).
                const float natural = 126 * rowH / 38;
                const float megaW = battleMega ? std::clamp(innerW - 2 * natural - 3 * gap, 26.0f, 40.0f) : 0;
                const float movesW = battleMega ? innerW - megaW - gap : innerW;
                const float cellW = (movesW - gap) / 2;
                static const int slotX[4] = { 1, 129, 1, 129 }, slotY[4] = { 25, 25, 89, 89 };
                narrowToFit = battleMega;
                for (int i = 0; i < 4; i++)
                {
                    const float mx = innerX + (i & 1) * (cellW + gap);
                    const float my = (i >> 1) ? row2Y : rowY;
                    const float mw = (i & 1) ? movesW - cellW - gap : cellW;
                    if (hgssStyle)
                    {
                        // Authentic HGSS move card: dark charcoal outer frame (#303030), crisp
                        // white inner bevel (#FBFBFB), full 4-sided two-tone type-colored border
                        // sampled live from the touch screen, luminous inner highlight rim, white
                        // upper / warm-cream lower card face, and full unclipped move name/type/PP.
                        const int sx = slotX[i], sy = slotY[i];
                        const size_t bi = fillBox(mx, my, mw, rowH, 0xFBFBFB, 2.2f);
                        sc.items[bi].border = true;
                        sc.items[bi].borderColor = 0x303030;
                        sc.items[bi].borderWidth = 8;
                        hgssBoxes.push_back({ mx, my, mw, rowH, bi });
                        const float bevel = 0.6f;
                        const float ix = mx + bevel, iy = my + bevel, iw = mw - 2 * bevel, ih = rowH - 2 * bevel;
                        const uint32_t topRim = b[(sy + 4) * 256 + (sx + 64)] & 0xFFFFFF;
                        const uint32_t hiRim = b[(sy + 5) * 256 + (sx + 64)] & 0xFFFFFF;
                        const uint32_t botRim = b[(sy + 49) * 256 + (sx + 64)] & 0xFFFFFF;
                        fillBox(ix, iy, iw, ih, botRim, 1.6f);
                        if (topRim != botRim)
                        {
                            fillBox(ix, iy, iw, ih * 0.56f, topRim, 1.6f);
                            fillBox(ix, iy + ih * 0.44f, iw, ih * 0.10f, topRim, 0.0f);
                            fillBox(ix, iy + ih * 0.52f, iw, ih * 0.10f, botRim, 0.0f);
                        }
                        const float rimX = 2.5f, rimY = 1.45f;
                        const float bx = ix + rimX, by = iy + rimY, bw = iw - 2 * rimX, bh = ih - 2 * rimY;
                        uint32_t bodyRow[32];
                        for (int y = 0; y < 32; y++) bodyRow[y] = b[(sy + 12 + y) * 256 + (sx + 13)] & 0xFFFFFF;
                        const uint32_t topBody = bodyRow[0];
                        const uint32_t botBody = bodyRow[31];
                        const size_t faceIdx = fillBox(bx, by, bw, bh, botBody, 0.7f);
                        sc.items[faceIdx].border = true;
                        sc.items[faceIdx].borderColor = hiRim;
                        sc.items[faceIdx].borderWidth = 3;
                        if (topBody != botBody)
                        {
                            fillBox(bx, by, bw, bh * 0.52f, topBody, 0.7f);
                            const float rStep = bh / 32.0f;
                            for (int y = 12; y <= 18; y++)
                                fillBox(bx, by + y * rStep, bw, rStep + 0.3f, bodyRow[y], 0.0f);
                        }
                        // Move name + type badge + PP live in dy = 12..43 (32 px), dx = 13..112 (100 px).
                        const float scl = bh / 32.0f;
                        const float lw = 100 * scl;
                        const float availW = bw - 0.8f;
                        put(sx + 13, sy + 12, 100, 32, bx + (bw - std::min(lw, availW)) / 2, by, scl);
                        sc.items.back().drop = LAYER_BG2;
                        if (lw > availW) sc.items.back().stretchX = availW / lw;
                        Element touch = { 1, sx + 4, sy + 4, 118, 46, mx, my, rowH / 46.0f, 0, 0, false };
                        touch.stretchX = mw / 118.0f / touch.scale;
                        sc.items.push_back(touch);
                    }
                    else
                    {
                        // (Platinum's: the button inside its outline, its pale middle kept, the dark
                        // band just inside its sides repeated.)
                        const Cut c = Cut{ slotX[i] + 2, slotY[i] + 10, 122, 40, slotX[i] + 14, slotX[i] + 112, slotX[i] + 5, 4 };
                        button(c, mx, my, mw, LAYER_BG2);
                    }
                }
                narrowToFit = false;
                if (battleMega)
                {
                    const float mx = innerX + movesW + gap;
                    megaCell(mx, rowY, innerX + innerW - mx, 2 * rowH + gap);
                }
            }
            else if (hgssStyle && !row) // (row: the band alone, the touch screen between its panels)
            {
                // Brief 2-frame tile swap between moves and commands: show a subtle framed tray
                // matching the message box so the right half stays calm while the message box stays fixed.
                const size_t ti = fillBox(innerX, rowY, innerW, 2 * rowH + gap, 0x26282A, 2.2f);
                sc.items[ti].border = true;
                sc.items[ti].borderColor = 0x494141;
                sc.items[ti].borderWidth = 6;
            }
            if (hgssStyle && !hgssBoxes.empty())
            {
                // Authentic HGSS selection: keep unselected buttons vibrant and legible (only a
                // very gentle shade), brighten the selected button's white bevel, and draw HGSS's
                // signature red-and-white corner L-brackets around the chosen button.
                // (In the row, on white, each keeps its own edge and its full colours, as on the DS: the corners alone.)
                for (size_t k = 0; k < hgssBoxes.size() && !row; k++)
                {
                    const auto& bx = hgssBoxes[k];
                    const bool chosen = (int)k == battleSel;
                    sc.items[bx.backIdx].keys[0] = chosen ? 0xFFFFFF : 0xDCDCDC;
                    sc.items[bx.backIdx].borderColor = chosen ? 0x242424 : 0x383838;
                    if (!chosen)
                    {
                        const size_t si = fillBox(bx.x, bx.y, bx.w, bx.h, 0x000000, 2.2f);
                        sc.items[si].alpha = 28;
                    }
                }
                if (battleSel >= 0 && (size_t)battleSel < hgssBoxes.size())
                {
                    const auto& bx = hgssBoxes[(size_t)battleSel];
                    const float out = 0.8f, armX = 5.5f, armY = 4.3f, thick = 1.25f, rim = 0.5f;
                    const float x0 = bx.x - out, y0 = bx.y - out;
                    const float x1 = bx.x + bx.w + out, y1 = bx.y + bx.h + out;
                    auto corner = [&](float cx, float cy, float sx, float sy) {
                        const float hx = sx > 0 ? cx : cx - armX;
                        const float hy = sy > 0 ? cy : cy - thick;
                        const float vx = sx > 0 ? cx : cx - thick;
                        const float vy = sy > 0 ? cy : cy - armY;
                        fillBox(hx - rim, hy - rim, armX + 2 * rim, thick + 2 * rim, 0xFFFFFF, 0.0f);
                        fillBox(vx - rim, vy - rim, thick + 2 * rim, armY + 2 * rim, 0xFFFFFF, 0.0f);
                        fillBox(hx, hy, armX, thick, 0xF82828, 0.0f);
                        fillBox(vx, vy, thick, armY, 0xF82828, 0.0f);
                    };
                    corner(x0, y0, +1, +1);
                    corner(x1, y0, -1, +1);
                    corner(x0, y1, +1, -1);
                    corner(x1, y1, -1, -1);
                }
            }
            else
            {
                // The chosen button is outlined in white and the others are shaded, so that the
                // choice shows at a glance on any of the buttons (a red outline was lost around the
                // red FIGHT button, and a thin one was hard to see on a TV). (The game's own cursor
                // is not used by the panel; the keys that would bring up its red corners do not
                // reach the game.)
                std::vector<Element> shades;
                for (size_t k = 0; k < outlined.size(); k++)
                {
                    const bool chosen = (int)k == battleSel;
                    Element& el = sc.items[outlined[k]];
                    el.border = true;
                    el.borderColor = chosen ? 0xFFFFFF : 0x101218;
                    // (Outlines are drawn outside the buttons: 2 base pixels fits in the gap of 4
                    // between buttons and the panel's margins.)
                    el.borderWidth = chosen ? 16 : 6;
                    if (!chosen)
                    {
                        // (A translucent black over the whole button, its backing's size: the
                        // pieces themselves overlap, and made translucent they would show stripes.)
                        Element shade = el;
                        shade.border = false;
                        shade.keys[0] = 0x000000;
                        shade.alpha = 120;
                        shades.push_back(shade);
                    }
                }
                sc.items.insert(sc.items.end(), shades.begin(), shades.end());
            }
        }
        else if (yesNo)
        {
            // The Yes / No panel ("Would you like to give a nickname?" after a catch, "Make it
            // forget another move?", and in the Switch battle style "Will you switch your
            // Pokemon?" before the other trainer's next comes out): only the two buttons, so the
            // Pokemon and the message stay in sight (the whole touch screen pasted at the lower
            // left covered them).
            sc.name = "battle-yesno";
            const float viewR = 128 + viewWidth / 2;
            const float scale = viewWidth < 300 ? 0.4f : 0.5f, gap = 4;
            // HeartGold and SoulSilver draw each button within x 8-247 (y 40-95 and 112-167),
            // its outline rounded at the corners, and the game's cursor (red corners) inside
            // that box too. Each is cut along it, the touch screen's background where the
            // outline rounds off not drawn (cut wider, with a dark frame drawn round them, each
            // had a band of the background round it: white in a building, light green in grass).
            const bool fitted = edge(8, 64) && edge(247, 64) && edge(128, 40) && edge(128, 167) &&
                                !edge(4, 64) && !edge(128, 37);
            if (fitted)
            {
                // Laid out as the commands are (battle-cmd, and as Black and White lay out their
                // own questions): in the band of the view below the battle (y 144-191, the message
                // box's rows), so that nothing of the battle is covered (above the message box
                // they covered the player's HP box). The two buttons are one above the other at
                // the band's right end, made smaller as they are (the game's cursor and a press's
                // flash with them), and the message box has the rest: its left part, closed with
                // a mirrored copy of its left edge. The box goes to x 206 at most: in these
                // questions the game draws two small boxes in the buttons' colours beyond that
                // (x 210-226), and its lines end before them.
                const float bandY = 144, bandH = 48, viewL = 128 - viewWidth / 2;
                // (HeartGold and SoulSilver on a wide view: as small, the words at their own size.)
                const bool small = HgssWide::RowLayout(pt.on, viewWidth);
                const HgssWide::SmallButton answers[2] = { { 8, 40, 240, 56, 61 }, { 8, 112, 240, 56, 133 } };
                float widest = 240 * 20.5f / 56;
                for (int i = 0, a = 0, z = 0; small && i < 2; i++)
                    if (HgssWide::WordOf(screens[1], answers[i], answers[i].ly, HgssWide::kWordH, a, z)) widest = std::max(widest, z - a + 11.0f);
                const float s = 20.5f / 56, bw = std::min(widest, 112.0f), bh = 56 * s, rowGap = 2, pad = 3;
                const int edgeW = 10;
                const float room = viewWidth - (bw + 2 * pad) - edgeW;
                // (The text's last column, its dark letters in the box's two lines. A line longer
                // than the room beside the buttons, on a narrow view, has the box drawn smaller to
                // fit rather than cut.)
                const uint32_t* t = screens[0].pixels;
                int textR = 0;
                // (Rows 152-183: some of the game's frames are dark in the rows round those.)
                for (int y = 152; y < 184; y++)
                    for (int x = 206; x > textR; x--)
                    {
                        const uint32_t c = t[y * 256 + x];
                        if (std::max({ (c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF }) < 140)
                        {
                            textR = x;
                            break;
                        }
                    }
                const float need = (float)std::max(textR + 6, 120);
                const float boxScale = need > room ? room / need : 1.0f;
                const int boxW = (int)std::min(206.0f, need > room ? need : room);
                const float boxY = bandY + bandH * (1 - boxScale) / 2;
                // (The band's own colour round the box and the buttons, as round the commands.)
                if (HgssWide::RowLayout(pt.on, viewWidth)) HgssWide::BattleBand(sc, viewWidth);
                else sc.items.push_back(FillRect(viewL, bandY, (int)std::ceil(viewWidth) + 1, (int)bandH, 0x202020));
                sc.items.push_back({ 0, 0, 144, boxW, 48, viewL, boxY, boxScale, 0, 255, false });
                // (On a wide view the box would end short of the buttons: a plain column of it,
                // after the text and before those small boxes, is drawn wider to reach them.)
                float boxR = viewL + boxW * boxScale;
                if (boxScale == 1.0f && room > boxW + 0.5f && textR < 200)
                {
                    Element fill = { 0, 202, 144, 2, 48, boxR, boxY, 1.0f, 0, 255, false };
                    fill.stretchX = (room - boxW) / 2;
                    sc.items.push_back(fill);
                    boxR = viewL + room;
                }
                Element boxEdge = { 0, 0, 144, edgeW, 48, boxR, boxY, boxScale, 0, 255, false };
                boxEdge.flipX = true;
                sc.items.push_back(boxEdge);
                const float x = viewR - pad - bw, y1 = bandY + (bandH - 2 * bh - rowGap) / 2;
                if (small)
                    for (int i = 0; i < 2; i++) HgssWide::AddButton(sc, screens[1], answers[i], x, y1 + i * (bh + rowGap), bw, bh);
                else
                {
                    put(8, 40, 240, 56, x, y1, s);
                    put(8, 112, 240, 56, x, y1 + bh + rowGap, s);
                }
                for (size_t k = sc.items.size() - 2; !small && k < sc.items.size(); k++)
                {
                    // (The background as left of the buttons. Only within 2 pixels of the cut:
                    // the outline's light inner line, 2 pixels in, is the same white.)
                    sc.items[k].keys[0] = b[64 * 256 + 4] & 0xFFFFFF;
                    sc.items[k].keyTolerance = 24;
                    sc.items[k].keyRing = 2;
                }
            }
            else
            {
                const float w = 244 * scale, h = 60 * scale, x = viewR - w - 4, y1 = 144 - 2 * h - gap - 4;
                put(6, 35, 244, 60, x, y1, scale);
                put(6, 107, 244, 60, x, y1 + h + gap, scale);
                for (size_t k = sc.items.size() - 2; k < sc.items.size(); k++) sc.items[k].border = true;
            }
        }
        else if (targets && HgssWide::RowLayout(pt.on, viewWidth))
            HgssWide::Targets(sc, screens, viewWidth);
        else if (viewWidth < 300 || battleUnknown >= 20 || targets)
        {
            sc.name = "battle-menu";
            float scale = std::min((126 - L) / 256, 98.0f / 192);
            sc.items.push_back({ 1, 0, 0, 256, 192, L + 1, 144 - 192 * scale, scale, 0, 255, false });
            sc.items.back().border = !ScreenBlank(screens[1].pixels);
        }
        else if (!strcmp(sc.name, "battle") && !pt.on)
            HgssWide::WidenBox(sc, screens, 0, viewWidth); // (just before the buttons come up, or after they go)
        return sc;
    }
};
