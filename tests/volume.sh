# The volume icon: its pictures, menu, wheel and keys. No sound here: a stand-in
# for pinx-volume records what it was asked.
mkdir -p /tmp/bin; printf '#!/bin/sh\necho "$1" >>/tmp/asked\n' >/tmp/bin/pinx-volume; printf '#!/bin/sh\necho "$1" >/tmp/gpu\n' >/tmp/bin/pinx-gpu; chmod +x /tmp/bin/*
kill $PINX; wait $PINX; PATH="/tmp/bin:$PATH" PINX_OLDGMA=1 "$B/${BIN:-pinx}" >>"$OUT/pinx.log" 2>&1 & PINX=$!; sleep 1
V=/tmp/run/pinx-volume; X=$(( ${SIZE%x*} - 0 )) 2>/dev/null; X=${VX:-1112}
shot 1-unknown .1; echo 100 >$V; shot 2-100; echo 45 >$V; shot 3-45; echo 10 >$V; shot 4-10; echo "45 mute" >$V; shot 5-mute
click $X 12; shot 6-menu; key Escape; echo none >$V; click $X 12; shot 7-none; key Escape; echo 60 >$V
xdotool mousemove $X 12; click $X 12 4; click $X 12 5; key XF86AudioRaiseVolume; key XF86AudioLowerVolume; key XF86AudioMute
click $X 12; key Down; key Down; key Down; key Return; sleep .4; echo "asked: $(tr '\n' ' ' </tmp/asked)"
key alt+F1; key Left; shot 8-left-of-apps; key Left; shot 9-net; key Escape; click 190 12; key Up; shot 91-gpu
alive volume; key Right; key Down; key Down; key Return; sleep .8
echo "3D driver asked: $(cat /tmp/gpu); $(kill -0 $PINX 2>/dev/null && echo 'no log out: BAD' || echo 'logged out: ok')"
