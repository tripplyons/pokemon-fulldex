#!/bin/sh
# build_sacred_gold_desktop.sh -- FullDex's native Sacred Gold (a HeartGold hack) for this computer (macOS arm64 or
# x86_64; Linux is the same command, not yet tested), from the ROM, in one command: the fork's desktop libntr kit
# for HeartGold (build_desktop_ntr_kit.py --games heartgold: libsim from source with the Android kit's changes, and
# libfdview from tools/android/native/ntr_view.cpp, the view Android uses), then the game (hgss_build_desktop.py
# --hack), which takes the hack's Poke Mart lists from its ARM9 (tools/native/hacks/hgss).
#
#     tools/native/desktop/build_sacred_gold_desktop.sh [ROM] [WORK]
#
# ROM   default: /Users/tripp/Documents/roms/Pokemon SacredGold.nds (any HeartGold or SoulSilver hack of its kind)
# WORK  default: ./build-sacred-gold-desktop. The game's folder comes out as WORK/out/fulldex-native-heartgold
#       (the program fulldex-native-heartgold, firmware.bin, roms.txt). Put the ROM's path in roms.txt or start it
#       with FULLDEX_ROM=ROM; the save is game.sav beside the program.
#
# Inputs, by environment (defaults are this Mac's):
#   BUILDER      upstream's FullDex Native Builder 1.9 folder (hgss/ and plat/). It is copied, never changed in place.
#   SUBPROJECTS  checkouts of libntr, libntrsystem, libntrwifi, libntrdwc, libvct (else cloned from GitHub)
#   FIRMWARE     a firmware.bin for the kit (else the game's own dwc_nv.bin)
#   SDL2_TGZ     SDL2-2.32.10.tar.gz (else downloaded);  ENET_TGZ  enet 1.3.18's tarball (else downloaded)
#   TGZ          pokeheartgold-pc at the builder's pin (else downloaded)
#   JOBS         compile jobs
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
ROM=${1:-/Users/tripp/Documents/roms/Pokemon SacredGold.nds}
WORK=${2:-$PWD/build-sacred-gold-desktop}
NB=$HOME/.bb/thread-storage/thr_seg8cqit5x/native-builder
BUILDER=${BUILDER:-$NB/FullDex-Native-Builder-1.9}
SUBPROJECTS=${SUBPROJECTS:-$NB/upstream-subprojects}
FIRMWARE=${FIRMWARE:-$NB/android-ntr-kit/hgss-soulsilver/firmware.bin}
SDL2_TGZ=${SDL2_TGZ:-}
ENET_TGZ=${ENET_TGZ:-$NB/android-ntr-kit-work/enet.tar.gz}
TGZ=${TGZ:-$NB/ss-work/pokeheartgold-pc-3dcaea9.tar.gz}
JOBS=${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || nproc)}
PY=${PYTHON:-python3}

[ -f "$ROM" ] || { echo "error: no ROM at $ROM" >&2; exit 1; }
[ -f "$BUILDER/hgss/hgss_build.py" ] || { echo "error: no FullDex Native Builder at $BUILDER (set BUILDER)" >&2; exit 1; }
mkdir -p "$WORK"; WORK=$(cd "$WORK" && pwd)
export PYTHONDONTWRITEBYTECODE=1

set -- --out "$WORK/kit" --work "$WORK/kit-work" --games heartgold
[ -d "$SUBPROJECTS/libntr" ] && set -- "$@" --reuse-subprojects "$SUBPROJECTS"
[ -f "$FIRMWARE" ] && set -- "$@" --firmware "$FIRMWARE"
[ -n "$SDL2_TGZ" ] && [ -f "$SDL2_TGZ" ] && set -- "$@" --sdl2-tgz "$SDL2_TGZ"
[ -f "$ENET_TGZ" ] && set -- "$@" --enet-tgz "$ENET_TGZ"
echo "== kit: build_desktop_ntr_kit.py $*"
"$PY" "$HERE/build_desktop_ntr_kit.py" "$@"

set -- --hack --rom "$ROM" --work "$WORK/game" --kit "$WORK/kit" --builder "$BUILDER" --out "$WORK/out" --jobs "$JOBS"
[ -f "$TGZ" ] && set -- "$@" --tgz "$TGZ"
echo "== game: hgss_build_desktop.py $*"
"$PY" "$HERE/hgss_build_desktop.py" "$@"
echo "done $WORK/out/fulldex-native-heartgold"
