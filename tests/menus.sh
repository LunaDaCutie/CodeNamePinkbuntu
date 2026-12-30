click 60 12; shot 1-apps; xdotool mousemove 130 12; shot 2-places; xdotool mousemove 190 12; shot 3-system
key Escape; key alt+F1; key Up; key Return; sleep 1; shot 4-term-from-menu
key ctrl+alt+Right; key ctrl+alt+t; sleep .8; key ctrl+alt+t; sleep .8; shot 5-ws2-two
key alt+Tab; shot 6-alttab
xdotool type "echo typed after alttab"; key Return; shot 7-typed
key ctrl+alt+shift+Right; shot 8-ws3; key alt+F4; sleep .4; click 1186 788; shot 9-ws1
alive menus
click 190 12; click 190 36; sleep .5
kill -0 $PLUME 2>/dev/null && echo "LOG OUT FAILED" || echo "log out works"
