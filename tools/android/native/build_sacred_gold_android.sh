#!/bin/sh
# build_sacred_gold_android.sh -- FullDex's native Sacred Gold (a HeartGold hack) for Android arm64, from the ROM, in
# one command: the Android libntr kit for HeartGold (build_android_ntr_kit.py --games heartgold), then the game
# (hgss_build_android.py --hack), which takes the hack's Poke Mart lists from its ARM9 (tools/native/hacks/hgss).
#
#     tools/android/native/build_sacred_gold_android.sh [ROM] [WORK]
#
# ROM   default: /Users/tripp/Documents/roms/Pokemon SacredGold.nds (any HeartGold or SoulSilver hack of its kind)
# WORK  default: ./build-sacred-gold-android. The game's folder comes out as WORK/out/fulldex-native-heartgold
#       (fulldex-native-heartgold.so, firmware.bin, roms.txt): copy it beside the ROM on the phone (for example
#       /sdcard/roms/fulldex-native-heartgold) and FullDex for Android plays the ROM natively.
#
# Inputs, by environment (defaults are this Mac's):
#   NDK          the Android NDK (27.2.12479018)
#   SDL2_SO      FullDex for Android's own arm64 libSDL2.so;  SDL2_INC its headers (the folder SDL.h is in)
#   BUILDER      upstream's FullDex Native Builder 1.9 folder (hgss/ and plat/: hgss_build.py, hgss_gen.py, ...).
#                It is copied into WORK, never changed in place.
#   SUBPROJECTS  checkouts of libntr, libntrsystem, libntrwifi, libntrdwc, libvct (else cloned from GitHub)
#   FIRMWARE     a firmware.bin for the kit (else the game's own dwc_nv.bin)
#   TGZ          pokeheartgold-pc at the builder's pin (else downloaded)
#   JOBS         compile jobs
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
ROM=${1:-/Users/tripp/Documents/roms/Pokemon SacredGold.nds}
WORK=${2:-$PWD/build-sacred-gold-android}
NB=$HOME/.bb/thread-storage/thr_seg8cqit5x/native-builder
NDK=${NDK:-/opt/homebrew/share/android-commandlinetools/ndk/27.2.12479018}
SDL2_SO=${SDL2_SO:-$HOME/projects/fulldex/build-android-deps/sdl2-arm64-v8a/lib/libSDL2.so}
SDL2_INC=${SDL2_INC:-$HOME/projects/fulldex/build-android-deps/sdl2-arm64-v8a/include/SDL2}
BUILDER=${BUILDER:-$NB/FullDex-Native-Builder-1.9}
SUBPROJECTS=${SUBPROJECTS:-$NB/upstream-subprojects}
FIRMWARE=${FIRMWARE:-$NB/android-ntr-kit/hgss-soulsilver/firmware.bin}
ENET_TGZ=${ENET_TGZ:-$NB/android-ntr-kit-work/enet.tar.gz}
TGZ=${TGZ:-$NB/ss-work/pokeheartgold-pc-3dcaea9.tar.gz}
JOBS=${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || nproc)}
PY=${PYTHON:-python3}

[ -f "$ROM" ] || { echo "error: no ROM at $ROM" >&2; exit 1; }
[ -d "$NDK" ] || { echo "error: no Android NDK at $NDK (set NDK)" >&2; exit 1; }
[ -f "$SDL2_SO" ] || { echo "error: no libSDL2.so at $SDL2_SO (set SDL2_SO)" >&2; exit 1; }
[ -f "$SDL2_INC/SDL.h" ] || { echo "error: no SDL.h in $SDL2_INC (set SDL2_INC)" >&2; exit 1; }
[ -f "$BUILDER/hgss/hgss_build.py" ] || { echo "error: no FullDex Native Builder at $BUILDER (set BUILDER)" >&2; exit 1; }
TC=$(ls -d "$NDK"/toolchains/llvm/prebuilt/* | head -1)
mkdir -p "$WORK"; WORK=$(cd "$WORK" && pwd)

# upstream's builder, copied so that nothing is written beside the original
rm -rf "$WORK/builder"; mkdir -p "$WORK/builder"
cp -R "$BUILDER/hgss" "$BUILDER/plat" "$WORK/builder/"
rm -rf "$WORK/builder/hgss/__pycache__" "$WORK/builder/plat/__pycache__"
export PYTHONPATH="$WORK/builder/hgss:$WORK/builder/plat${PYTHONPATH:+:$PYTHONPATH}"
export PYTHONDONTWRITEBYTECODE=1

mkdir -p "$WORK/kit-work"
[ -f "$ENET_TGZ" ] && [ ! -d "$WORK/kit-work/enet-1.3.18" ] && cp "$ENET_TGZ" "$WORK/kit-work/enet.tar.gz"
set -- --ndk "$NDK" --sdl2-so "$SDL2_SO" --sdl2-inc "$SDL2_INC" --out "$WORK/kit" --work "$WORK/kit-work" --games heartgold
[ -d "$SUBPROJECTS/libntr" ] && set -- "$@" --reuse-subprojects "$SUBPROJECTS"
[ -f "$FIRMWARE" ] && set -- "$@" --firmware "$FIRMWARE"
echo "== kit: build_android_ntr_kit.py $*"
"$PY" "$HERE/build_android_ntr_kit.py" "$@"

set -- --hack --rom "$ROM" --work "$WORK/game" --kit "$WORK/kit" --ndk "$NDK" --clang "$TC/bin/clang" \
    --lld "$TC/bin/ld.lld" --jobs "$JOBS" --out "$WORK/out"
[ -f "$TGZ" ] && set -- "$@" --tgz "$TGZ"
echo "== game: hgss_build_android.py $*"
"$PY" "$HERE/hgss_build_android.py" "$@"
echo "== built $WORK/out/fulldex-native-heartgold"
