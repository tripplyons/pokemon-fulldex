// Older 3DS ROM hacks, which keep their game's title id (n3ds.h): one made of mods (a folder with Luma3DS's
// luma/titles/<title id>) played over the player's own dump of its game, and one made into a .3ds told from its
// game by the title in its icon; each listed beside the game, in a folder of its own, with a save of its own.
// Synthetic dumps, folders and a synthetic program only: no real ROM, hack, kit, user data or game process is used.
#include "n3ds.h"
#include <cassert>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;

static void Put64(std::string& d, size_t at, uint64_t v) { for (int i = 0; i < 8; i++) d[at + i] = (char)(v >> (8 * i)); }
static void Put32(std::string& d, size_t at, uint32_t v) { for (int i = 0; i < 4; i++) d[at + i] = (char)(v >> (8 * i)); }
static uint64_t Get64(const std::string& d, size_t at) { uint64_t v = 0; for (int i = 7; i >= 0; i--) v = v << 8 | (unsigned char)d[at + i]; return v; }

// (Layout: NCSD header; the first partition at 0x4000: NCCH header, extended header (0x800), ExeFS at 0xA00
// into the partition (.code 0x200, icon 0x36C0), then 0x2000 bytes standing for the RomFS.)
const size_t kNcch = 0x4000, kExefs = kNcch + 0xA00, kCode = kExefs + 0x200, kIcon = kCode + 0x200, kData = kIcon + 0x36C0;
static std::string MakeDump(uint64_t id, const char* product, const std::u16string& title, char code, char data)
{
    std::string d(kData + 0x2000, '\0');
    memcpy(&d[0x100], "NCSD", 4);
    Put64(d, 0x108, id);
    Put32(d, 0x120, (uint32_t)(kNcch / 0x200));
    Put32(d, 0x124, (uint32_t)((d.size() - kNcch) / 0x200));
    Put64(d, 0x190, id);
    memcpy(&d[kNcch + 0x100], "NCCH", 4);
    Put64(d, kNcch + 0x108, id);
    Put64(d, kNcch + 0x118, id);
    memcpy(&d[kNcch + 0x150], product, strlen(product));
    Put32(d, kNcch + 0x180, 0x400);
    d[kNcch + 0x18F] = 4; // (decrypted, marked so)
    Put32(d, kNcch + 0x1A0, (uint32_t)((kExefs - kNcch) / 0x200));
    Put64(d, kNcch + 0x200 + 0x1C8, id);
    Put64(d, kNcch + 0x200 + 0x200, id);
    Put64(d, kNcch + 0x200 + 0x600, id);
    {
        Sha256 s;
        s.Add((const uint8_t*)&d[kNcch + 0x200], 0x400);
        uint8_t h[32];
        s.Digest(h);
        memcpy(&d[kNcch + 0x160], h, 32);
    }
    memcpy(&d[kExefs], ".code", 5);
    Put32(d, kExefs + 8, 0);
    Put32(d, kExefs + 12, 0x200);
    if (!title.empty())
    {
        memcpy(&d[kExefs + 16], "icon", 4);
        Put32(d, kExefs + 16 + 8, 0x200);
        Put32(d, kExefs + 16 + 12, 0x36C0);
        memcpy(&d[kIcon], "SMDH", 4);
        for (size_t i = 0; i < title.size(); i++) { d[kIcon + 0x208 + 2 * i] = (char)(title[i] & 0xFF); d[kIcon + 0x209 + 2 * i] = (char)(title[i] >> 8); }
    }
    memset(&d[kCode], code, 0x200);
    d[kExefs + 0x1E0] = code; // (the header's hash of .code changes with it)
    memset(&d[kData], data, 0x2000);
    return d;
}
static void Write(const fs::path& p, const std::string& d) { std::ofstream(p, std::ios::binary).write(d.data(), (std::streamsize)d.size()); }
static std::string Read(const fs::path& p) { std::ifstream f(p, std::ios::binary); return std::string(std::istreambuf_iterator<char>(f), {}); }
static size_t Lines(const fs::path& p) { return N3ds::ReadLines(p.string()).size(); }
static void Touch(const fs::path& p, int seconds) { fs::last_write_time(p, fs::last_write_time(p) + std::chrono::seconds(seconds)); }
static void PrepareAndWait(const std::string& appDir, const Launcher::Game& g)
{
    N3ds::StartPrepare(appDir, g);
    N3ds::P().th.join();
    const auto s = N3ds::Peek();
    if (s.failed) { std::cerr << "preparing failed: " << s.error << "\n"; std::exit(1); }
    N3ds::Ack();
}

