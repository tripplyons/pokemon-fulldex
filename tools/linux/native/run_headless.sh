#!/bin/sh
# run_headless.sh -- run a FullDex native game inside the container with no real display, GPU or sound card.
#
#   run_headless.sh [-d DIR] [-l LOG] [-s WxH] [-t SECONDS] [-k] -- PROGRAM [ARGS...]
#
#   -d DIR      the working folder the program starts in (default: the program's own folder)
#   -l LOG      the program's stdout and stderr go to this file as well as to the terminal
#   -s WxH      the virtual screen's size (default 1280x800)
#   -t SECONDS  stop the program after this long (TERM, then KILL 5 s later); exit status 0 if it was still
#               running, since a game that runs until stopped did not crash
#   -k          keep the display up and the program running in the background, print "DISPLAY=:N PID=P", and
#               return; drive it with the helpers below and stop it with `kill P`
#
# Everything else comes from the environment and is passed through unchanged: FULLDEX_ROM, FULLDEX_SAVE and any
# test hook the program reads (libsim's FULLDEX_KEYS and FULLDEX_SHOT, for example).
#
# It sets, unless already set: SDL_VIDEODRIVER=x11, SDL_AUDIODRIVER=dummy (sound is mixed and discarded),
# LIBGL_ALWAYS_SOFTWARE=1 and GALLIUM_DRIVER=llvmpipe (Mesa's software OpenGL 4.5).
#
# Helpers for a program started with -k (DISPLAY must be set as printed):
#   run_headless.sh shot OUT.png            a screenshot of the whole virtual screen
#   run_headless.sh key KEYSYM [SECONDS]    hold an X key (xdotool's names: z, Return, Up...) for SECONDS (default 0.1)
#   run_headless.sh click X Y [SECONDS]     hold the left mouse button at X,Y of the virtual screen
set -eu

case "${1:-}" in
shot)
    exec import -window root "$2" ;;
key)
    xdotool keydown "$2"; sleep "${3:-0.1}"; exec xdotool keyup "$2" ;;
click)
    xdotool mousemove "$2" "$3" mousedown 1; sleep "${4:-0.1}"; exec xdotool mouseup 1 ;;
esac

dir=""; log=""; size="1280x800"; limit=""; keep=0
while [ $# -gt 0 ]; do
    case "$1" in
    -d) dir="$2"; shift 2 ;;
    -l) log="$2"; shift 2 ;;
    -s) size="$2"; shift 2 ;;
    -t) limit="$2"; shift 2 ;;
    -k) keep=1; shift ;;
    --) shift; break ;;
    *) echo "run_headless.sh: unknown option $1 (see the head of this file)" >&2; exit 2 ;;
    esac
done
[ $# -gt 0 ] || { echo "run_headless.sh: no program given" >&2; exit 2; }
prog="$1"; shift
[ -n "$dir" ] || dir="$(dirname "$prog")"

# a free display number, and Xvfb on it with GLX
n=90
while [ -e "/tmp/.X11-unix/X$n" ] || [ -e "/tmp/.X$n-lock" ]; do n=$((n + 1)); done
Xvfb ":$n" -screen 0 "${size}x24" +extension GLX -nolisten tcp >/tmp/xvfb-$n.log 2>&1 &
xvfb=$!
i=0
while [ ! -e "/tmp/.X11-unix/X$n" ]; do
    i=$((i + 1)); [ $i -lt 100 ] || { echo "run_headless.sh: Xvfb did not start" >&2; cat /tmp/xvfb-$n.log >&2; exit 1; }
    sleep 0.1
done
export DISPLAY=":$n"
export SDL_VIDEODRIVER="${SDL_VIDEODRIVER:-x11}"
export SDL_AUDIODRIVER="${SDL_AUDIODRIVER:-dummy}"
export LIBGL_ALWAYS_SOFTWARE="${LIBGL_ALWAYS_SOFTWARE:-1}"
export GALLIUM_DRIVER="${GALLIUM_DRIVER:-llvmpipe}"

cd "$dir"
if [ $keep = 1 ]; then
    if [ -n "$log" ]; then "$prog" "$@" >"$log" 2>&1 & else "$prog" "$@" & fi
    echo "DISPLAY=$DISPLAY PID=$!"
    exit 0
fi

if [ -n "$log" ]; then "$prog" "$@" >"$log" 2>&1 & else "$prog" "$@" & fi
pid=$!
timed=0
if [ -n "$limit" ]; then
    ( sleep "$limit"; kill -TERM $pid 2>/dev/null && { sleep 5; kill -KILL $pid 2>/dev/null; } ) &
    watch=$!
fi
rc=0; wait $pid || rc=$?
if [ -n "$limit" ]; then
    # 143 = stopped by our TERM, 137 = by our KILL: the program outlived the limit
    if [ $rc = 143 ] || [ $rc = 137 ]; then timed=1; fi
    kill $watch 2>/dev/null || true
fi
kill $xvfb 2>/dev/null || true
[ -n "$log" ] && tail -n 40 "$log" || true
if [ $timed = 1 ]; then echo "run_headless.sh: stopped after ${limit}s (status $rc), the program was still running"; exit 0; fi
echo "run_headless.sh: the program ended with status $rc"
exit $rc
