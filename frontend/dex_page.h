#pragma once
// COMBINED POKEDEX (the Hub's fifth row, GitHub #165): the Pokédexes of all the player's own games
// put together. A Pokémon counts as caught if any of the counted saves has caught it, and as seen if
// any has seen it. The saves are read with PKSM-Core (pokemon_hub.h); a ROM hack's is left out, as its
// Pokédex may not be the original's. Included in launcher.h after the Hub's other pages.
//
// Its pages (ideas from Coolman4128's combined National Dex, PR #169):
//   the main page   SAVES (which saves count), SHOW (all, unseen, seen, caught), VIEW (a grid of icons or a
//                   list of names) and the regions, each counted in the National total or not (COUNTED);
//                   beside them, the chosen region's Pokémon as SHOW and VIEW say, and its counts
//   SAVES           each save found, counted or not (a new one is counted); one that can't be read stays
//                   listed and the counts say PARTIAL
//   a region        its Pokémon one by one (as SHOW says), and beside them the chosen one's entry: its icon
//                   large, number, name, types, base stats, Pokédex text (from the player's own DS ROMs) and
//                   which games have caught or seen it. Nothing is shown of one not seen yet; one only seen
//                   is a shadow with its name and types.
// Kept in fulldex-dex.txt in the Hub's settings folder.

#ifdef SSR_POKEMON_HUB
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

struct DexRegion { const char* name; int first, last; };
// The regions, by the National Pokédex numbers each brought in.
inline const std::vector<DexRegion>& DexRegions()
{
    static const std::vector<DexRegion> r = {
        { "National", 1, 0 }, // (last: the highest any save knows)
        { "Kanto", 1, 151 }, { "Johto", 152, 251 }, { "Hoenn", 252, 386 }, { "Sinnoh", 387, 493 },
        { "Unova", 494, 649 }, { "Kalos", 650, 721 }, { "Alola", 722, 807 }, // (808 and 809, Meltan and Melmetal, are in no 3DS game)
    };
    return r;
}

// What the player chose, kept in fulldex-dex.txt: saves left out (by path), regions left out of the
// National total (by name), SHOW and VIEW.
struct DexChoices
{
    bool loaded = false;
    std::set<std::string> savesOff, regionsOff;
    int show = 0; // 0 all, 1 unseen, 2 seen (not caught), 3 caught
    int view = 0; // 0 grid, 1 list
    unsigned version = 1;
};
inline DexChoices& DexChosen()
{
    static DexChoices c;
    if (!c.loaded)
    {
        c.loaded = true;
        std::ifstream f(std::filesystem::u8path(HubDir() + "/fulldex-dex.txt"));
        std::string line;
        while (std::getline(f, line))
        {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const size_t sp = line.find(' ');
            const std::string k = line.substr(0, sp), v = sp == std::string::npos ? std::string() : line.substr(sp + 1);
            if (k == "save-off") c.savesOff.insert(v);
            else if (k == "region-off") c.regionsOff.insert(v);
            else if (k == "show") c.show = std::clamp(atoi(v.c_str()), 0, 3);
            else if (k == "view") c.view = std::clamp(atoi(v.c_str()), 0, 1);
        }
    }
    return c;
}
inline void DexSave()
{
    DexChoices& c = DexChosen();
    c.version++;
    if (HubDir().empty()) return;
    std::ofstream f(std::filesystem::u8path(HubDir() + "/fulldex-dex.txt"));
    f << "show " << c.show << "\nview " << c.view << "\n";
    for (const std::string& s : c.savesOff) f << "save-off " << s << "\n";
    for (const std::string& r : c.regionsOff) f << "region-off " << r << "\n";
}

