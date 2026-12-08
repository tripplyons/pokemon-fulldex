// #323: the game menu's Launch With OpenGL row (item 12, under Play) only when PopupGl() is set
// (Android, a 3DS game, and the kit can force OpenGL); without it the menu is as before.
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "launcher.h"
#include <cstdio>
#include <cstdlib>
const LauncherFontInfo kLauncherFonts[] = {{"noto", "Noto", "Sans", nullptr, nullptr, 1}};
const int kLauncherFontCount = 1;
namespace CloudSaves { Settings LoadSettings(const std::string&) { return {}; } }
namespace HubLink { Status Snapshot() { return {}; } int Version() { return 0; } }
namespace ThemePack {
bool Jpeg(const uint32_t*, int, int, int, std::vector<unsigned char>&) { return false; }
bool ZipRead(const std::string&, std::map<std::string, std::vector<unsigned char>>&, size_t, const std::string&) { return false; }
bool ZipWrite(const std::string&, const std::vector<std::pair<std::string, std::vector<unsigned char>>>&) { return false; }
}
namespace Achievements { bool HttpRequest(const HttpCall&, int&, std::string&, std::string&) { return false; } }
static int fails = 0, checks = 0;
static void check(bool ok, const char* what) { checks++; printf("  %s  %s\n", ok ? "ok" : "FAIL", what); if (!ok) fails++; }
int main()
{
    Launcher::Game g; g.platform = Launcher::N3DS;
    Launcher::Popup3ds() = false;
    Launcher::PopupGl() = false;
    const int base = Launcher::PopupCount();
    std::vector<int> before;
    for (int r = 0; r < base; r++) before.push_back(Launcher::PopupItem(r));
    bool any12 = false;
    for (int r = 0; r < base; r++) any12 |= before[r] == 12;
    check(base == Launcher::PopupBase(), "row hidden (older kit / not a 3DS game): the same row count as before");
    check(!any12, "row hidden: no row is Launch With OpenGL");
    Launcher::PopupGl() = true;
    check(Launcher::PopupCount() == base + 1, "row shown: one more row");
    check(Launcher::PopupItem(0) == 0, "row shown: Play first");
    check(Launcher::PopupItem(1) == 12, "row shown: Launch With OpenGL right under Play");
    check(Launcher::PopupLabel(g, 12) == "Launch With OpenGL", "its label");
    bool same = true;
    for (int r = 1; r < base; r++) same &= Launcher::PopupItem(r + 1) == before[r];
    check(same, "row shown: every other row the same item, one lower");
    check(Launcher::PopupItem(base) != 12 && Launcher::PopupItem(base) == before[base - 1], "row shown: the last row is the old last row");
    Launcher::PopupGl() = false;
    check(Launcher::PopupCount() == base && Launcher::PopupItem(1) == before[1], "cleared again: as before");
    printf("%s %d checks\n", fails ? "FAIL" : "PASS", checks);
    return fails ? 1 : 0;
}
