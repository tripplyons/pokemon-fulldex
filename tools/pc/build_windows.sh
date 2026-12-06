#!/usr/bin/env bash
# Builds the PC all-games program on Windows itself, in MSYS2's MINGW64 shell, instead of on Linux
# or WSL with a cross compiler as tools/pc/build_all.sh does. Only the program is built: put it
# beside an unpacked download, whose SDL2.dll and data/ it uses as they are.
#
#   tools/pc/build_windows.sh your-soulsilver-us.nds
#
# Needs MSYS2 (https://www.msys2.org; winget install MSYS2.MSYS2) and, in its MINGW64 shell:
#   pacman -S --needed git curl mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja mingw-w64-x86_64-python
#
# The result: build-pc-windows-native/Pokemon Fulldex.exe. The SoulSilver ROM is read only for the
# addresses in SoulSilver and HeartGold's tables, as for build_all.sh; the program holds nothing of
# the games. The fixed versions (decompilations, SDL2) are build_all.sh's own, read from it.
# Not in this build, unlike the download: the GBA games (SSR_GBA_DIR), the online parts (the Hub,
# the theme Gallery, Google Drive cloud saves) and the game list's pictures (SSR_PC_ART).
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$HERE"
ROM="${1:-}"

say() { printf '\n== %s\n' "$*"; }
fail() { printf '\nerror: %s\n' "$*" >&2; exit 1; }

case "${MSYSTEM:-}" in
    MINGW64|UCRT64) ;;
    *) fail "run this in MSYS2's MINGW64 shell (Start menu: MSYS2 MINGW64)" ;;
esac
[ -n "$ROM" ] || fail "give your SoulSilver ROM (US): tools/pc/build_windows.sh your-soulsilver-us.nds"
[ -f "$ROM" ] || fail "no such file: $ROM"
[ "$(dd if="$ROM" bs=1 skip=12 count=4 2>/dev/null)" = IPGE ] ||
    fail "$ROM is not Pokemon SoulSilver (US, game code IPGE): the tables are made from it"
ROM="$(cygpath -m "$(cd "$(dirname "$ROM")" && pwd)/$(basename "$ROM")")"
for tool in git curl gcc g++ cmake ninja strip; do
    command -v "$tool" >/dev/null ||
        fail "$tool is not installed (pacman -S --needed git curl mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja mingw-w64-x86_64-python)"
done
PY="$(command -v python3 || command -v python || true)"
[ -n "$PY" ] || fail "Python is not installed (pacman -S mingw-w64-x86_64-python)"

# The decompilations' and SDL2's fixed versions, as build_all.sh has them.
eval "$(grep -E '^(BW2_DECOMP|BW2_COMMIT|W2_COMMIT|BW1_DECOMP|BW1_COMMIT|SDL_VERSION|SDL_URL|SDL_SHA256)=' tools/pc/build_all.sh)"

# The symbol files of a decompilation at a fixed version, without the rest of it. (The sparse
# paths start with /: MSYS2 must not turn them into Windows paths.)
fetch_symbols() { # dir url commit paths...
    local dir="$1" url="$2" commit="$3"
    shift 3
    if [ ! -d "$dir/.git" ]; then
        git init -q "$dir"
        git -C "$dir" remote add origin "$url"
    fi
    MSYS2_ARG_CONV_EXCL='*' git -C "$dir" sparse-checkout set --no-cone "$@"
    git -C "$dir" fetch -q --depth 1 --filter=blob:none origin "$commit"
    git -C "$dir" checkout -q --force FETCH_HEAD
}

# SoulSilver and HeartGold's tables (addresses only).
if [ ! -f gen/sources.cmake ]; then
    say "SoulSilver's tables, from $ROM"
    "$PY" tools/recomp.py --rom "$ROM" --layout layouts/soulsilver-us.json melonDS/src gen
    "$PY" tools/apps.py --layout layouts/soulsilver-us.json gen
fi
"$PY" tools/soulsilver/tables_only.py gen build-gen-tables

