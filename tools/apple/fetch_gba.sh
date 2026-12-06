#!/usr/bin/env bash
# Prepares the GBA games for the Mac and iOS builds, as the PC, Linux, Android and Switch builds
# have them: the GBA player's sources from this checkout (gba/, the same as every other build),
# the pinned mGBA with patches/mgba-wide.patch applied, and the widescreen patches. The patches
# are built on the PC from the games' decompilations (Pokemon GBA Widescreen's setup.sh), so they
# come in the inputs: INPUTS/gba-patches (all of them, the ROM hacks' too, as the PC build has
# them), else the base games' in gba/wide-patches. Never a ROM. Writes INPUTS/gba.env, which the
# build scripts read. (Older inputs carried their own copy of gba/: used only when this checkout
# has none.)
set -euo pipefail
IN="${1:?which inputs folder? tools/apple/fetch_gba.sh INPUTS}"
IN="$(cd "$IN" && pwd)"
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
ENVF="$IN/gba.env"
rm -f "$ENVF"
SRC="$HERE/gba"
[ -f "$SRC/frontend/embed.h" ] || SRC="$IN/gba"
if [ ! -f "$SRC/frontend/embed.h" ]; then
    echo "No GBA sources in this checkout or the inputs (DS games only)"
    exit 0
fi
[ -f "$SRC/patches/mgba.commit" ] || { echo "gba/patches/mgba.commit is missing"; exit 1; }
[ -f "$SRC/patches/mgba-wide.patch" ] || { echo "gba/patches/mgba-wide.patch is missing"; exit 1; }
PATCHES="$IN/gba-patches"
[ -f "$PATCHES/emerald-wide.ips" ] || PATCHES="$SRC/wide-patches"
[ -f "$PATCHES/emerald-wide.ips" ] || { echo "no widescreen patches (inputs gba-patches/ or gba/wide-patches)"; exit 1; }
COMMIT="$(tr -d '[:space:]' < "$SRC/patches/mgba.commit")"
MGBA="$IN/mgba"
if [ ! -f "$MGBA/include/mgba/internal/gba/video.h" ]; then
    rm -rf "$MGBA"
    git init -q "$MGBA"
    git -C "$MGBA" remote add origin https://github.com/mgba-emu/mgba.git
    git -C "$MGBA" fetch -q --depth 1 origin "$COMMIT"
    git -C "$MGBA" checkout -q --force FETCH_HEAD
    git -C "$MGBA" apply "$SRC/patches/mgba-wide.patch"
fi
SRC="$(cd "$SRC" && pwd)"
MGBA="$(cd "$MGBA" && pwd)"
PATCHES="$(cd "$PATCHES" && pwd)"
{
    echo "SSR_GBA_DIR=$SRC"
    echo "GBAW_MGBA=$MGBA"
    echo "GBAW_PATCHES=$PATCHES"
} > "$ENVF"
echo "GBA games: $SRC, $(ls "$PATCHES"/*.ips | wc -l) widescreen patches from $PATCHES"
