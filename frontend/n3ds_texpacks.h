// HD texture packs for Put On My Switch and Put On My Phone (n3ds_setup.h, Windows): while the dialog is open the
// player drags a pack's folder, or its .zip / .7z / .rar, onto FullDex's window, and it goes with the game:
//   Switch (the SD card or a folder): <the game's folder>/data/hd-textures/<the pack's name>, the folder the
//     3DS engine reads its pack from (omega-nx hd.rs, the data folder's hd-textures).
//   Phone: 3ds\for-phone\<title id>-hd-textures, copied to the phone beside <title id>.so, where FullDex on
//     the phone finds it (n3ds.h, AddAndroid) and tells the engine (ZAKURO_HD_TEXTURES).
// Only Citra's picture names are taken from a folder (tex1_<w>x<h>_<hash>_<format>.png, its subfolders kept);
// an archive is unpacked as it is with Windows' own tar.exe, as the Builder's tools are. Each pack is checked as
// it is dropped, on a thread of its own: how many pictures it has, so a folder of something else says so at once.
// Included by n3ds_setup.h, inside namespace N3ds.
#pragma once
#include <memory>

// (n3ds_setup.h: a command run hidden, its output line by line)
inline int SetupRun(const std::wstring& cmd, const std::string& dir, const std::function<void(const std::string&)>& take, HANDLE job);

struct TexPack
{
    std::string path, name;    // (what was dropped, and the folder it goes in: its own name)
    std::atomic<int> pictures { -1 }; // (-1 while it is checked)
    std::atomic<unsigned long long> bytes { 0 };
    bool added = false;        // (copied with the game this time)
};
using TexPacks = std::vector<std::shared_ptr<TexPack>>;

inline std::string TexLower(std::string s) { for (char& ch : s) ch = (char)tolower((unsigned char)ch); return s; }
// A picture of a pack: Citra's name for a replaced texture, tex1_<w>x<h>_<hash>_<format>.png.
inline bool IsTexPicture(const std::string& fileName)
{
    const std::string n = TexLower(fileName);
    return n.size() > 13 && n.rfind("tex1_", 0) == 0 && EndsWith(n, ".png");
}
inline bool IsTexArchive(const std::string& path)
{
    const std::string n = TexLower(path);
    return EndsWith(n, ".zip") || EndsWith(n, ".7z") || EndsWith(n, ".rar");
}
// The pictures in an archive, by its list (tar.exe -tf): no unpacking.
inline int TexArchivePictures(const std::string& archive)
{
    int n = 0;
    SetupRun(L"tar.exe -tf \"" + W(archive) + L"\"", "", [&](const std::string& l) {
        const size_t s = l.find_last_of("/\\");
        if (IsTexPicture(s == std::string::npos ? l : l.substr(s + 1))) n++;
    }, nullptr);
    return n;
}
// A folder's pictures, and any archives in it (as a pack is often shared: XY.7z beside a .zip).
inline void TexFolderScan(const std::string& dir, int& pictures, unsigned long long& bytes, std::vector<std::string>* archives)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(W(dir), fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec))
    {
        if (!it->is_regular_file(ec)) continue;
        const std::string p = it->path().u8string(), fn = it->path().filename().u8string();
        if (IsTexPicture(fn)) { pictures++; bytes += it->file_size(ec); }
        else if (IsTexArchive(p) && archives) archives->push_back(p);
    }
}
inline void TexCheck(const std::shared_ptr<TexPack>& p)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    int pictures = 0;
    unsigned long long bytes = 0;
    if (fs::is_directory(W(p->path), ec))
    {
        std::vector<std::string> archives;
        TexFolderScan(p->path, pictures, bytes, &archives);
        for (const std::string& a : archives) { pictures += TexArchivePictures(a); bytes += fs::file_size(W(a), ec); }
    }
    else
    {
        pictures = TexArchivePictures(p->path);
        bytes = fs::file_size(W(p->path), ec);
    }
    p->bytes = bytes;
    p->pictures = pictures;
    fprintf(stderr, "[3ds setup] texture pack %s: %d pictures, %.0f MB\n", p->path.c_str(), pictures, bytes / 1048576.0);
}
// A pack's own folder name: the folder's or the archive's name, with nothing a FAT32 card refuses.
inline std::string TexPackName(const std::string& path)
{
    std::filesystem::path p = std::filesystem::u8path(path);
    std::string n = (IsTexArchive(path) ? p.stem() : p.filename()).u8string();
    for (char& ch : n) if (strchr("<>:\"/\\|?*", ch) || (unsigned char)ch < 32) ch = '_';
    while (!n.empty() && (n.back() == '.' || n.back() == ' ')) n.pop_back();
    return n.empty() ? "pack" : n;
}
// Where the packs go for this build: the game's data/hd-textures (Switch), or <title id>-hd-textures beside the phone's code.
inline std::string TexDest(int kind, const std::string& out, const std::string& id)
{
    return kind == 1 ? out + "/data/hd-textures" : out + "/" + id + "-hd-textures";
}
// One pack copied in (its pictures, as they are laid out) or unpacked; done counts the pictures so far.
// false: something could not be written.
inline bool TexCopy(const TexPack& p, const std::string& dest, const std::function<void(int)>& done, HANDLE job)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    const std::string to = dest + "/" + p.name;
    fs::create_directories(W(to), ec);
    if (ec) return false;
    int n = 0;
    auto unpack = [&](const std::string& archive, const std::string& into) {
        fs::create_directories(W(into), ec);
        const int rc = SetupRun(L"tar.exe -xf \"" + W(archive) + L"\" -C \"" + W(into) + L"\"", "", [](const std::string& l) { fprintf(stderr, "[3ds setup] %s\n", l.c_str()); }, job);
        if (rc != 0) return false;
        int got = 0; unsigned long long b = 0;
        TexFolderScan(into, got, b, nullptr);
        n += got; done(n);
        return true;
    };
    if (!fs::is_directory(W(p.path), ec)) return unpack(p.path, to);
    const fs::path root = fs::u8path(p.path);
    for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec))
    {
        if (!it->is_regular_file(ec)) continue;
        const std::string fn = it->path().filename().u8string();
        const fs::path rel = it->path().lexically_relative(root);
        if (IsTexArchive(it->path().u8string()))
        {
            if (!unpack(it->path().u8string(), (fs::u8path(to) / rel).replace_extension().u8string())) return false;
            continue;
        }
        if (!IsTexPicture(fn)) continue;
        const fs::path target = fs::u8path(to) / rel;
        std::error_code e2;
        // (a picture there already, the same size: from an earlier build, kept)
        if (fs::file_size(target, e2) == it->file_size(e2) && !e2) { if (++n % 200 == 0) done(n); continue; }
        fs::create_directories(target.parent_path(), e2);
        fs::copy_file(it->path(), target, fs::copy_options::overwrite_existing, e2);
        if (e2) { fprintf(stderr, "[3ds setup] texture pack: %s: %s\n", target.u8string().c_str(), e2.message().c_str()); return false; }
        if (++n % 200 == 0) done(n);
    }
    done(n);
    return true;
}
