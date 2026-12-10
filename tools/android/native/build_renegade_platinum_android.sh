#!/bin/sh
# build_renegade_platinum_android.sh -- the native Renegade Platinum 1.3.0 for FullDex on Android, from the ROM, in
# one command: the Android libntr kit for Platinum (build_android_ntr_kit.py --games platinum, with FullDex's wide
# view) and then the game (plat_build_android.py --hack).
#
#     tools/android/native/build_renegade_platinum_android.sh [ROM] [WORK]
#
# ROM   the hack's ROM (default: ~/Documents/roms/Pokemon Renegade Platinum (v1.3.0).nds)
# WORK  the build folder (default: ./rp-android-work). The game ends up in WORK/out/fulldex-native-platinum: copy
#       that folder beside the ROM on the phone (for example /sdcard/roms/fulldex-native-platinum).
#
# Environment (each optional):
#   FD_NDK                the Android NDK (default: $ANDROID_NDK_HOME, else Homebrew's 27.2.12479018)
#   FD_SDL2               FullDex for Android's SDL2 build, with lib/libSDL2.so and include/SDL2
#                         (default: build-android-deps/sdl2-arm64-v8a in this repository)
#   FD_NATIVE_BUILDER     a folder holding upstream's FullDex Native Builder plat/ and hgss/ folders
#   FD_NATIVE_BUILDER_TAR upstream's FullDex-Native-Builder-1.9-linux.tar.xz (or the 1.9.1 Mac one): its plat/ and
#                         hgss/ are unpacked into WORK/builder when FD_NATIVE_BUILDER is not set
#   FD_SUBPROJECTS        a folder of libntr, libntrsystem, ... clones to copy instead of cloning from GitHub
#   FD_PLAT_TGZ, FD_METANG_TGZ  the pokeplatinum and metang tarballs, instead of downloading them
#   FD_JOBS               compile jobs
# Exits non-zero, with the step that failed, when anything fails.
set -eu

HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../../.." && pwd)
ROM=${1:-"$HOME/Documents/roms/Pokemon Renegade Platinum (v1.3.0).nds"}
WORK=${2:-"$PWD/rp-android-work"}
mkdir -p "$WORK"
WORK=$(cd "$WORK" && pwd)
PY=${PYTHON:-python3}

NDK=${FD_NDK:-${ANDROID_NDK_HOME:-/opt/homebrew/share/android-commandlinetools/ndk/27.2.12479018}}
TC=$(ls -d "$NDK"/toolchains/llvm/prebuilt/* 2>/dev/null | head -n 1)
[ -n "$TC" ] || { echo "error: no Android NDK at $NDK (set FD_NDK)" >&2; exit 2; }
SDL2=${FD_SDL2:-"$REPO/build-android-deps/sdl2-arm64-v8a"}
if [ -z "${FD_SDL2:-}" ] && [ ! -f "$SDL2/lib/libSDL2.so" ]; then
    # (a git worktree: the main checkout's build folders)
    MAIN=$(cd "$REPO" && cd "$(git rev-parse --git-common-dir 2>/dev/null)/.." 2>/dev/null && pwd || true)
    [ -n "$MAIN" ] && SDL2="$MAIN/build-android-deps/sdl2-arm64-v8a"
fi
[ -f "$SDL2/lib/libSDL2.so" ] || { echo "error: no libSDL2.so in $SDL2/lib (set FD_SDL2)" >&2; exit 2; }
[ -f "$ROM" ] || { echo "error: no ROM at $ROM" >&2; exit 2; }

if [ -n "${FD_NATIVE_BUILDER:-}" ]; then
    B=$FD_NATIVE_BUILDER
else
    B="$WORK/builder"
    if [ ! -f "$B/plat/plat_build.py" ]; then
        TAR=${FD_NATIVE_BUILDER_TAR:-}
        [ -n "$TAR" ] && [ -f "$TAR" ] || { echo "error: set FD_NATIVE_BUILDER (a folder with plat/ and hgss/) or FD_NATIVE_BUILDER_TAR (upstream's builder tarball)" >&2; exit 2; }
        echo "step: builder"
        mkdir -p "$B"
        TOP=$(tar -tJf "$TAR" | head -n 1 | cut -d/ -f1)
        tar -xJf "$TAR" -C "$B" --strip-components=1 "$TOP/plat" "$TOP/hgss"
    fi
fi
[ -f "$B/plat/plat_build.py" ] && [ -f "$B/hgss/hgss_build.py" ] || { echo "error: no plat/plat_build.py and hgss/hgss_build.py in $B" >&2; exit 2; }

echo "step: kit"
set -- --ndk "$NDK" --sdl2-so "$SDL2/lib/libSDL2.so" --sdl2-inc "$SDL2/include/SDL2" \
       --out "$WORK/kit" --work "$WORK/kit-work" --games platinum
[ -n "${FD_SUBPROJECTS:-}" ] && set -- "$@" --reuse-subprojects "$FD_SUBPROJECTS"
"$PY" "$HERE/build_android_ntr_kit.py" "$@" > "$WORK/kit-build.log" 2>&1 || {
    tail -n 20 "$WORK/kit-build.log" >&2; echo "error: the kit did not build, see $WORK/kit-build.log" >&2; exit 1; }
tail -n 1 "$WORK/kit-build.log"

echo "step: game"
set -- --hack --rom "$ROM" --work "$WORK/game" --kit "$WORK/kit/plat" --ndk "$NDK" \
       --clang "$TC/bin/clang" --lld "$TC/bin/ld.lld" --out "$WORK/out"
[ -n "${FD_PLAT_TGZ:-}" ] && set -- "$@" --tgz "$FD_PLAT_TGZ"
[ -n "${FD_METANG_TGZ:-}" ] && set -- "$@" --metang-tgz "$FD_METANG_TGZ"
[ -n "${FD_JOBS:-}" ] && set -- "$@" --jobs "$FD_JOBS"
PYTHONPATH="$B/plat:$B/hgss${PYTHONPATH:+:$PYTHONPATH}" "$PY" "$HERE/plat_build_android.py" "$@"