struct CombinedDex
{
    std::string key;                   // the saves, their times and the choices: read again when it changes
    int maxSpecies = 0;                // the highest number any of the counted saves knows
    std::vector<uint8_t> seen, caught; // by National Pokédex number
    std::vector<std::string> games;    // the games counted
    std::vector<std::string> skipped;  // and those left out (a hack, or a save that can't be read)
    // Each save found (SAVES): its name, path, whether it counts, and why it isn't read ("" if it is).
    struct Source { std::string name, path, problem; bool on = true; };
    std::vector<Source> sources;
    bool partial = false;              // a counted save could not be read
    // Each counted game's own flags (Caught in, Seen in), in the order of games.
    std::vector<std::vector<uint8_t>> gameSeen, gameCaught;
    uint32_t checkedAt = 0;
};
inline CombinedDex& DexNow()
{
    static CombinedDex d;
    // (Looked at again at most every two seconds: each save's time, then read only if one changed.)
    // (The standard clock, not SDL's: the Switch launcher has no SDL.)
    const uint32_t now = (uint32_t)std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    const DexChoices& ch = DexChosen();
    if (d.checkedAt && now - d.checkedAt < 2000 && d.key.find("|v" + std::to_string(ch.version) + ";") != std::string::npos) return d;
    d.checkedAt = now ? now : 1;
    const std::vector<MoverGame> gs = MoverGames();
    std::string key = "|v" + std::to_string(ch.version) + ";";
    for (const MoverGame& g : gs)
    {
        std::error_code ec;
        const auto t = std::filesystem::last_write_time(std::filesystem::u8path(g.path), ec);
        key += g.path + "|" + (ec ? std::string("?") : std::to_string((long long)t.time_since_epoch().count())) + ";";
    }
    if (key == d.key && !d.key.empty()) return d;
    d.key = key;
    d.maxSpecies = 0;
    d.seen.assign(1024, 0);
    d.caught.assign(1024, 0);
    d.games.clear();
    d.skipped.clear();
    d.sources.clear();
    d.gameSeen.clear();
    d.gameCaught.clear();
    d.partial = false;
    for (const MoverGame& g : gs)
    {
        const std::string name = g.name.substr(0, g.name.find("  \xC2\xB7  "));
        CombinedDex::Source src{ name, g.path, "", ch.savesOff.count(g.path) == 0 };
        if (g.hack) { src.problem = "A ROM hack"; src.on = false; d.sources.push_back(src); d.skipped.push_back(name + " (a ROM hack)"); continue; }
        if (!src.on) { d.sources.push_back(src); continue; }
        std::string err;
        std::unique_ptr<PokemonHub::Save> s = PokemonHub::Save::Open(g.path, err, false);
        if (!s) { src.problem = "Can't be read"; d.sources.push_back(src); d.skipped.push_back(name); d.partial = true; continue; }
        const int max = std::min(s->MaxSpecies(), (int)d.seen.size() - 1);
        std::vector<uint8_t> gSeen(d.seen.size(), 0), gCaught(d.seen.size(), 0);
        int any = 0;
        for (int sp = 1; sp <= max; sp++)
        {
            if (s->DexCaught(sp)) { d.caught[sp] = 1; d.seen[sp] = 1; gCaught[sp] = gSeen[sp] = 1; any++; }
            else if (s->DexSeen(sp)) { d.seen[sp] = 1; gSeen[sp] = 1; any++; }
        }
        d.maxSpecies = std::max(d.maxSpecies, max);
        d.games.push_back(name);
        d.gameSeen.push_back(std::move(gSeen));
        d.gameCaught.push_back(std::move(gCaught));
        d.sources.push_back(src);
        fprintf(stderr, "[dex] %s: %d of %d in its Pokedex\n", name.c_str(), any, max);
    }
    return d;
}
// The regions the counted saves' Pokédexes reach (all of them up to the highest number known).
inline std::vector<DexRegion> DexRegionRows()
{
    const CombinedDex& d = DexNow();
    std::vector<DexRegion> out;
    for (const DexRegion& r : DexRegions())
    {
        if (r.last == 0) { out.push_back({ r.name, 1, std::max(d.maxSpecies, 151) }); continue; }
        // (Cut at the highest number the saves know: Sun and Moon's Pokedex ends at 802, so 803 to 807
        // were counted as never caught.)
        if (r.first <= std::max(d.maxSpecies, 151)) out.push_back({ r.name, r.first, std::min(r.last, std::max(d.maxSpecies, 151)) });
    }
    return out;
}
// (Kept for the Hub's other pages: the regions.)
inline std::vector<DexRegion> DexRows() { return DexRegionRows(); }
// Whether a National number is in a region counted in the National total (COUNTED).
inline bool DexCounted(int sp)
{
    const DexChoices& ch = DexChosen();
    for (size_t i = 1; i < DexRegions().size(); i++)
    {
        const DexRegion& r = DexRegions()[i];
        if (sp >= r.first && sp <= r.last) return ch.regionsOff.count(r.name) == 0;
    }
    return true;
}
inline void DexCount(const CombinedDex& d, const DexRegion& r, int& seen, int& caught, int* total = nullptr)
{
    seen = caught = 0;
    int all = 0;
    const bool national = !strcmp(r.name, "National");
    for (int sp = r.first; sp <= r.last && sp < (int)d.seen.size(); sp++)
    {
        if (national && !DexCounted(sp)) continue;
        all++;
        seen += d.seen[sp];
        caught += d.caught[sp];
    }
    if (total) *total = all;
}
// A species' state: 2 caught, 1 seen, 0 neither; and whether SHOW lets it through.
inline int DexState(const CombinedDex& d, int sp) { return sp < (int)d.caught.size() && d.caught[sp] ? 2 : sp < (int)d.seen.size() && d.seen[sp] ? 1 : 0; }
inline bool DexShown(const CombinedDex& d, int sp)
{
    const int s = DexState(d, sp), show = DexChosen().show;
    return show == 0 || (show == 1 && s == 0) || (show == 2 && s == 1) || (show == 3 && s == 2);
}
// The chosen region's Pokémon as SHOW lets them through (a National list counts only COUNTED regions).
inline std::vector<int> DexList(const DexRegion& r)
{
    const CombinedDex& d = DexNow();
    const bool national = !strcmp(r.name, "National");
    std::vector<int> out;
    for (int sp = r.first; sp <= r.last; sp++)
        if ((!national || DexCounted(sp)) && DexShown(d, sp)) out.push_back(sp);
    return out;
}

// The page's state: 0 the main page, 1 SAVES, 2 a region's Pokémon one by one, 3 REGIONS (which count).
struct DexUiState { int sub = 0; int region = 0; int returnRow = 0; };
inline DexUiState& DexUi() { static DexUiState s; return s; }
enum { DEX_ROW_SAVES, DEX_ROW_REGIONS, DEX_ROW_SHOW, DEX_ROW_VIEW, DEX_FIRST_REGION };

