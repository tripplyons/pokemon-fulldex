#!/bin/sh
# build_sacred_gold_linux.sh -- build the native Sacred Gold (a HeartGold hack) for Linux x86_64, inside Docker,
# from the hack's ROM and the upstream FullDex Native Builder 1.9 for Linux. One command on the host:
#
#   tools/linux/native/hgss/build_sacred_gold_linux.sh [--rom ROM] [--builder TARBALL_OR_DIR] [--work DIR] [--jobs N]
#                                                     [--docker-host URL]
#
#   --rom      the hack's ROM, mounted read-only (default: ~/Documents/roms/Pokemon SacredGold.nds)
#   --builder  FullDex-Native-Builder-1.9-linux.tar.xz or its extracted folder (default: $FDX_LINUX_BUILDER)
#   --work     the build folder: the extracted builder, the decomp, objects, logs and the program
#              (default: ~/.cache/fulldex/linux-native/sacredgold)
#   --jobs     parallel compiles (default: the container's CPUs)
#   --docker-host  the Docker socket (default: $DOCKER_HOST, else Colima's default profile when it exists)
#
# The program lands in WORK/out/fulldex-native-heartgold/ (fulldex-native-heartgold, firmware.bin, .roms.txt).
# The play-through checklist runs it headless in Docker (see sg_play.py's help):
#   tools/linux/native/hgss/sg_play.py --game WORK/out/fulldex-native-heartgold --save SAVE.sav --out EVIDENCE_DIR
#
# Images (tools/linux/native/Dockerfile):
#   fdx-sgl-build  target build, native: python3 and zig 0.17.1, which cross-compiles to the kit's
#                  x86_64-linux-gnu.2.31 target, so nothing runs under emulation while building.
#   fdx-sgl-box64  target run-box64, on an arm64 Docker host: the x86_64 program under box64 with Xvfb, Mesa, SDL2
#                  (about 60 game frames a second; the amd64 image under qemu manages 1 to 4).
#   fdx-sgl-run    target run, on an x86_64 Docker host: the same, natively.
# Exit status 0 when the program was built; the build's own "error: ..." line and 1 otherwise.
set -eu

HERE="$(cd "$(dirname "$0")" && pwd)"
TOOLS="$(cd "$HERE/../../.." && pwd)"          # the repo's tools/
rom="$HOME/Documents/roms/Pokemon SacredGold.nds"
builder="${FDX_LINUX_BUILDER:-}"
work="$HOME/.cache/fulldex/linux-native/sacredgold"
jobs=""
while [ $# -gt 0 ]; do
    case "$1" in
    --rom) rom="$2"; shift 2 ;;
    --builder) builder="$2"; shift 2 ;;
    --work) work="$2"; shift 2 ;;
    --jobs) jobs="--jobs $2"; shift 2 ;;
    --docker-host) export DOCKER_HOST="$2"; shift 2 ;;
    -h|--help) sed -n '2,25p' "$0"; exit 0 ;;
    *) echo "error: unknown option $1" >&2; exit 2 ;;
    esac
done
[ -f "$rom" ] || { echo "error: no ROM at $rom" >&2; exit 1; }
[ -n "$builder" ] && [ -e "$builder" ] || { echo "error: give --builder (FullDex-Native-Builder-1.9-linux.tar.xz or its folder)" >&2; exit 1; }
if [ -z "${DOCKER_HOST:-}" ] && [ -S "$HOME/.colima/default/docker.sock" ]; then
    export DOCKER_HOST="unix://$HOME/.colima/default/docker.sock"
fi
mkdir -p "$work"; work="$(cd "$work" && pwd)"
rom="$(cd "$(dirname "$rom")" && pwd)/$(basename "$rom")"
builder="$(cd "$(dirname "$builder")" && pwd)/$(basename "$builder")"

echo "step: images"
docker build -q --target build -t fdx-sgl-build -f "$TOOLS/linux/native/Dockerfile" "$TOOLS/linux/native" >/dev/null
case "$(docker info --format '{{.Architecture}}')" in
aarch64|arm64) docker build -q --target run-box64 -t fdx-sgl-box64 -f "$TOOLS/linux/native/Dockerfile" "$TOOLS/linux/native" >/dev/null ;;
*) docker build -q --target run -t fdx-sgl-run -f "$TOOLS/linux/native/Dockerfile" "$TOOLS/linux/native" >/dev/null ;;
esac

# the builder: a tarball is extracted once into WORK/builder; a folder is mounted as it is
if [ -d "$builder" ]; then
    bmount="$builder"
else
    bmount="$work/builder"
    if [ ! -f "$bmount/.extracted" ]; then
        # (only what the HeartGold build uses, hgss/ and linux-kit/hgss/ both match "*/hgss/*": the Black engine and cmake are left out; cmake's symlinks
        # cannot be made on a macOS host's bind mount)
        echo "step: builder (extracting $(basename "$builder"))"
        rm -rf "$bmount"; mkdir -p "$bmount"
        docker run --rm -v "$builder:/in/builder.tar.xz:ro" -v "$bmount:/out" fdx-sgl-build \
            sh -c 'tar xJf /in/builder.tar.xz -C /out --strip-components=1 --wildcards \
                     "*/hgss/*" "*/linux-kit/zig/*" "*/linux-kit/include/*" "*/linux-kit/lib/*" \
                     "*/linux-kit/licences/*" && touch /out/.extracted'
    fi
fi
[ -f "$bmount/hgss/hgss_build_linux.py" ] || { echo "error: $bmount has no hgss/hgss_build_linux.py" >&2; exit 1; }

# zig: the image's native one when the build image is not x86_64, else the kit's
zig=""
case "$(docker image inspect fdx-sgl-build --format '{{.Architecture}}')" in
amd64) ;;
*) zig="--zig /opt/zig/zig" ;;
esac

docker run --rm --name "fdx-sgl-build-$$" \
    -v "$rom:/in/rom.nds:ro" -v "$bmount:/builder:ro" -v "$TOOLS:/fulldex/tools:ro" -v "$work:/work" \
    fdx-sgl-build python3 /fulldex/tools/linux/native/hgss/hgss_build_linux_hack.py \
        --builder /builder --rom /in/rom.nds --work /work/build $zig $jobs --out /work/out
