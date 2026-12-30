# The first-start window: wrong answers are refused, right ones arrive whole.
kill $PINX; wait $PINX # it is alone on the screen
printf '#!/bin/sh\ncat >/tmp/got\n[ "$(head -1 /tmp/got)" != root ] || { echo "The system uses that name itself."; exit 1; }\n' >/tmp/newuser
chmod +x /tmp/newuser
PINX_NEWUSER=/tmp/newuser "$B/pinx-setup" & P=$!
sleep 1.2; shot 1-empty; put() { xdotool type --delay 5 "$1"; }
put 'Bad Name'; key Return; put 'abc'; key Return; put abc; key Return; put zzqq; key Return; shot 2-bad-name
for _ in 1 2 3 4 5 6 7 8; do xdotool key BackSpace; done
put root; key Return Return; key Return; put 'toron'; key Return; shot 3-short
put "it's 6:\$x"; key Return; put wrong; key Return Return; shot 4-differ
xdotool key BackSpace; put "abcit's 6:\$x"; key Return
key BackSpace BackSpace BackSpace BackSpace BackSpace BackSpace BackSpace BackSpace BackSpace; put toron; shot 5-city
key Return; shot 6-root; [ -e /tmp/got ] && echo "asked for root: refused"; rm -f /tmp/got
key BackSpace BackSpace BackSpace BackSpace; put luna; key Return Return Return Down Up Return; sleep .3
kill -0 $P 2>/dev/null && { echo "still open: BAD"; shot 7-stuck; } || echo "closed: ok"
printf "luna\nabcit's 6:\$x\nAmerica/Toronto\n" | cmp - /tmp/got && echo "answers: ok"
cut -f2 "$PINX_SHARE/cities.txt" | sort -u | while read -r z; do [ -f "/usr/share/zoneinfo/$z" ] || echo "no zone $z"; done
