# PinxTerm's scroll bar, wheel and keys.
printf '#!/bin/sh\nseq 1 300\nsleep 60\n' >/tmp/many; chmod +x /tmp/many
"$B/pinxterm" /tmp/many & P=$!
sleep 1.2; eval "$(xdotool search --class pinxterm getwindowgeometry --shell | tail -5)"
R=$((X + WIDTH - 6)); D=$((Y + HEIGHT - 30)); shot 1-end
click $((X + 200)) $((Y + 200)) 4; click $((X + 200)) $((Y + 200)) 4; shot 2-wheel-6-up
key shift+Page_Up; shot 3-page-up; key shift+Up; key shift+Up; shot 4-two-lines
key shift+Page_Down shift+Page_Down shift+Page_Down; drag $R $D $R $((Y + 2)); xdotool mousemove $((X + 200)) $((Y + 200)); shot 5-dragged
click $R $D; shot 6-page-down-by-click; key shift+Page_Down
xdotool mousemove $((X + 300)) $((Y + 100)) mousedown 1 mousemove $((X + 500)) $((Y + 160)) mouseup 1; shot 7-marking-works
kill $P; sleep .3; alive scroll
