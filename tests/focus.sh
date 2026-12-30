# Clicking a window must always switch to it, even when a slow program took
# the keyboard late or the window manager's idea of who has it is out of date.
typed() { : >/tmp/$1; xdotool type "echo ok >/tmp/$1"; key Return; sleep .4
	[ -s /tmp/$1 ] && echo "$1: ok" || echo "$1: STUCK, typing does not arrive"; }
key ctrl+alt+t; sleep .8; one=$(xdotool getwindowfocus)
key ctrl+alt+t; sleep .8; two=$(xdotool getwindowfocus)
[ "$one" != "$two" ] || echo "STUCK: the second terminal is not active"
drag 600 58 520 58; drag 1000 96 1200 250; sleep .3 # apart, both can be reached
into() { eval "$(xdotool getwindowgeometry --shell $1)"; click $((X+$2)) $((Y+$3)); }
on() { sleep .2; [ "$(xdotool getwindowfocus)" = "$1" ] && echo "$2: ok" || echo "$2: STUCK"; }
into $one 30 100; on $one click-first; into $two 800 400; on $two click-second
# another program takes the keyboard behind the window manager's back
xdotool windowfocus $one; sleep .2; into $two 800 400; on $two click-after-theft
typed after-theft
xdotool windowfocus $one; sleep .4; typed theft-undone
# a program that is slow to start answers long after another window was opened
if command -v netsurf-gtk3 >/dev/null; then
	netsurf-gtk3 about:blank >/dev/null 2>&1 & slow=$!
	for _ in $(seq 60); do w=$(xdotool search --onlyvisible --class netsurf | tail -1); [ -z "$w" ] || break; sleep .05; done
	kill -STOP $slow; sleep .3; key ctrl+alt+t; sleep 1; three=$(xdotool getwindowfocus)
	kill -CONT $slow; sleep 1.5; on $three slow-start; into $three 400 300; on $three click-after-slow-start
	typed after-slow-start; kill $slow
fi
# output pouring out of a terminal while others are clicked
into $two 800 400; xdotool type "timeout 3 yes"; key Return
into $one 30 100; on $one click-while-busy-1; into $two 800 400; on $two click-while-busy-2
into $one 30 100; typed while-busy; sleep 2.5
# the active terminal closes, then the other one is clicked
into $two 800 400; key ctrl+d; sleep .5; into $one 30 100; on $one click-after-exit; typed after-exit
shot 1-end; alive focus
