click 60 12; shot 1-apps
xdotool mousemove 130 12; shot 2-hover-places
xdotool mousemove 190 12; shot 3-hover-system
key Escape; shot 4-closed
key alt+F1 ; key Up; key Return; sleep .7; shot 5-term-from-menu
key ctrl+alt+Right; shot 6-ws2-empty
key ctrl+alt+t; sleep .7; key ctrl+alt+t; sleep .7; shot 7-ws2-two
key alt+Tab; shot 8-alttab
key ctrl+alt+shift+Right; shot 9-moved-to-ws3
key alt+F4; sleep .3; shot 10-closed
click 1186 788; shot 11-ws1
alive menus
click 190 12; click 190 36; sleep .5
alive "after Log Out (should have exited)"