inline int DexPageRows()
{
    const DexUiState& ui = DexUi();
    if (ui.sub == 1) return std::max(1, (int)DexNow().sources.size());
    if (ui.sub == 3) return (int)DexRegions().size() - 1;
    if (ui.sub == 2)
    {
        const std::vector<DexRegion> rr = DexRegionRows();
        return std::max(1, (int)DexList(rr[std::clamp(ui.region, 0, (int)rr.size() - 1)]).size());
    }
    return DEX_FIRST_REGION + (int)DexRegionRows().size();
}
inline std::vector<std::string> DexActions(int row)
{
    const DexUiState& ui = DexUi();
    if (ui.sub != 0) return {}; // (SAVES, REGIONS: A turns a row on or off)
    if (row == DEX_ROW_SHOW) return { "All", "Unseen", "Seen", "Caught" };
    if (row == DEX_ROW_VIEW) return { "Grid", "List" };
    return {};
}
// A on a row: SAVES and REGIONS open their pages, a region its Pokémon; SHOW and VIEW go to their next choice
// (so a tap does it too).
inline bool DexEnter(int row)
{
    DexUiState& ui = DexUi();
    GlassFocus& F = Focus();
    if (ui.sub == 1)
    {
        // (A on a save: counted or not, as its action does.)
        const CombinedDex& d = DexNow();
        if (row >= 0 && row < (int)d.sources.size() && d.sources[row].problem != "A ROM hack")
        {
            DexChoices& ch = DexChosen();
            const std::string& p = d.sources[row].path;
            if (ch.savesOff.count(p)) ch.savesOff.erase(p); else ch.savesOff.insert(p);
            DexSave();
            Hub().version++;
        }
        return true;
    }
    if (ui.sub == 3)
    {
        if (row >= 0 && row + 1 < (int)DexRegions().size())
        {
            DexChoices& ch = DexChosen();
            const std::string r = DexRegions()[row + 1].name;
            if (ch.regionsOff.count(r)) ch.regionsOff.erase(r); else ch.regionsOff.insert(r);
            DexSave();
            Hub().version++;
        }
        return true;
    }
    if (ui.sub == 2) return true; // (the entry is shown already)
    if (row == DEX_ROW_SHOW) { DexChosen().show = (DexChosen().show + 1) % 4; DexSave(); Hub().version++; return true; }
    if (row == DEX_ROW_VIEW) { DexChosen().view = 1 - DexChosen().view; DexSave(); Hub().version++; return true; }
    if (row == DEX_ROW_REGIONS) { ui.sub = 3; ui.returnRow = row; F.prow = 0; F.pact = -1; F.rScroll = 0; Hub().version++; return true; }
    if (row == DEX_ROW_SAVES) { ui.sub = 1; ui.returnRow = row; F.prow = 0; F.pact = -1; F.rScroll = 0; Hub().version++; return true; }
    if (row >= DEX_FIRST_REGION)
    {
        ui.region = row - DEX_FIRST_REGION;
        ui.returnRow = row;
        ui.sub = 2; F.prow = 0; F.pact = -1; F.rScroll = 0; Hub().version++;
        return true;
    }
    return false;
}
inline std::string DexDo(int row, int act)
{
    DexChoices& ch = DexChosen();
    DexUiState& ui = DexUi();
    if (ui.sub == 1 || ui.sub == 3) { DexEnter(row); return ""; }
    if (row == DEX_ROW_SHOW && act >= 0 && act <= 3) { ch.show = act; DexSave(); Hub().version++; return ""; }
    if (row == DEX_ROW_VIEW && act >= 0 && act <= 1) { ch.view = act; DexSave(); Hub().version++; return ""; }
    return "";
}
// B: SAVES or a region back to the main page, on the row that opened it. False on the main page.
inline void DexOpen() { DexUi() = DexUiState(); }
inline bool DexBack()
{
    DexUiState& ui = DexUi();
    if (ui.sub == 0) return false;
    GlassFocus& F = Focus();
    ui.sub = 0; F.prow = ui.returnRow; F.pact = -1; F.rScroll = 0; Hub().version++;
    return true;
}

// Each Pokémon's icon, as Move Pokémon shows it, kept once made (empty: none in the ROM found).
inline const std::vector<uint32_t>& DexIcon(int species)
{
    static std::map<int, std::vector<uint32_t>> cache;
    auto it = cache.find(species);
    if (it != cache.end()) return it->second;
    std::vector<uint32_t> ic;
    if (!MonIcon(species, false, ic)) ic.clear();
    return cache.emplace(species, std::move(ic)).first->second;
}
// An icon as caught (as it is), seen (darker), a shadow (black: the entry of one only seen) or
// neither (a faint shape).
inline void DrawDexIcon(Canvas& c, const std::vector<uint32_t>& ic, int x, int y, int size, int state)
{
    if (ic.size() < 32 * 32 || size <= 0) return;
    for (int j = 0; j < size; j++)
    {
        const int yy = y + j;
        if (yy < 0 || yy >= c.h) continue;
        for (int i = 0; i < size; i++)
        {
            const int xx = x + i;
            if (xx < 0 || xx >= c.w) continue;
            uint32_t p = ic[(size_t)(j * 32 / size) * 32 + (i * 32 / size)];
            if (!(p >> 24)) continue;
            uint32_t& dst = c.px[(size_t)yy * c.w + xx];
            if (state == 2) dst = p | 0xFF000000u;
            else if (state == 1)
                dst = 0xFF000000u | (((p >> 16) & 0xFF) * 11 / 20) << 16 | (((p >> 8) & 0xFF) * 11 / 20) << 8 | ((p & 0xFF) * 11 / 20);
            else if (state == 3) dst = 0xFF0A0C10u;
            else
            {
                // (a faint silhouette: the background lightened a little)
                const uint32_t d = dst;
                dst = 0xFF000000u | (((d >> 16) & 0xFF) * 3 / 4 + 0x18) << 16 | (((d >> 8) & 0xFF) * 3 / 4 + 0x18) << 8 | ((d & 0xFF) * 3 / 4 + 0x18);
            }
        }
    }
}

