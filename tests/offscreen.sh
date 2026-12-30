#!/bin/bash
# Runs a scenario against pinx on an invisible X display, with real input.
#   tests/offscreen.sh scenario.sh outdir   (BIN=pinx-wayland for that mode)
# Everything happens in a private namespace: nothing on the system changes.
cd "$(dirname "$0")/.."
if [ -z "$PINX_NS" ]; then
	export PINX_NS=1 OUT="$(realpath -m "$2")" SCN="$(realpath "$1")"
	mkdir -p "$OUT"
	exec bash ./dev.sh unshare -rmn --pid --fork --mount-proc bash tests/offscreen.sh
fi
R="$HOME/.local/share/customubuntu/sysroot"
if [ "$PINX_NS" = 1 ]; then
	mount -t overlay overlay -o "lowerdir=$R/usr/bin:/usr/bin" /usr/bin
	mount -t tmpfs tmpfs /tmp && mkdir -m 1777 /tmp/.X11-unix
	Xvfb :77 -screen 0 "${SIZE:-1280x800}x24" >/tmp/xvfb.log 2>&1 &
	PINX_NS=2 exec unshare -U --map-user=1000 --map-group=1000 \
		bash tests/offscreen.sh
fi
export DISPLAY=:77 XDG_RUNTIME_DIR=/tmp/run
unset WAYLAND_DISPLAY
mkdir -m 700 /tmp/run
until_ok() { for _ in $(seq 40); do "$@" >/dev/null 2>&1 && return; sleep .1; done
	echo "TIMEOUT: $*"; return 1; }
until_ok xdotool getdisplaygeometry || { cat /tmp/xvfb.log; exit 1; }
"$B/${BIN:-pinx}" >"$OUT/pinx.log" 2>&1 &
PINX=$!
sleep .8
shot() { sleep "${2:-.3}"; xwd -root -silent -out "$OUT/$1.xwd"; }
click() { xdotool mousemove "$1" "$2" sleep .06 click "${3:-1}"; sleep .12; }
drag() { xdotool mousemove "$1" "$2" sleep .06 mousedown "${5:-1}" sleep .06 \
	mousemove $((($1+$3)/2)) $((($2+$4)/2)) sleep .06 mousemove "$3" "$4" \
	sleep .06 mouseup "${5:-1}"; sleep .2; }
key() { xdotool key "$@"; sleep .15; }
alive() { kill -0 $PINX 2>/dev/null && echo "alive: $1" || echo "CRASHED: $1"; }
. "$SCN"
if kill -0 $PINX 2>/dev/null; then
	kill -TERM $PINX
	wait $PINX
	echo "exit code after SIGTERM: $?"
else
	wait $PINX
	echo "pinx had already exited: $?"
fi
grep -vE '^ +#|^$' "$OUT/pinx.log" | head -20
magick() { R="$HOME/.local/share/customubuntu/sysroot"
	MAGICK_CONFIGURE_PATH="$R/etc/ImageMagick-7:$R/usr/share/ImageMagick-7" \
	MAGICK_CODER_MODULE_PATH="$(find "$R" -type d -path '*coders' | head -1)" \
	magick-im7.q16 "$@"; }
magick montage $(ls -v "$OUT"/*.xwd) -tile 3x -resize "${THUMB:-640x}" -geometry +4+4 "$OUT/sheet.png"
last="$(ls -v "$OUT"/*.xwd | head -1)"; magick "xwd:$last" "$OUT/first.png"
rm -f "$OUT"/*.xwd
