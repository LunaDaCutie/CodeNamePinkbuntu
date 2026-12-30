key ctrl+alt+t; sleep .8
xdotool type --delay 6 "xcalc & xclock & xedit & sleep 1; clear; fastfetch"; key Return; sleep 3; shot 1-apps
key alt+Tab; shot 2-alttab; key alt+F10; shot 3-max; key alt+F10; key alt+F4; sleep .4; shot 4-closed
for i in 1 2 3 4; do key alt+F10; key alt+Tab; key ctrl+alt+Right; key ctrl+alt+Left; done
for i in 1 2 3 4 5; do click 60 12; xdotool mousemove 30 40 sleep .05 mousemove 200 40 sleep .05 mousemove 130 12; key Escape; done
xdotool mousemove 500 300 mousedown 1; key alt+F4; xdotool mousemove 520 350 mouseup 1
shot 5-after-stress; key alt+F4; sleep .3; key alt+F4; sleep .3; key alt+F4; sleep .4; shot 6-all-closed
alive apps
