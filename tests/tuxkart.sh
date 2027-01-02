# The title, the start of a race, driving, and a wide window. GL=1.4COMPAT limits
# it to OpenGL 1.4, the most a GMA 3150 has.
# The test PC has no sound card, so this also covers playing without one.
T="${TUXKART:-$HOME/.local/share/customubuntu/tuxkart}"
export TUXKART_DATADIR="$T/data" LIBGL_ALWAYS_SOFTWARE=1
[ -z "$GL" ] || export MESA_GL_VERSION_OVERRIDE="$GL"
cd "$T" && ./tuxkart >"$OUT/game.log" 2>&1 &
GAME=$!
shot title 4
playing() { kill -0 $GAME 2>/dev/null && echo "playing: $1" || echo "GAME GONE: $1"; }
playing title
xdotool key Return
shot start 9
playing start
xdotool keydown Up; sleep 4
shot drive 0
xdotool keyup Up
playing drive
win="$(xdotool search --name 'Tux Kart' | tail -1)"
xdotool windowsize "$win" 1000 500
shot wide 1
xdotool key p; sleep .3; xdotool key p
playing wide
ps -o rss=,pcpu=,comm= -p "$(pgrep -x tuxkart)"
xdotool key Escape; sleep 1
pgrep -x tuxkart >/dev/null && echo "STILL THERE after Escape" || echo "closes with Escape"
