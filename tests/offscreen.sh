#!/bin/bash
# Runs a scenario against plume on an invisible X display, with real input.
#   tests/offscreen.sh scenario.sh outdir
# Everything happens in a private namespace: nothing on the system changes.
cd "$(dirname "$0")/.."
if [ -z "$PLUME_NS" ]; then
	export PLUME_NS=1 OUT="$(realpath -m "$2")" SCN="$(realpath "$1")"
	mkdir -p "$OUT"
	exec bash ./dev.sh unshare -rmn --pid --fork --mount-proc bash tests/offscreen.sh
fi
R="$HOME/.local/share/customubuntu/sysroot"
if [ "$PLUME_NS" = 1 ]; then
	mount -t overlay overlay -o "lowerdir=$R/usr/bin:/usr/bin" /usr/bin
	mount -t tmpfs tmpfs /tmp && mkdir -m 1777 /tmp/.X11-unix
	Xvfb :77 -screen 0 1280x800x24 >/tmp/xvfb.log 2>&1 &
	PLUME_NS=2 exec unshare -U --map-user=1000 --map-group=1000 \
		bash tests/offscreen.sh
fi
export DISPLAY=:77 XDG_RUNTIME_DIR=/tmp/run WLR_BACKENDS=x11 \
	WLR_RENDERER=pixman LIBGL_ALWAYS_SOFTWARE=1
unset WAYLAND_DISPLAY
mkdir -m 700 /tmp/run
until_ok() { for _ in $(seq 30); do "$@" >/dev/null 2>&1 && return; sleep .1; done
	echo "TIMEOUT: $*"; return 1; }
until_ok xdotool getdisplaygeometry || { cat /tmp/xvfb.log; exit 1; }
"$B/plume" >"$OUT/plume.log" 2>&1 &
PLUME=$!
until_ok test -S /tmp/run/wayland-0
# The X11 window has no name under Xvfb, so ask what is under the pointer.
win() { eval "$(xdotool mousemove 500 400 getmouselocation --shell)"
	[ "$WINDOW" != "$ROOT" ] && [ "${WINDOW:-0}" != 0 ]; }
eval "$(xdotool mousemove 1279 799 getmouselocation --shell)"; ROOT=$WINDOW
until_ok win || exit 1
xdotool windowmove "$WINDOW" 0 0 windowsize "$WINDOW" 1280 800
xdotool windowfocus "$WINDOW"
sleep .4
shot() { sleep "${2:-.35}"; WAYLAND_DISPLAY=wayland-0 grim "$OUT/$1.png"; }
click() { xdotool mousemove "$1" "$2" sleep .06 click "${3:-1}"; sleep .12; }
drag() { xdotool mousemove "$1" "$2" sleep .06 mousedown "${5:-1}" sleep .06 \
	mousemove $((($1+$3)/2)) $((($2+$4)/2)) sleep .06 mousemove "$3" "$4" \
	sleep .06 mouseup "${5:-1}"; sleep .2; }
key() { xdotool key "$@"; sleep .15; }
alive() { kill -0 $PLUME 2>/dev/null && echo "alive: $1" || echo "CRASHED: $1"; }
. "$SCN"
if kill -0 $PLUME 2>/dev/null; then
	kill -TERM $PLUME
	wait $PLUME
	echo "exit code after SIGTERM: $?"
else
	wait $PLUME
	echo "plume had already exited: $?"
fi
grep -iE 'error|assert|Sanitizer' "$OUT/plume.log" | head -20
