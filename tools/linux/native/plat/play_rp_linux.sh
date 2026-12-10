#!/bin/sh
# play_rp_linux.sh -- drive the native Platinum by hand in a headless container, one step at a time, for the
# play-through checks: start the game in a long-lived container, press keys, touch the bottom screen, take
# screenshots, stop it. Docker is the one DOCKER_HOST names.
#
#   play_rp_linux.sh start [--game DIR] [--rom ROM] [--save DIR] [--scale N] [--amd64] [-e VAR=VALUE]... [-D ARG]...
#                                                  (-D passes ARG to docker run, for example -D --device=/dev/uinput)
#   play_rp_linux.sh key NAME [SECS] [REPEAT] [GAP]  the DS button NAME (A B X Y L R START SELECT UP DOWN LEFT RIGHT),
#                                                  or FF (fast forward, held) or FFTOGGLE, or an X keysym
#   play_rp_linux.sh touch X Y [SECONDS]           touch the bottom screen at DS pixel X,Y (0-255, 0-191)
#   play_rp_linux.sh shot NAME                     the window as EVIDENCE/NAME.png
#   play_rp_linux.sh wait SECONDS
#   play_rp_linux.sh stop                          stop the game (TERM, as closing its window) and the container
#   play_rp_linux.sh status                        the game's pid, its perf.log's last line
#
# Environment: FDX_NAME (container, default fdx-rpl-play), FDX_EVIDENCE (default ./evidence-rp-linux), FDX_SCREEN
# (the virtual screen, default 1280x1024: the game's 512x768 window at 100,100 must fit in it).
# Keys are libsim's defaults in sim_config.ini: A=z B=x X=c Y=v L=q R=e START=Return SELECT=Shift_R, the arrows,
# fast forward Space (held) and Tab (toggle). --scale N sets sim_config.ini's InternalResolutionScale (the game's
# default 10 costs most of the time in Mesa's software renderer; 1 is the DS's own resolution).
set -eu
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../../../.." && pwd)"
name="${FDX_NAME:-fdx-rpl-play}"
ev="${FDX_EVIDENCE:-$PWD/evidence-rp-linux}"
cmd="${1:-}"; [ $# -gt 0 ] && shift

x() { docker exec -e DISPLAY=:90 "$name" "$@"; }
win() { x xdotool search --name . 2>/dev/null | tail -1; }

case "$cmd" in
start)
    game="$PWD/out-linux-rp/fulldex-native-platinum"; rom="$HOME/Documents/roms/Pokemon Renegade Platinum (v1.3.0).nds"
    save="$PWD/save-linux-rp"; scale=""; image="fdx-rpl-box"; target="run-box64"; launch="/usr/bin/box64"; envs=""; dargs=""
    while [ $# -gt 0 ]; do
        case "$1" in
        --game) game="$2"; shift 2 ;;
        --rom) rom="$2"; shift 2 ;;
        --save) save="$2"; shift 2 ;;
        --scale) scale="$2"; shift 2 ;;
        --amd64) image="fdx-rpl-run"; target="run"; launch=""; shift ;;
        -e) envs="$envs -e $2"; shift 2 ;;
        -D) dargs="$dargs '$(printf %s "$2" | sed "s/'/'\\\\''/g")'"; shift 2 ;;
        *) echo "error: unknown option $1" >&2; exit 2 ;;
        esac
    done
    mkdir -p "$save" "$ev"
    game="$(cd "$game" && pwd)"; save="$(cd "$save" && pwd)"
    romdir="$(cd "$(dirname "$rom")" && pwd)"; romname="$(basename "$rom")"
    if [ -n "$scale" ]; then
        if [ -f "$game/sim_config.ini" ]; then
            sed -i.bak "s/^InternalResolutionScale=.*/InternalResolutionScale=$scale/" "$game/sim_config.ini"; rm -f "$game/sim_config.ini.bak"
        else
            printf '[General]\nInternalResolutionScale=%s\n' "$scale" >"$game/sim_config.ini"
        fi
    fi
    docker build -q --target "$target" -t "$image" -f "$repo/tools/linux/native/Dockerfile" "$repo/tools/linux/native" >/dev/null
    docker rm -f "$name" >/dev/null 2>&1 || true
    eval "set -- $dargs"   # the -D arguments, each kept whole
    # shellcheck disable=SC2086
    docker run -d --name "$name" "$@" -v "$game:/game" -v "$save:/save" -v "$romdir:/roms:ro" \
        -e "FULLDEX_ROM=/roms/$romname" -e FULLDEX_SAVE=/save/platinum.sav $envs \
        "$image" sleep infinity >/dev/null
    docker exec "$name" run_headless.sh -k -s "${FDX_SCREEN:-1280x1024}" -d /game -l /game/run.log -- $launch /game/fulldex-native-platinum
    i=0; while [ -z "$(win)" ]; do i=$((i + 1)); [ $i -lt 60 ] || { echo "error: no game window" >&2; exit 1; }; sleep 1; done
    echo "started: window $(win)" ;;
key)
    k="$1"; t="${2:-0.15}"; n="${3:-1}"
    case "$k" in
    A) k=z ;; B) k=x ;; X) k=c ;; Y) k=v ;; L) k=q ;; R) k=e ;; START) k=Return ;; SELECT) k=Shift_R ;;
    UP) k=Up ;; DOWN) k=Down ;; LEFT) k=Left ;; RIGHT) k=Right ;; FF) k=space ;; FFTOGGLE) k=Tab ;;
    esac
    # (all the presses in one exec: a docker exec each costs about 0.3 s)
    x sh -c 'w=$(xdotool search --name . | tail -1); xdotool windowfocus "$w" 2>/dev/null; i=0
             while [ $i -lt "$3" ]; do xdotool keydown "$1" sleep "$2" keyup "$1" sleep "$4"; i=$((i + 1)); done' \
        key "$k" "$t" "$n" "${4:-0.2}" ;;
touch)
    # the window shows the top screen over the bottom one (ScreenLayout=vertical), each 256x192 scaled to the window
    w="$(win)"; eval "$(x xdotool getwindowgeometry --shell "$w")"
    sx=$(( $1 * WIDTH / 256 )); sy=$(( HEIGHT / 2 + $2 * HEIGHT / 384 ))
    x xdotool mousemove --window "$w" "$sx" "$sy" mousedown 1 sleep "${3:-0.15}" mouseup 1 ;;
shot)
    mkdir -p "$ev"
    x sh -c "import -window \"\$(xdotool search --name . | tail -1)\" /tmp/shot.png" && docker cp "$name:/tmp/shot.png" "$ev/$1.png" >/dev/null
    echo "$ev/$1.png" ;;
wait) sleep "$1" ;;
status)
    x sh -c 'pgrep -f fulldex-native-platinum | head -3; tail -1 /game/perf.log | cut -c1-60' ;;
stop)
    x sh -c 'pkill -TERM -f "fulldex-native-platinum" || true; for i in 1 2 3 4 5 6 7 8 9 10; do pgrep -f fulldex-native-platinum >/dev/null || exit 0; sleep 1; done; pkill -KILL -f fulldex-native-platinum' || true
    docker rm -f "$name" >/dev/null 2>&1 || true
    echo stopped ;;
*) sed -n '2,20p' "$0"; exit 2 ;;
esac