// A species' Pokédex text, from the player's own DS ROMs (Black 2, White 2, Black, White first: the most
// Pokémon; then Platinum, HeartGold, SoulSilver); "" if none has it. Read once, the first time it's asked.
// (The message banks are the ones PR #169 by Coolman4128 found.)
inline const std::string& DexText(int species)
{
    static bool loaded = false;
    static std::vector<std::string> text(1024);
    if (!loaded)
    {
        loaded = true;
        for (int generation : { 5, 4 })
            for (const Game& game : RomList())
            {
                if (!game.known || game.platform != DS || IsHack(game) || game.code.size() < 4) continue;
                const std::string family = game.code.substr(0, 3);
                const bool hg = family == "IPG" || family == "IPK", pt = family == "CPU";
                const bool bw = family == "IRB" || family == "IRA", b2 = family == "IRE" || family == "IRD";
                if ((generation == 5 && !bw && !b2) || (generation == 4 && !hg && !pt)) continue;
                FILE* f = fopen(game.rom.c_str(), "rb");
                if (!f) continue;
                const auto messages = Companion::Narc(RomFileFrom(f, generation == 5 ? "a/0/0/2" : hg ? "a/0/2/7" : "msgdata/pl_msg.narc"));
                fclose(f);
                const int bank = b2 ? 442 : bw ? 235 : hg ? (family == "IPG" ? 804 : 803) : 706;
                if (bank >= (int)messages.size()) continue;
                const std::vector<std::string> t = Companion::Text(messages[bank], generation == 5);
                for (int sp = 1; sp < (int)t.size() && sp < (int)text.size() && sp <= (generation == 5 ? 649 : 493); sp++)
                {
                    if (!text[sp].empty() || t[sp].empty()) continue;
                    std::istringstream words(t[sp]);
                    std::string w, out;
                    while (words >> w) out += (out.empty() ? "" : " ") + w; // (the cartridge's line breaks taken out)
                    text[sp] = out;
                }
            }
    }
    static const std::string none;
    return species > 0 && species < (int)text.size() ? text[species] : none;
}
// The 18 types, as PKSM-Core numbers them.
inline const char* DexTypeName(int t)
{
    static const char* const n[] = { "Normal", "Fighting", "Flying", "Poison", "Ground", "Rock", "Bug", "Ghost", "Steel",
                                     "Fire", "Water", "Grass", "Electric", "Psychic", "Ice", "Dragon", "Dark", "Fairy" };
    return t >= 0 && t < 18 ? n[t] : "";
}
inline uint32_t DexTypeColour(int t)
{
    static const uint32_t c[] = { 0xFFA8A878, 0xFFC03028, 0xFFA890F0, 0xFFA040A0, 0xFFE0C068, 0xFFB8A038, 0xFFA8B820, 0xFF705898, 0xFFB8B8D0,
                                  0xFFF08030, 0xFF6890F0, 0xFF78C850, 0xFFF8D030, 0xFFF85888, 0xFF98D8D8, 0xFF7038F8, 0xFF705848, 0xFFEE99AC };
    return t >= 0 && t < 18 ? c[t] : 0x40FFFFFFu;
}

// A region's Pokémon as SHOW and VIEW say, in the box (x, y, w, h): a grid of icons, or a list of
// numbers and names in columns. `sel` (a National number, 0 none) is ringed.
inline void DrawDexSpecies(Canvas& c, float u, const std::vector<int>& list, int x, int y, int w, int h, int sel)
{
    const CombinedDex& d = DexNow();
    const uint32_t text = Menu::GlassText, hint = Menu::GlassHint;
    if (list.empty()) { GT(c, x, y + 14 * u, "None to show", 14 * u, hint, false); return; }
    const int total = (int)list.size();
    if (DexChosen().view == 0)
    {
        // (Tiles, as Pokémon HOME and the living-dex trackers show them: the largest that fit them all, up to 64.
        // Caught: the icon on a lit tile. Seen: the icon dimmed. Not seen: an empty tile with its number.)
        const int gap = std::max(2, (int)(4 * u));
        int size = (int)(64 * u);
        while (size > (int)(14 * u))
        {
            const int cols = std::max(1, (w + gap) / (size + gap)), rowsNeeded = (total + cols - 1) / cols;
            if (rowsNeeded * (size + gap) - gap <= h) break;
            size--;
        }
        const int cols = std::max(1, (w + gap) / (size + gap)), x0 = x + (w - (cols * (size + gap) - gap)) / 2;
        const bool numbers = size >= (int)(34 * u);
        for (int k = 0; k < total; k++)
        {
            const int sp = list[k], state = DexState(d, sp);
            const int tx = x0 + (k % cols) * (size + gap), ty = y + (k / cols) * (size + gap);
            if (ty + size > y + h) break;
            const uint32_t fill = state == 2 ? 0x2EFFFFFFu : state == 1 ? 0x16FFFFFFu : 0x0BFFFFFFu;
            Glass::Round(c, tx, ty, size, size, size * 0.22f, fill, sp == sel ? Glass::ChosenEdge() : 0, sp == sel ? 1.5f * u : 0);
            if (state == 0)
            {
                if (numbers)
                {
                    const std::string num = std::to_string(sp);
                    GT(c, tx + (size - GW(num, 10 * u, false)) / 2, ty + size / 2, num, 10 * u, 0x55FFFFFFu, false);
                }
                continue;
            }
            const std::vector<uint32_t>& ic = DexIcon(sp);
            const int is = std::max(8, size * 7 / 8), io = (size - is) / 2;
            if (!ic.empty()) DrawDexIcon(c, ic, tx + io, ty + io, is, state);
            else Glass::Round(c, tx + size / 3, ty + size / 3, size / 3, size / 3, size / 6.0f, state == 2 ? 0xC0FFFFFFu : 0x60FFFFFFu);
        }
        return;
    }
    // (The list: as many columns of names as fit, a line each.)
    const float fp = 12 * u;
    const int lineH = (int)(20 * u), colW = (int)(170 * u), cols = std::max(1, w / colW), perCol = std::max(1, h / lineH);
    int start = 0;
    if (sel)
        for (int k = 0; k < total; k++)
            if (list[k] == sel) { start = std::max(0, k / perCol - cols + 1) * perCol; break; } // (the chosen one in view)
    for (int k = start; k < total; k++)
    {
        const int slot = k - start, col = slot / perCol;
        if (col >= cols) break;
        const int sp = list[k], state = DexState(d, sp);
        const int lx = x + col * colW, ly = y + (slot % perCol) * lineH + lineH / 2;
        char num[8];
        snprintf(num, sizeof num, "%03d", sp);
        if (sp == sel) Glass::Round(c, lx - (int)(4 * u), ly - lineH / 2, colW - (int)(8 * u), lineH, 6 * u, 0x30FFFFFFu, Glass::ChosenEdge(), 1.0f * u);
        GT(c, lx, ly, num, fp, hint, false);
        const std::string name = state == 0 ? std::string("???") : CleanFont::Title(PokemonHub::DexSpeciesInfo(sp).name);
        GT(c, lx + (int)(36 * u), ly, name, fp, state == 2 ? text : state == 1 ? hint : 0x60FFFFFFu, state == 2);
    }
}

