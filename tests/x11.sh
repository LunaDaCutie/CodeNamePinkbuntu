key ctrl+alt+t; sleep .7
pgrep Xwayland >/dev/null && echo "Xwayland running early (bad)" || echo "Xwayland not running before use (good)"
xdotool type --delay 6 "clear; xcalc & xclock & xman & sleep 1; echo DISPLAY=\$DISPLAY"; key Return; sleep 3
shot 1-apps
pgrep Xwayland >/dev/null && echo "Xwayland started on demand"
key alt+Tab; shot 2-alttab
key alt+F10; shot 3-max .6
key alt+F10; shot 4-restored .6
key alt+F4; sleep .5; shot 5-closed-one
key ctrl+alt+Right; key ctrl+alt+Left; shot 6-ws-back
alive x11
