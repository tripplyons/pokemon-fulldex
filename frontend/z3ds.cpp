// Azahar's compressed 3DS dumps (.zcci, its Z3DS format): a 0x20-byte header (magic "Z3DS", the magic of
// what is inside, the header's size at 0x0A, the metadata's at 0x0C, the compressed size at 0x10 and the
// unpacked one at 0x18), the metadata, then seekable zstd. N3ds::Check unpacks one once to a .3ds beside it
// with this; it is set here, in the program itself, as zstd's decoder (thirdparty/zstd) is linked here.
#include "n3ds.h"
#include "thirdparty/zstd/zstd.h"

namespace {

FILE* OpenFile(const std::string& path, bool write)
{
#ifdef _WIN32
    return _wfopen(std::filesystem::u8path(path).wstring().c_str(), write ? L"wb" : L"rb");
#else
    return fopen(path.c_str(), write ? "wb" : "rb");
#endif
}

uint64_t Le(const unsigned char* p, int n)
{
    uint64_t v = 0;
    for (int i = n - 1; i >= 0; i--) v = v << 8 | p[i];
    return v;
}

// Unpacks from into to (written as to.part, then renamed). Returns "" or why it could not, for the list.
std::string Unpack(const std::string& from, const std::string& to)
{
    FILE* in = OpenFile(from, false);
    if (!in) return "COULD NOT OPEN IT";
    unsigned char h[0x20] = {};
    if (fread(h, 1, sizeof h, in) != sizeof h || memcmp(h, "Z3DS", 4) != 0) { fclose(in); return "NOT A .ZCCI MADE BY AZAHAR"; }
    if (memcmp(h + 4, "NCSD", 4) != 0) { fclose(in); return "NOT A CARTRIDGE DUMP INSIDE: THE 3DS GAMES NEED A .3DS DUMP"; }
    const uint64_t start = Le(h + 0x0A, 2) + Le(h + 0x0C, 4), packed = Le(h + 0x10, 8), size = Le(h + 0x18, 8);
    if (fseek(in, (long)start, SEEK_SET) != 0) { fclose(in); return "COULD NOT UNPACK IT: THE FILE IS DAMAGED"; }
    const std::string part = to + ".part";
    FILE* out = OpenFile(part, true);
    if (!out) { fclose(in); return "COULD NOT UNPACK IT: ITS FOLDER CANNOT BE WRITTEN"; }
    ZSTD_DCtx* z = ZSTD_createDCtx();
    std::vector<unsigned char> ib(ZSTD_DStreamInSize()), ob(ZSTD_DStreamOutSize());
    uint64_t left = packed, done = 0;
    bool damaged = !z, full = false;
    size_t r = 1;
    // (Once the input is all read, the decoder is called with none until it gives no more.)
    for (bool ended = false; !damaged && !full && !ended;)
    {
        size_t n = 0;
        if (left)
        {
            n = fread(ib.data(), 1, (size_t)std::min<uint64_t>(left, ib.size()), in);
            if (!n) { damaged = true; break; }
            left -= n;
        }
        ZSTD_inBuffer zi = { ib.data(), n, 0 };
        for (;;)
        {
            ZSTD_outBuffer zo = { ob.data(), ob.size(), 0 };
            r = ZSTD_decompressStream(z, &zo, &zi);
            if (ZSTD_isError(r)) { damaged = true; break; }
            if (zo.pos && fwrite(ob.data(), 1, zo.pos, out) != zo.pos) { full = true; break; }
            done += zo.pos;
            if (zi.pos == zi.size && zo.pos < zo.size) break;
        }
        ended = !left;
    }
    ZSTD_freeDCtx(z);
    fclose(in);
    full |= fclose(out) != 0;
    std::error_code ec;
    if (!full && !damaged && (r != 0 || done != size)) damaged = true;
    if (!full && !damaged) std::filesystem::rename(std::filesystem::u8path(part), std::filesystem::u8path(to), ec);
    if (full || damaged || ec)
    {
        std::filesystem::remove(std::filesystem::u8path(part), ec);
        fprintf(stderr, "[3ds] %s: unpacked %llu of %llu bytes\n", from.c_str(), (unsigned long long)done, (unsigned long long)size);
        return full ? "COULD NOT UNPACK IT: NOT ENOUGH ROOM ON THE DRIVE" : "COULD NOT UNPACK IT: THE FILE IS DAMAGED";
    }
    return "";
}

const bool kSet = (N3ds::g_unpackZ3ds = &Unpack, true);

}