# The function tables: the program reads data/funcs from the download, but the portable
# profiles built into it (rc_portable.cpp) are made from them.
DATA="$HERE/build-pc-data"
rm -rf "$DATA"
mkdir -p "$DATA/funcs"
say "The function tables, from the decompilations' symbol files"
fetch_symbols build-decomp-pokebw2 "$BW2_DECOMP" "$BW2_COMMIT" \
    '/config/b2_us/arm9/symbols.txt' '/config/b2_us/arm9/*/symbols.txt' '/config/b2_us/arm9/overlays/*/symbols.txt'
fetch_symbols build-decomp-pokew2 "$BW2_DECOMP" "$W2_COMMIT" \
    '/config/w2_us/arm9/symbols.txt' '/config/w2_us/arm9/*/symbols.txt' '/config/w2_us/arm9/overlays/*/symbols.txt'
fetch_symbols build-decomp-aletheia "$BW1_DECOMP" "$BW1_COMMIT" '/layout/function_addrs.tsv'
"$PY" tools/bw2/funcmap.py build-decomp-pokebw2/config/b2_us/arm9 - "$DATA/funcs/IREO.txt"
"$PY" tools/bw2/funcmap.py build-decomp-pokew2/config/w2_us/arm9 - "$DATA/funcs/IRDO.txt"
"$PY" tools/bw1/funcmap.py build-decomp-aletheia/layout/function_addrs.tsv - "$DATA/funcs/IRBO.txt"
"$PY" tools/bw1/funcmap.py build-decomp-aletheia/layout/function_addrs.tsv - "$DATA/funcs/IRAO.txt" --white
cp tools/platinum/CPUE.txt "$DATA/funcs/CPUE.txt"
cp tools/platinum/ADAE.txt "$DATA/funcs/ADAE.txt"
"$PY" tools/shift_table.py --all "$DATA/funcs"
cp tools/regions/*.txt "$DATA/funcs/"
"$PY" tools/regions/package_profiles.py --funcs "$DATA/funcs" --portable "$HERE/build-gen-tables/rc_portable.cpp"

# SDL2 for Windows: SDL's own MinGW package, the same SDL2.dll the download has.
DEPS="$HERE/build-pc-deps"
SDL_ROOT="$DEPS/SDL2-$SDL_VERSION/x86_64-w64-mingw32"
if [ ! -f "$SDL_ROOT/include/SDL2/SDL.h" ]; then
    say "SDL2 $SDL_VERSION for Windows (SDL's MinGW package)"
    mkdir -p "$DEPS"
    curl -fsSL -o "$DEPS/sdl2.tar.gz" "$SDL_URL"
    echo "$SDL_SHA256  $DEPS/sdl2.tar.gz" | sha256sum -c --quiet ||
        fail "SDL2's package does not match its checksum: $DEPS/sdl2.tar.gz"
    tar -xzf "$DEPS/sdl2.tar.gz" -C "$DEPS"
fi

# The build, with build_all.sh's settings, by MSYS2's own compiler. (Windows paths for CMake.)
say "Compiling for Windows"
OUTDIR=build-pc-windows-native
cmake -S . -B "$OUTDIR" -G Ninja -DCMAKE_BUILD_TYPE=Release -DSSR_JIT=ON -DSSR_PC_ALL_GAMES=ON -DSSR_PNG=OFF \
    -DSSR_GPU3D=ON -DSSR_PORTABLE_X86=ON -DSSR_GENERATED_DIR="$(cygpath -m "$HERE/build-gen-tables")" \
    -DSSR_PC_ART= -DSSR_GBA_DIR= -DSDL2_DIR="$(cygpath -m "$HERE/tools/pc/sdl2-mingw")" \
    -DSSR_SDL2_ROOT="$(cygpath -m "$SDL_ROOT")" >/dev/null
ninja -C "$OUTDIR" ssrecomp
cp "$OUTDIR/ssrecomp.exe" "$OUTDIR/Pokemon Fulldex.exe"
strip "$OUTDIR/Pokemon Fulldex.exe"
say "Done: $(cygpath -w "$HERE/$OUTDIR/Pokemon Fulldex.exe")"
echo "Copy it beside your download's Pokemon Fulldex.exe (under another name to keep both); it uses that folder's SDL2.dll and data."