// A completion bar: caught (green) over seen (blue) over the track.
inline void DrawDexBar(Canvas& c, float u, int x, int y, int w, int h, int caught, int seen, int total)
{
    Glass::Round(c, x, y, w, h, h / 2.0f, 0x1FFFFFFFu);
    if (total <= 0) return;
    const int sw = (int)((long long)w * seen / total), cw = (int)((long long)w * caught / total);
    if (sw > 0) Glass::Round(c, x, y, std::max(h, sw), h, h / 2.0f, 0x808CC8FFu);
    if (cw > 0) Glass::Round(c, x, y, std::max(h, cw), h, h / 2.0f, caught == total ? 0xFF8FE3A2u : 0xFF6FD08Cu);
}
// The National Pokédex as the trackers show it: a card for each region, its counts, its bar and some of
// the Pokémon caught there.
inline void DrawDexOverview(Canvas& c, float u, int x, int y, int w, int h)
{
    const CombinedDex& d = DexNow();
    const DexChoices& ch = DexChosen();
    const uint32_t text = Menu::GlassText, hint = Menu::GlassHint, green = 0xFF8FE3A2u;
    std::vector<DexRegion> rr = DexRegionRows();
    rr.erase(rr.begin()); // (not the National one)
    if (rr.empty()) return;
    const int gap = (int)(12 * u), cols = w >= (int)(480 * u) ? 2 : 1, rowsN = ((int)rr.size() + cols - 1) / cols;
    const int cw = (w - (cols - 1) * gap) / cols;
    const int ch_ = std::min((int)(104 * u), (h - (rowsN - 1) * gap) / std::max(1, rowsN));
    if (ch_ < (int)(48 * u)) return;
    for (size_t k = 0; k < rr.size(); k++)
    {
        const DexRegion& r = rr[k];
        const int cx = x + (int)(k % cols) * (cw + gap), cy = y + (int)(k / cols) * (ch_ + gap);
        const bool off = ch.regionsOff.count(r.name) > 0;
        int seen, caught, total;
        DexCount(d, r, seen, caught, &total);
        Glass::Round(c, cx, cy, cw, ch_, 14 * u, off ? 0x0CFFFFFFu : 0x16FFFFFFu, 0x26FFFFFFu, 1.0f * u);
        const int px = cx + (int)(14 * u), pw = cw - (int)(28 * u);
        GT(c, px, cy + 20 * u, r.name, 15 * u, off ? hint : text, true);
        const std::string n = std::to_string(caught) + " / " + std::to_string(total) + (total ? "   " + std::to_string(caught * 100 / total) + "%" : std::string());
        GT(c, px + pw - GW(n, 12 * u, true), cy + 20 * u, n, 12 * u, off ? hint : caught == total ? green : text, true);
        DrawDexBar(c, u, px, cy + (int)(34 * u), pw, (int)(6 * u), caught, seen, total);
        if (off) { GT(c, px, cy + 58 * u, "Not Counted", 11 * u, hint, false); continue; }
        // (Some of its Pokémon caught, in a row.)
        const int is = std::min((int)(40 * u), ch_ - (int)(52 * u));
        if (is < (int)(16 * u)) continue;
        int ix = px, shown = 0;
        for (int sp = r.first; sp <= r.last && ix + is <= px + pw; sp++)
        {
            if (DexState(d, sp) != 2) continue;
            const std::vector<uint32_t>& ic = DexIcon(sp);
            if (ic.empty()) continue;
            DrawDexIcon(c, ic, ix, cy + (int)(46 * u), is, 2);
            ix += is + (int)(2 * u); shown++;
        }
        if (!shown) GT(c, px, cy + 62 * u, "None caught yet", 11 * u, hint, false);
    }
}

