# Switching windows while the PC is busy, or while a window closes.
name() { xdotool getwindowname "$(xdotool getwindowfocus)" 2>/dev/null; }
typed() { : >/tmp/$1; xdotool type "echo ok >/tmp/$1"; key Return; sleep .4
	[ -s /tmp/$1 ] && echo "$1: ok" || echo "$1: STUCK, typing does not arrive"; }
key ctrl+alt+t; sleep .8; key ctrl+alt+t; sleep .8; key ctrl+alt+t; sleep .8
typed before
# pinx is too busy to notice Alt+Tab until the keys are already released
kill -STOP $PINX; xdotool keydown alt key Tab keyup alt; sleep .2; kill -CONT $PINX; sleep .3
typed after-busy-switch
key alt+Tab
# the chosen window goes away while Alt is still held
xdotool keydown alt key Tab; sleep .2
xdotool getactivewindow windowkill; sleep .4; xdotool keyup alt; sleep .2
typed after-closing-while-switching
# a busy moment while a click selects the other window
kill -STOP $PINX; xdotool mousemove 130 788 click 1; sleep .2; kill -CONT $PINX; sleep .3
click 300 300; typed after-busy-click
# output pouring out of one terminal, then switch to the other
xdotool type "timeout 3 yes | head -c 30000000"; key Return; key alt+Tab
typed while-installing; shot 1-end
alive busy
