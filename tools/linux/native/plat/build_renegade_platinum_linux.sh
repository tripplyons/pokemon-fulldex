#!/bin/sh
# build_renegade_platinum_linux.sh -- build native Renegade Platinum (or clean Platinum) for Linux x86_64 in Docker.
#
#   tools/linux/native/plat/build_renegade_platinum_linux.sh [--rom ROM] [--builder DIR|TARBALL] [--out DIR]
#                                                            [--volume NAME] [--clean] [--no-hack]
#
#   --rom      the ROM (default: ~/Documents/roms/Pokemon Renegade Platinum (v1.3.0).nds); mounted read-only
#   --builder  the upstream FullDex Native Builder 1.9 for Linux: the unpacked folder, or the .tar.xz (then it
#              is unpacked once beside the output folder). Default: $FULLDEX_LINUX_BUILDER.
#   --out      where the program's folder fulldex-native-platinum/ goes (default: ./out-linux-rp)
#   --volume   the Docker volume that keeps the work folder (decomp tree, objects) between builds
#              (default: fdx-rpl-work)
#   --clean    empty that volume first
#   --no-hack  the ROM is clean Platinum: upstream's clean-ROM check applies
#
# What it does: builds the image's "build" stage (tools/linux/native/Dockerfile; arm64 with python3 and zig 0.17.1,
# which cross-compiles to the kit's x86_64-linux-gnu.2.31 target), then runs plat_build_linux_hack.py in it with
# the ROM, the builder and this repository's tools/ mounted read-only. With the hack (the default) the clean-ROM
# check is replaced by a check of the header's game code (CPU*), and tools/native/hacks/plat is applied to the
# decomp tree when that module exists. The game itself downloads pokeplatinum and metang from GitHub at the
# builder's pins on the first build.
#
# Run the result with tools/linux/native/plat/run_renegade_platinum_linux.sh. Exit status 0 when the program was
# made; the last line is then "done /out/fulldex-native-platinum".
set -eu

here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../../../.." && pwd)"
rom="$HOME/Documents/roms/Pokemon Renegade Platinum (v1.3.0).nds"
builder="${FULLDEX_LINUX_BUILDER:-}"
out="$PWD/out-linux-rp"
volume="fdx-rpl-work"
image="fdx-rpl-build"
clean=0; hack="--hack"
while [ $# -gt 0 ]; do
    case "$1" in
    --rom) rom="$2"; shift 2 ;;
    --builder) builder="$2"; shift 2 ;;
    --out) out="$2"; shift 2 ;;
    --volume) volume="$2"; shift 2 ;;
    --image) image="$2"; shift 2 ;;
    --clean) clean=1; shift ;;
    --no-hack) hack=""; shift ;;
    -h|--help) sed -n '2,25p' "$0"; exit 0 ;;
    *) echo "error: unknown option $1 (see --help)" >&2; exit 2 ;;
    esac
done
[ -f "$rom" ] || { echo "error: no ROM at $rom" >&2; exit 1; }
[ -n "$builder" ] || { echo "error: give --builder (FullDex-Native-Builder-1.9-linux folder or .tar.xz)" >&2; exit 1; }
mkdir -p "$out"; out="$(cd "$out" && pwd)"
case "$builder" in
*.tar.xz)
    unpacked="$out/.builder"
    if [ ! -d "$unpacked/FullDex-Native-Builder-1.9-linux/plat" ]; then
        echo "unpacking $builder"; mkdir -p "$unpacked"; tar xJf "$builder" -C "$unpacked"
    fi
    builder="$unpacked/FullDex-Native-Builder-1.9-linux" ;;
esac
builder="$(cd "$builder" && pwd)"
[ -d "$builder/plat" ] && [ -d "$builder/linux-kit/plat" ] || { echo "error: $builder is not the Linux builder" >&2; exit 1; }

docker build -q --target build -t "$image" -f "$repo/tools/linux/native/Dockerfile" "$repo/tools/linux/native" >/dev/null
[ $clean = 1 ] && docker volume rm -f "$volume" >/dev/null
docker volume create "$volume" >/dev/null

romdir="$(cd "$(dirname "$rom")" && pwd)"; romname="$(basename "$rom")"
start=$(date +%s)
docker run --rm --platform linux/arm64 \
    -v "$romdir:/roms:ro" -v "$builder:/builder:ro" -v "$repo/tools:/repo/tools:ro" \
    -v "$volume:/work" -v "$out:/out" \
    "$image" python3 -B /repo/tools/linux/native/plat/plat_build_linux_hack.py \
        --builder /builder --rom "/roms/$romname" --work /work --zig /opt/zig/zig --out /out $hack
echo "built in $(( $(date +%s) - start )) s: $out/fulldex-native-platinum"