// One Pokémon's entry in the box (x, y, w, h).
inline void DrawDexEntry(Canvas& c, float u, int sp, int x, int y, int w, int h)
{
    const CombinedDex& d = DexNow();
    const uint32_t text = Menu::GlassText, hint = Menu::GlassHint, green = 0xFF8FE3A2u, blue = 0xFF8CC8FFu;
    const int state = DexState(d, sp);
    const int big = std::min((int)(128 * u), w / 3);
    const std::vector<uint32_t>& ic = DexIcon(sp);
    char num[8];
    snprintf(num, sizeof num, "#%03d", sp);
    if (state == 0)
    {
        // (Not seen yet: nothing of it shown.)
        Glass::Round(c, x, y, big, big, 18 * u, 0x18FFFFFFu);
        GT(c, x + big / 2 - GW("?", 40 * u, true) / 2, y + big / 2, "?", 40 * u, hint, true);
        GT(c, x + big + (int)(20 * u), y + 16 * u, num, 16 * u, hint, true);
        GT(c, x + big + (int)(20 * u), y + 44 * u, "Not seen yet", 18 * u, text, true);
        return;
    }
    if (!ic.empty()) DrawDexIcon(c, ic, x, y, big, state == 2 ? 2 : 3);
    const PokemonHub::DexSpecies info = PokemonHub::DexSpeciesInfo(sp);
    const int tx = x + big + (int)(20 * u), tw = x + w - tx;
    GT(c, tx, y + 14 * u, num, 14 * u, hint, true);
    GTFit(c, tx, y + 40 * u, CleanFont::Title(info.name), 22 * u, tw, text, true);
    GT(c, tx, y + 70 * u, state == 2 ? "Caught" : "Seen", 13 * u, state == 2 ? green : blue, true);
    // (Its types, as chips.)
    int cx = tx;
    for (int t : { info.type1, info.type2 })
    {
        if (t < 0) continue;
        // (Looked up as "type:Dark" and so on: "Dark" alone is the theme's word.)
        std::string tn = LauncherText::Tr(std::string("type:") + DexTypeName(t));
        if (!tn.compare(0, 5, "type:")) tn = DexTypeName(t);
        if (tn.empty()) continue;
        const int cw = GW(tn, 12 * u, true) + (int)(20 * u);
        Glass::Round(c, cx, y + (int)(88 * u), cw, (int)(24 * u), 12 * u, DexTypeColour(t));
        GT(c, cx + (int)(10 * u), y + 100 * u, tn, 12 * u, 0xFFFFFFFFu, true);
        cx += cw + (int)(8 * u);
        if (info.type2 == info.type1) break;
    }
    int yy = y + std::max(big, (int)(124 * u)) + (int)(14 * u);
    // (Base stats, caught only: bars against 255.)
    if (state == 2 && info.stats[0] > 0)
    {
        static const char* const names[] = { "HP", "Attack", "Defense", "Sp. Atk", "Sp. Def", "Speed" };
        const int labelW = (int)(80 * u), barW = std::max((int)(40 * u), w - labelW - (int)(50 * u)), barH = (int)(8 * u);
        for (int k = 0; k < 6; k++, yy += (int)(20 * u))
        {
            GT(c, x, yy + 6 * u, names[k], 12 * u, hint, false);
            GT(c, x + labelW, yy + 6 * u, std::to_string(info.stats[k]), 12 * u, text, true);
            const int bx = x + labelW + (int)(40 * u), bw = barW * std::min(255, info.stats[k]) / 255;
            Glass::Round(c, bx, yy + (int)(2 * u), barW, barH, barH / 2.0f, 0x20FFFFFFu);
            Glass::Round(c, bx, yy + (int)(2 * u), std::max(barH, bw), barH, barH / 2.0f, info.stats[k] >= 100 ? green : blue);
        }
        yy += (int)(8 * u);
    }
    // (Its Pokédex text, from the player's DS ROMs.)
    const std::string& dt = state == 2 ? DexText(sp) : std::string();
    if (!dt.empty())
    {
        const std::vector<std::string> lines = WrapLines(dt, 13 * u, w, false);
        for (size_t k = 0; k < lines.size() && yy < y + h - (int)(60 * u); k++, yy += (int)(19 * u)) GT(c, x, yy + 8 * u, lines[k], 13 * u, text, false);
        yy += (int)(8 * u);
    }
    // (Which games: caught in, seen in.)
    std::string caughtIn, seenIn;
    for (size_t g = 0; g < d.games.size(); g++)
    {
        if (sp < (int)d.gameCaught[g].size() && d.gameCaught[g][sp]) caughtIn += (caughtIn.empty() ? "" : ", ") + d.games[g];
        else if (sp < (int)d.gameSeen[g].size() && d.gameSeen[g][sp]) seenIn += (seenIn.empty() ? "" : ", ") + d.games[g];
    }
    for (int k = 0; k < 2; k++)
    {
        const std::string& list = k == 0 ? caughtIn : seenIn;
        if (list.empty() || yy > y + h - (int)(20 * u)) continue;
        GT(c, x, yy + 8 * u, k == 0 ? "Caught in" : "Seen in", 12 * u, k == 0 ? green : blue, true);
        yy += (int)(18 * u);
        const std::vector<std::string> lines = WrapLines(list, 12 * u, w, false);
        for (size_t j = 0; j < lines.size() && yy < y + h - (int)(8 * u); j++, yy += (int)(17 * u)) GT(c, x, yy + 8 * u, lines[j], 12 * u, text, false);
        yy += (int)(6 * u);
    }
}

// A row of the left column: its words, and at the right its value or its choices (the chosen one lit).
inline void DrawDexRow(Canvas& c, float u, int rx, int ry, int rww, int rowH, bool chosen, bool focused, const std::string& label,
                       const std::string& value, uint32_t valueCol, const std::vector<std::string>& acts, int lit, int pact)
{
    const uint32_t text = Menu::GlassText;
    const int mid = ry + rowH / 2;
    if (chosen)
    {
        if (focused && pact < 0) Glass::Glow(c, rx, ry, rww, rowH, 14 * u, u);
        Glass::Round(c, rx, ry, rww, rowH, 14 * u, Menu::FrostChosen, Glass::ChosenEdge(), 1.5f * u);
    }
    else Glass::Round(c, rx, ry, rww, rowH, 14 * u, SettingsArt::Row, 0x3DFFFFFF, 1.0f * u);
    GT(c, rx + (int)(16 * u), mid, label, 15 * u, text, true);
    int ax = rx + rww - (int)(12 * u);
    if (!acts.empty())
    {
        for (int k = (int)acts.size() - 1; k >= 0; k--)
        {
            const int cw = GW(acts[k], 11 * u, true) + (int)(16 * u);
            ax -= cw;
            const bool on = k == lit, at = chosen && pact == k;
            Glass::Round(c, ax, mid - (int)(11 * u), cw, (int)(22 * u), 11 * u, on ? 0xE6FFFFFFu : 0x24FFFFFFu, at ? Glass::ChosenEdge() : 0, at ? 1.5f * u : 0);
            GT(c, ax + (int)(8 * u), mid, acts[k], 11 * u, on ? 0xFF101418u : text, true);
            ax -= (int)(6 * u);
        }
        return;
    }
    if (value.empty()) return;
    const int chipW = GW(value, 12 * u, true) + (int)(20 * u), chipX = rx + rww - (int)(14 * u) - chipW;
    Glass::Round(c, chipX, mid - (int)(11 * u), chipW, (int)(22 * u), 11 * u, 0x24FFFFFFu);
    GT(c, chipX + (int)(10 * u), mid, value, 12 * u, valueCol, true);
}

