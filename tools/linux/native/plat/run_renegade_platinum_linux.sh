#!/bin/sh
# run_renegade_platinum_linux.sh -- run the native Platinum that build_renegade_platinum_linux.sh made, in Docker,
# headless: Xvfb and Mesa's llvmpipe. By default in the image's "run-box64" stage (linux/arm64): box64 runs the
# x86_64 program with the native SDL2 and Mesa (about 30 frames a second on an Apple silicon Mac's Colima). With
# --amd64 in the "run" stage (linux/amd64: native on x86_64; on arm64 about 25 frames a second with Colima's Rosetta,
# below 1 under qemu). Docker is the one DOCKER_HOST names.
#
#   tools/linux/native/plat/run_renegade_platinum_linux.sh [--game DIR] [--rom ROM] [--save DIR] [--name NAME]
#                                                          [--image NAME] [-t SECONDS] [-e VAR=VALUE]...
#                                                          [-- run_headless.sh options]
#
#   --game   the program's folder (default: ./out-linux-rp/fulldex-native-platinum); mounted read-write at /game,
#            since the game writes fulldex-native.ini, fdboot.txt, perf.log and its shot-NNNNN.ppm there
#   --rom    the ROM (default: ~/Documents/roms/Pokemon Renegade Platinum (v1.3.0).nds); read-only, FULLDEX_ROM
#   --save   a host folder for the save (default: ./save-linux-rp); FULLDEX_SAVE=/save/platinum.sav, so the save
#            outlives the container
#   --name   the container's name (default fdx-rpl-run-<pid>); the container is removed when it ends
#   -t       stop the game after this many seconds (default 120); exit 0 when it was still running then
#   --amd64  the "run" stage (linux/amd64) instead of box64: for an x86_64 host, or an arm64 one with Rosetta
#   --image  run this image, which must already exist, instead of building fdx-rpl-box (or fdx-rpl-run) from the
#            Dockerfile
#   -e       passed to the game, e.g. -e FULLDEX_KEYS=600-610:A,900-905:START -e FULLDEX_SHOT=600,900
#
# libsim's test hooks (upstream's Linux libsim): FULLDEX_KEYS is a comma list of FROM-TO:BUTTON (A B X Y L R START
# SELECT UP DOWN LEFT RIGHT) or FROM-TO:TX.Y (touch at X,Y of the bottom screen) by frame number; FULLDEX_SHOT is
# a comma list of frames, each written as shot-NNNNN.ppm in the game's folder. Its stdout is in run.log there.
set -eu
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../../../.." && pwd)"
game="$PWD/out-linux-rp/fulldex-native-platinum"
rom="$HOME/Documents/roms/Pokemon Renegade Platinum (v1.3.0).nds"
save="$PWD/save-linux-rp"
name="fdx-rpl-run-$$"; limit=120; image="fdx-rpl-box"; target="run-box64"; launch="/usr/bin/box64"
envs=""; given_image=""
while [ $# -gt 0 ]; do
    case "$1" in
    --game) game="$2"; shift 2 ;;
    --rom) rom="$2"; shift 2 ;;
    --save) save="$2"; shift 2 ;;
    --name) name="$2"; shift 2 ;;
    --image) given_image="$2"; shift 2 ;;
    -t) limit="$2"; shift 2 ;;
    --amd64) image="fdx-rpl-run"; target="run"; launch=""; shift ;;
    -e) envs="$envs
$2"; shift 2 ;;
    --) shift; break ;;
    -h|--help) sed -n '2,27p' "$0"; exit 0 ;;
    *) echo "error: unknown option $1 (see --help)" >&2; exit 2 ;;
    esac
done
[ -x "$game/fulldex-native-platinum" ] || { echo "error: no program in $game" >&2; exit 1; }
[ -f "$rom" ] || { echo "error: no ROM at $rom" >&2; exit 1; }
mkdir -p "$save"
game="$(cd "$game" && pwd)"; save="$(cd "$save" && pwd)"
romdir="$(cd "$(dirname "$rom")" && pwd)"; romname="$(basename "$rom")"
if [ -n "$given_image" ]; then
    image="$given_image"
    docker image inspect "$image" >/dev/null 2>&1 || { echo "error: no image $image" >&2; exit 1; }
else
    docker build -q --target "$target" -t "$image" -f "$repo/tools/linux/native/Dockerfile" "$repo/tools/linux/native" >/dev/null
fi

envfile="$(mktemp "${TMPDIR:-/tmp}/fdx-rpl-env.XXXXXX")"
trap 'rm -f "$envfile"' EXIT
printf '%s\n' "$envs" | sed '/^$/d' >"$envfile"
# (no --platform: with the image store of this Docker, an explicit platform makes run look for a registry image)
docker run --rm --name "$name" \
    -v "$game:/game" -v "$save:/save" -v "$romdir:/roms:ro" \
    -e "FULLDEX_ROM=/roms/$romname" -e FULLDEX_SAVE=/save/platinum.sav --env-file "$envfile" \
    "$image" run_headless.sh -d /game -l /game/run.log -t "$limit" "$@" -- $launch /game/fulldex-native-platinum
