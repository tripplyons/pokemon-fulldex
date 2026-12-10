#!/bin/sh
# play_linux.sh -- run a native Linux build produced by tools/native/build.py --target linux-docker
# headless inside Docker (Xvfb + Mesa llvmpipe), driven step by step via fd_drive.py.
#
#     play_linux.sh up                        start container with virtual display and build volume at /w
#     play_linux.sh start RUN [fd_drive opts] start the game in /w/runs/RUN
#     play_linux.sh do RUN "key A 6" ...      send FULLDEX_CTL commands via fd_drive.py
#     play_linux.sh stop RUN                  stop the game cleanly
#     play_linux.sh put HOSTFILE PATH         copy a file into the container
#     play_linux.sh get PATH HOSTDIR          copy a file or folder out of the container
#     play_linux.sh sh 'COMMAND'              run a command in the container
#     play_linux.sh down                      remove the container (volume stays)
#
# Environment: FDX_ARCH (arm64 or x86_64, default host arch), FDX_GAME (fulldex-native-heartgold,
# fulldex-native-soulsilver, or fulldex-native-platinum), FDX_VOLUME, FDX_IMAGE, FDX_NAME.
set -eu
HOST_ARCH=$(uname -m)
case "$HOST_ARCH" in arm64|aarch64) DEF_ARCH=arm64 ;; x86_64|amd64) DEF_ARCH=x86_64 ;; *) DEF_ARCH=$HOST_ARCH ;; esac
ARCH=${FDX_ARCH:-$DEF_ARCH}
case "$ARCH" in arm64) PLAT=linux/arm64 ;; x86_64) PLAT=linux/amd64 ;; *) echo "error: FDX_ARCH must be arm64 or x86_64" >&2; exit 2 ;; esac
GAME_NAME=${FDX_GAME:-fulldex-native-heartgold}
KIT_GAME=${GAME_NAME#fulldex-native-}
NAME=${FDX_NAME:-fulldex-native-play}
VOL=${FDX_VOLUME:-fulldex-native-linux-$KIT_GAME-$ARCH}
IMG=${FDX_IMAGE:-fulldex-native-linux-$ARCH}
DRIVE=/w/in/repo/tools/native/desktop/fd_drive.py
GAME=/w/build/out/$GAME_NAME
what=${1:-}; [ $# -gt 0 ] && shift
case "$what" in
up)
    docker rm -f "$NAME" >/dev/null 2>&1 || true
    docker run -d --init --name "$NAME" --platform "$PLAT" -v "$VOL:/w" -e DISPLAY=:99 "$IMG" \
        sh -c 'Xvfb :99 -screen 0 1920x1080x24 -nolisten tcp >/tmp/xvfb.log 2>&1 & exec sleep infinity' >/dev/null
    docker exec "$NAME" sh -c 'for i in $(seq 50); do [ -e /tmp/.X11-unix/X99 ] && exit 0; sleep 0.1; done; exit 1'
    echo "up $NAME" ;;
start)
    run=$1; shift
    docker exec "$NAME" sh -c 'mkdir -p /w/runs'
    docker exec -w /w/runs "$NAME" python3 "$DRIVE" start --game "$GAME" --rom /w/in/rom.nds --run "/w/runs/$run" "$@" ;;
do)
    run=$1; shift
    docker exec "$NAME" python3 "$DRIVE" do --run "/w/runs/$run" "$@" ;;
stop)
    docker exec "$NAME" python3 "$DRIVE" stop --run "/w/runs/$1" ;;
put)
    docker cp "$1" "$NAME:$2" >/dev/null ;;
get)
    mkdir -p "$2"; docker cp "$NAME:$1" "$2" >/dev/null ;;
sh)
    docker exec "$NAME" sh -c "$1" ;;
down)
    docker rm -f "$NAME" >/dev/null; echo "removed $NAME" ;;
*)
    sed -n '2,18p' "$0"; exit 2 ;;
esac
