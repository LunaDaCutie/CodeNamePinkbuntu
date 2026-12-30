key ctrl+alt+t; sleep 1; shot 1-open
# xdotool counts the frame offset twice for framed windows; where() undoes that.
where() { eval "$(xdotool getactivewindow getwindowgeometry --shell)"; Y=$((Y-25)); }
geo() { where; echo "$1: $X,$Y ${WIDTH}x$HEIGHT"; }
dbl() { xdotool mousemove $1 $2 sleep .06 click 1 sleep .08 click 1; sleep .4; }
geo start; T=$((Y-12)); drag $((X+300)) $T $((X+360)) $((T+60)); geo moved
drag $((X+WIDTH+3)) $((Y+200)) $((X+WIDTH+103)) $((Y+200)); geo wider-right
drag $((X-4)) $((Y+200)) $((X-64)) $((Y+200)); geo wider-left
drag $((X+WIDTH+3)) $((Y+HEIGHT+3)) $((X+WIDTH-150)) $((Y+HEIGHT-100)); geo corner-smaller; shot 2-resized
dbl $((X+300)) $((Y-12)); geo dblclick-max; shot 3-max
dbl 500 38; geo dblclick-restored
key alt+F10; drag 500 38 600 300; geo pulled-loose; shot 4-loose
key super+d; shot 5-desktop; click 90 788; geo restored-by-list
click 90 788; shot 6-minimized; click 90 788
xdotool keydown alt; drag 600 450 500 400; drag 700 500 760 560 3; xdotool keyup alt; geo alt-drags; shot 7-alt
where; click $((X+13)) $((Y-12)); sleep .4; shot 8-closed
alive windows
