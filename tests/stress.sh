for i in 1 2 3; do key ctrl+alt+t; sleep .5; done
drag 640 400 760 460 3
xdotool keydown alt; drag 640 400 500 300; drag 700 450 900 600 3; xdotool keyup alt
shot 1-alt-drag
for i in 1 2 3 4; do key alt+F10; key alt+Tab; key ctrl+alt+Right; key ctrl+alt+Left; done
xdotool windowsize "$WINDOW" 900 600; sleep .4; shot 2-small-screen
key alt+F1; xdotool windowsize "$WINDOW" 1280 800; sleep .4
xdotool type --delay 5 "exit"; key Return; sleep .4
xdotool mousemove 400 300 mousedown 1; key alt+F4; xdotool mousemove 500 350 mouseup 1
for i in 1 2 3 4 5; do click 60 12; xdotool mousemove 30 40 sleep .05 mousemove 200 40 sleep .05 mousemove 130 12; key Escape; done
key alt+F4; key alt+F4; sleep .3; shot 3-end
alive stress
