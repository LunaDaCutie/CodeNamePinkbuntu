# Random clicks, drags, keys and dying windows; the desktop must survive and
# still take typing afterwards. SEED= repeats a run, STEPS= sets its length.
RANDOM=${SEED:-1}
W=1280; H=800
[ "${BIN:-pinx}" = pinx ] || { W=1024; H=768; } # the nested window is smaller
# Random clicks must never reach real files: an empty home, no installed
# programs in the menus, and a terminal in place of the file manager.
kill $PINX; wait $PINX
mkdir -p /tmp/stub /tmp/home /tmp/data/applications
printf '#!/bin/sh\nexec pinxterm\n' >/tmp/stub/pinx-open
for p in thunar xdg-open nmcli nmtui sudo; do printf '#!/bin/sh\n' >/tmp/stub/$p; done
chmod +x /tmp/stub/*
printf '[Desktop Entry]\nType=Application\nName=Term\nExec=pinxterm\nCategories=System;\n' \
	>/tmp/data/applications/term.desktop
export HOME=/tmp/home XDG_DATA_DIRS=/tmp/data PATH="/tmp/stub:$PATH"
cd /tmp/home
outs=0
start() { "$B/${BIN:-pinx}" >>"$OUT/pinx.log" 2>&1 & PINX=$!; sleep .8; }
start
at() { echo $((RANDOM % W)) $((RANDOM % H)); }
edge() { # places where things happen: panels, title bars, corners
	case $((RANDOM % 5)) in
	0) echo $((RANDOM % 240)) 12 ;;
	1) echo $((W - 1 - RANDOM % 200)) 12 ;;
	2) echo $((RANDOM % W)) $((H - 12)) ;;
	3) echo $((100 + RANDOM % 900)) $((40 + RANDOM % 90)) ;;
	*) at ;;
	esac
}
key ctrl+alt+t; sleep .6; key ctrl+alt+t; sleep .6
i=0
while [ $i -lt ${STEPS:-160} ]; do
	if ! kill -0 $PINX 2>/dev/null; then
		wait $PINX || break # crashed
		outs=$((outs + 1)); start # picked Log Out
	fi
	i=$((i + 1))
	case $((RANDOM % 16)) in
	0 | 1 | 2) xdotool mousemove $(edge) click $((1 + 2 * (RANDOM % 2))) ;;
	3 | 4) xdotool mousemove $(edge) mousedown 1 mousemove $(at) mousemove $(at) mouseup 1 ;;
	5) xdotool mousemove $(at) keydown alt mousedown $((1 + 2 * (RANDOM % 2))) \
		mousemove $(at) mouseup 1 mouseup 3 keyup alt ;;
	6) xdotool mousemove $(edge) click --repeat 2 --delay 40 1 ;;
	7) key alt+Tab ;;
	8) xdotool keydown alt key Tab; xdotool getactivewindow windowkill; xdotool keyup alt ;;
	9) key alt+F1; key $(echo "Left Right Down Up Escape" | cut -d' ' -f$((1 + RANDOM % 5))) ;;
	10) key alt+F10 ;;
	11) key super+d ;;
	12) key ctrl+alt+$([ $((RANDOM % 2)) = 0 ] && echo Left || echo Right) ;;
	13) key ctrl+alt+shift+$([ $((RANDOM % 2)) = 0 ] && echo Left || echo Right) ;;
	14) key alt+F4 ;;
	15) [ "$(pgrep -c pinxterm)" -lt 25 ] && key ctrl+alt+t ;;
	esac
done
xdotool keyup alt mouseup 1 mouseup 3 mousemove 500 400; key Escape; key Escape; sleep .5
key ctrl+alt+t; sleep 1.2
: >/tmp/fuzz-$$; xdotool type "echo ok >/tmp/fuzz-$$"; key Return; sleep .6
[ -s /tmp/fuzz-$$ ] && echo "typing: ok" || echo "typing: STUCK"
shot 1-end; alive "fuzz seed ${SEED:-1}, $i steps, $outs log-outs"
HOME="${B%/.local/share/customubuntu/*}" # back for the screenshots