static void Put(const fs::path& p, const std::string& d) { fs::create_directories(p.parent_path()); Write(p, d); }

int main(int argc, char** argv)
{
    assert(argc == 2);
    const fs::path root = fs::absolute(argv[1]);
    const fs::path program = root / "3ds/program/pokemon-oras";
    fs::create_directories(program.parent_path());
    std::ofstream(program) << "#!/bin/sh\n"
                              "if [ \"$1\" = --prepare ]; then echo \"$2\" >> prepare-calls.txt; printf 'step translate\\nprogress 1 1\\n'; : > title.so; exit 0; fi\n"
                              "cat rom.txt >> play-calls.txt; if [ -f mods.txt ]; then cat mods.txt >> mods-calls.txt; fi\n";
    fs::permissions(program, fs::perms::owner_all);
    const fs::path roms = root / "roms";
    fs::create_directories(roms);
    const uint64_t kOr = 0x000400000011C400ull;
    const std::string omega = MakeDump(kOr, "CTR-P-ECRA", u"Pok\u00e9mon Omega Ruby", 1, 1);
    Write(roms / "Pokemon Omega Ruby.3ds", omega);
    // (Rising Ruby as it comes for Luma3DS: luma/titles/<title id> with its RomFS files and its code.)
    const fs::path rising = roms / "Rising Ruby", titleDir = rising / "luma/titles/000400000011C400";
    Put(titleDir / "romfs/a/0/1/3", "data");
    Put(titleDir / "code.bin", "code");
    // (A luma folder straight in the ROMs folder: the game's own mods, read by its program, not a hack of its own.)
    Put(roms / "luma/titles/000400000011C400/romfs/x", "x");
    // (Sinking Sapphire as an Azahar folder, with no Alpha Sapphire dump: not listed, and the list says why.)
    Put(roms / "Sinking Sapphire/mods/000400000011C500/romfs/a/0/1/3", "data");
    // (Glowing Garnet made into a .3ds with Omega Ruby's title id: told apart by the title in its icon.)
    const std::string garnet = MakeDump(kOr, "CTR-P-ECRA", u"Pok\u00e9mon Glowing Garnet", 3, 3);
    Write(roms / "Glowing Garnet.3ds", garnet);

    assert(N3ds::ModsHackOf(rising.string()) && std::string(N3ds::ModsHackOf(rising.string())->code) == "ECRA");
    assert(!N3ds::ModsHackOf((roms / "luma").string()));
    {
        std::string p = (roms / "Pokemon Omega Ruby.3ds").string();
        N3ds::Hack h;
        assert(N3ds::Check(p, true, &h) && h.id.empty());
        p = (roms / "Glowing Garnet.3ds").string();
        const N3ds::Title* t = N3ds::Check(p, true, &h);
        assert(t && std::string(t->code) == "ECRA" && h.id == "000400000011C400-pokemon-glowing-garnet" && h.name == "POKEMON GLOWING GARNET");
        // (where hacks are not played it is listed as its game, as before)
        assert(N3ds::Check(p) && std::string(N3ds::Check(p)->code) == "ECRA");
    }

    std::vector<Launcher::Game> games;
    N3ds::SkipNote().clear(); N3ds::SkipRank() = 0;
    N3ds::AddPc({ roms.string() }, root.string(), games);
    const Launcher::Game* base = nullptr;
    const Launcher::Game* rr = nullptr;
    const Launcher::Game* gg = nullptr;
    for (const Launcher::Game& g : games) (g.modsDump.empty() ? (g.hack ? gg : base) : rr) = &g;
    assert(games.size() == 3 && base && rr && gg);
    assert(N3ds::SkipNote() == "Sinking Sapphire: A 3DS ROM HACK FOLDER: PUT YOUR OWN DUMP OF ITS GAME IN YOUR ROMS FOLDER TOO");
    UiLang::Set("es");
    assert(UiLang::Tr(N3ds::SkipNote()) == "Sinking Sapphire: UNA CARPETA DE ROM HACK DE 3DS: PON TAMBI\u00c9N TU PROPIO VOLCADO DE SU JUEGO EN TU CARPETA DE ROMS");
    UiLang::Set("en");
    assert(rr->name == "RISING RUBY" && rr->hack && rr->code == "ECRA" && rr->rom == rising.string());
    assert(rr->modsDump == (roms / "Pokemon Omega Ruby.3ds").string());
    assert(rr->folder == (root / "3ds/000400000011C400-rising-ruby").string() && base->folder == (root / "3ds/000400000011C400").string());
    assert(gg->folder == (root / "3ds/000400000011C400-pokemon-glowing-garnet").string());
    assert(N3ds::SaveName(*base) == "omegaruby.sav" && N3ds::SaveName(*rr) == "hack-rising-ruby.sav" && N3ds::SaveName(*gg) == "hack-glowing-garnet.sav");
    assert(N3ds::GameSave(*rr) == rr->folder + "/data/user/savedata/000400000011C400/main");
    assert(Launcher::IsHack(*rr) && Launcher::IsHack(*gg) && !Launcher::IsHack(*base));
    const Launcher::Game hack = *rr, glowing = *gg, game = *base;
    const fs::path folder = hack.folder;

    // Made of mods: built over the player's own dump, the program told the hack's folder; the dump and the
    // folder untouched.
    assert(!N3ds::Prepared(hack) && N3ds::Play(root.string(), hack) == -1);
    PrepareAndWait(root.string(), hack);
    assert(Read(roms / "Pokemon Omega Ruby.3ds") == omega && Read(titleDir / "code.bin") == "code");
    assert(N3ds::ReadLines((folder / "prepare-calls.txt").string()) == std::vector<std::string>{ (roms / "Pokemon Omega Ruby.3ds").string() });
    assert(N3ds::ReadLines((folder / "mods.txt").string()) == std::vector<std::string>{ rising.string() });
    assert(!fs::exists(folder / "game.3ds") && N3ds::Prepared(hack));
    assert(N3ds::ReadLines((folder / "game-code.txt").string())[0] == N3ds::ModsPrint(hack));
    assert(N3ds::Play(root.string(), hack) == 0);
    assert(N3ds::ReadLines((folder / "play-calls.txt").string()).back() == (roms / "Pokemon Omega Ruby.3ds").string());
    assert(N3ds::ReadLines((folder / "mods-calls.txt").string()).back() == rising.string());

    // Its data alone changed: ready at once, its code not built again.
    Put(titleDir / "romfs/a/0/1/3", "new data");
    Touch(titleDir / "romfs/a/0/1/3", 10);
    assert(N3ds::Prepared(hack));
    // Its code changed (a new version): built again.
    Put(titleDir / "code.bin", "new code");
    Touch(titleDir / "code.bin", 20);
    assert(!N3ds::Prepared(hack) && N3ds::Play(root.string(), hack) == -1);
    PrepareAndWait(root.string(), hack);
    assert(Lines(folder / "prepare-calls.txt") == 2 && N3ds::Prepared(hack));
    // (A module of its own in its RomFS counts as code too.)
    Put(titleDir / "romfs/DllBattle.cro", "cro");
    assert(!N3ds::Prepared(hack));

    // The game itself: its own folder, no mods named for it.
    PrepareAndWait(root.string(), game);
    assert(!fs::exists(fs::path(game.folder) / "mods.txt") && N3ds::Prepared(game));
    assert(N3ds::ReadLines((fs::path(game.folder) / "prepare-calls.txt").string())[0] == (roms / "Pokemon Omega Ruby.3ds").string());

    // The .3ds with its game's title id: from a copy in its own folder, as a hack with its own title id is.
    PrepareAndWait(root.string(), glowing);
    assert(Read(roms / "Glowing Garnet.3ds") == garnet && Read(fs::path(glowing.folder) / "game.3ds").size() == garnet.size());
    assert(N3ds::ReadLines((fs::path(glowing.folder) / "prepare-calls.txt").string())[0] == (fs::path(glowing.folder) / "game.3ds").string());
    assert(N3ds::Prepared(glowing) && !fs::exists(fs::path(glowing.folder) / "mods.txt"));
    std::cout << "Older 3DS ROM hacks: mods folders over the game's dump and .3ds hacks with the game's title id, each with its own folder and save.\n";
}
