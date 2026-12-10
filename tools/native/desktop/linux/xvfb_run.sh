#!/bin/sh
# fdx-xvfb -- run a command with a virtual X display (Xvfb, 24-bit, 1920x1080) and Mesa's llvmpipe, then stop the
# display. The command's exit status is returned.
#     fdx-xvfb COMMAND [ARGS...]
set -u
n=99
while [ -e /tmp/.X$n-lock ]; do n=$((n + 1)); done
Xvfb :$n -screen 0 1920x1080x24 -nolisten tcp >/tmp/xvfb-$n.log 2>&1 &
xp=$!
i=0
while [ ! -e /tmp/.X11-unix/X$n ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
DISPLAY=:$n "$@"
rc=$?
kill $xp 2>/dev/null; wait $xp 2>/dev/null
exit $rc
