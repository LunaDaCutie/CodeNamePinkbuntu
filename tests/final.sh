key ctrl+alt+t; sleep .7
drag 500 70 610 130
xdotool type --delay 8 "clear; fastfetch; ls"; key Return; sleep 1.2
xdotool mousemove 1200 700; shot desktop
grep -E 'VmRSS|RssAnon' /proc/$PLUME/status