inline void DrawDexPage(Canvas& c, bool solid, float u, int L, int R, int top, int bottom)
{
    GlassFocus& F = Focus();
    DexUiState& ui = DexUi();
    const uint32_t text = Menu::GlassText, hint = Menu::GlassHint, green = 0xFF8FE3A2u, blue = 0xFF8CC8FFu, amber = 0xFFFFD27Au;
    const CombinedDex& d = DexNow();
    const DexChoices& ch = DexChosen();
    const std::vector<DexRegion> regions = DexRegionRows();
    const int n = DexPageRows();
    F.prow = std::max(0, std::min(F.prow, n - 1));
    const bool stk = PhoneLook() && c.h > c.w;
    const int gap = (int)(18 * u), pad = (int)(14 * u);
    const int rowH = (int)((stk ? 38 : 44) * u), rg = (int)((stk ? 5 : 6) * u);
    const int lw = stk ? R - L : std::max((int)(300 * u), (int)((R - L - gap) * 0.34f));
    const int fit = std::max(1, (bottom - top - 2 * pad + rg) / (rowH + rg));
    const int vis = std::min(n, stk ? std::min(fit, 6) : fit);
    if (F.prow < F.rScroll) F.rScroll = F.prow;
    if (F.prow >= F.rScroll + vis) F.rScroll = F.prow - vis + 1;
    F.rScroll = std::max(0, std::min(F.rScroll, n - vis));
    const int lh = stk ? 2 * pad + vis * (rowH + rg) - rg : bottom - top;
    Menu::FrostBox(c, solid, L, top, lw, lh, 18 * u);
    F.pX = L + pad; F.pY = top + pad; F.pW = lw - 2 * pad; F.pRow = rowH + rg; F.rVis = vis;
    // (The chosen row's choices, where they were drawn: for a tap on one.)
    F.aW = 0;
    for (int v = 0; v < vis; v++)
    {
        const int i = F.rScroll + v;
        const int rx = L + pad, ry = top + pad + v * (rowH + rg), rww = lw - 2 * pad;
        const bool chosen = i == F.prow, focused = F.side < 0;
        const std::vector<std::string> acts = DexActions(i);
        if (ui.sub == 1)
        {
            if (d.sources.empty()) { GT(c, rx + (int)(16 * u), ry + rowH / 2, "No saves found yet", 14 * u, hint, false); break; }
            const CombinedDex::Source& s = d.sources[i];
            DrawDexRow(c, u, rx, ry, rww, rowH, chosen, focused, s.name, !s.problem.empty() ? s.problem : s.on ? "Counted" : "Not Counted",
                       !s.problem.empty() ? amber : s.on ? green : hint, {}, -1, -1);
            continue;
        }
        if (ui.sub == 3)
        {
            const DexRegion& r = DexRegions()[i + 1];
            const bool on = !ch.regionsOff.count(r.name);
            char span[24];
            snprintf(span, sizeof span, "#%03d-%03d", r.first, r.last);
            DrawDexRow(c, u, rx, ry, rww, rowH, chosen, focused, std::string(r.name) + "   " + span, on ? "Counted" : "Not Counted", on ? green : hint, {}, -1, -1);
            continue;
        }
        if (ui.sub == 2)
        {
            const std::vector<int> list = DexList(regions[std::clamp(ui.region, 0, (int)regions.size() - 1)]);
            if (list.empty()) { GT(c, rx + (int)(16 * u), ry + rowH / 2, "None to show", 14 * u, hint, false); break; }
            const int sp = list[i], state = DexState(d, sp);
            char num[8];
            snprintf(num, sizeof num, "%03d", sp);
            const std::string name = state == 0 ? std::string("???") : CleanFont::Title(PokemonHub::DexSpeciesInfo(sp).name);
            DrawDexRow(c, u, rx, ry, rww, rowH, chosen, focused, std::string(num) + "   " + name, state == 2 ? "Caught" : state == 1 ? "Seen" : "",
                       state == 2 ? green : blue, {}, -1, -1);
            continue;
        }
        if (i == DEX_ROW_SAVES)
        {
            int on = 0, all = 0;
            for (const CombinedDex::Source& s : d.sources) if (s.problem != "A ROM hack") { all++; on += s.on; }
            DrawDexRow(c, u, rx, ry, rww, rowH, chosen, focused, "Saves", std::to_string(on) + " / " + std::to_string(all), d.partial ? amber : text, {}, -1, -1);
        }
        else if (i == DEX_ROW_REGIONS)
        {
            const int all = (int)DexRegions().size() - 1;
            DrawDexRow(c, u, rx, ry, rww, rowH, chosen, focused, "Regions", std::to_string(all - (int)ch.regionsOff.size()) + " / " + std::to_string(all), text, {}, -1, -1);
        }
        else if (i == DEX_ROW_SHOW) DrawDexRow(c, u, rx, ry, rww, rowH, chosen, focused, "Show", "", text, acts, ch.show, chosen ? F.pact : -1);
        else if (i == DEX_ROW_VIEW) DrawDexRow(c, u, rx, ry, rww, rowH, chosen, focused, "View", "", text, acts, ch.view, chosen ? F.pact : -1);
        else
        {
            const DexRegion& r = regions[i - DEX_FIRST_REGION];
            int seen, caught, total;
            DexCount(d, r, seen, caught, &total);
            const bool off = i > DEX_FIRST_REGION && ch.regionsOff.count(r.name);
            DrawDexRow(c, u, rx, ry, rww, rowH, chosen, focused, r.name, std::to_string(caught) + " / " + std::to_string(total),
                           off ? hint : caught == total ? green : text, {}, -1, -1);
        }
    }
    // The right side: the chosen region (main page), what SAVES does, or the chosen Pokémon's entry.
    const int dx = stk ? L : L + lw + gap, dTop = stk ? top + lh + gap : top, dw = stk ? R - L : R - dx, dh = bottom - dTop;
    if (dh < (int)(80 * u)) return;
    Menu::FrostBox(c, solid, dx, dTop, dw, dh, 18 * u);
    // (Darker behind the Pokémon, so the wallpaper doesn't show through them.)
    Glass::Round(c, dx, dTop, dw, dh, 18 * u, 0x66101418u);
    const int ix = dx + (int)(22 * u), iw = dw - (int)(44 * u);
    int y = dTop + (int)(22 * u);
    if (ui.sub == 1)
    {
        GT(c, ix, y + 12 * u, "Saves", 22 * u, text, true);
        y += (int)(44 * u);
        const char* const lines[] = { "Choose which saves count in the Pokédex. A save that isn't yours, or a test, can be left out.",
                                      "A save found later counts until you say otherwise.",
                                      d.partial ? "A counted save can't be read, so the counts are partial." : "" };
        for (const char* l : lines)
        {
            if (!*l) continue;
            for (const std::string& w : WrapLines(LauncherText::Tr(l), 14 * u, iw, false)) { GT(c, ix, y, w, 14 * u, l == lines[2] ? amber : hint, false); y += (int)(22 * u); }
            y += (int)(8 * u);
        }
        return;
    }
    if (ui.sub == 3)
    {
        GT(c, ix, y + 12 * u, "Regions", 22 * u, text, true);
        y += (int)(44 * u);
        for (const std::string& w : WrapLines(LauncherText::Tr("Choose which regions count in the National total. A region left out is still shown on its own."), 14 * u, iw, false))
        { GT(c, ix, y, w, 14 * u, hint, false); y += (int)(22 * u); }
        return;
    }
    if (ui.sub == 2)
    {
        const std::vector<int> list = DexList(regions[std::clamp(ui.region, 0, (int)regions.size() - 1)]);
        if (list.empty()) return;
        DrawDexEntry(c, u, list[std::clamp(F.prow, 0, (int)list.size() - 1)], ix, y, iw, dh - (int)(44 * u));
        return;
    }
    // (The main page: the chosen region, or the National Pokédex while SAVES, SHOW or VIEW is chosen.)
    const DexRegion& r = regions[F.prow >= DEX_FIRST_REGION ? F.prow - DEX_FIRST_REGION : 0];
    int seen, caught, total;
    DexCount(d, r, seen, caught, &total);
    GT(c, ix, y + 12 * u, std::string(r.name) + " Pok\xC3\xA9" "dex", 22 * u, text, true);
    // (As "dex:caught" and so on: words are looked up without their case, and "Caught" is the entry's.)
    auto word = [](const char* k) { std::string t = LauncherText::Tr(std::string("dex:") + k); return t.compare(0, 4, "dex:") ? t : std::string(k); };
    std::string counts = std::to_string(caught) + " " + word("caught") + "   \xC2\xB7   " + std::to_string(seen) + " " +
                         word("seen") + "   \xC2\xB7   " + std::to_string(total) + " " + word("in all");
    if (total) counts += "   \xC2\xB7   " + std::to_string(caught * 100 / total) + "%";
    if (d.partial) counts += "   \xC2\xB7   " + LauncherText::Tr("Partial");
    GTFit(c, ix, y + 42 * u, counts, 14 * u, iw, d.partial ? amber : caught == total ? green : blue, true);
    DrawDexBar(c, u, ix, y + (int)(58 * u), iw, (int)(8 * u), caught, seen, total);
    y += (int)(82 * u);
    // (Who is counted, under the Pokémon.)
    std::string from = d.games.empty() ? std::string("No saves with a Pok\xC3\xA9" "dex yet: play a game and save it.") : LauncherText::Tr("From:") + " ";
    for (size_t k = 0; k < d.games.size(); k++) from += (k ? ", " : "") + d.games[k];
    if (!d.skipped.empty())
    {
        from += ".  " + LauncherText::Tr("Left out:") + " ";
        for (size_t k = 0; k < d.skipped.size(); k++) from += (k ? ", " : "") + d.skipped[k];
    }
    const int footH = (int)(46 * u);
    if (!strcmp(r.name, "National") && ch.view == 0 && ch.show == 0) DrawDexOverview(c, u, ix, y, iw, dTop + dh - footH - y - (int)(8 * u));
    else DrawDexSpecies(c, u, DexList(r), ix, y, iw, dTop + dh - footH - y, 0);
    const std::vector<std::string> lines = WrapLines(from, 12 * u, iw, false);
    int fy = dTop + dh - footH + (int)(10 * u);
    for (size_t k = 0; k < lines.size() && k < 2; k++, fy += (int)(17 * u)) GT(c, ix, fy, lines[k], 12 * u, hint, false);
}
#endif
