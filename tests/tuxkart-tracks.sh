# Starts a race on each of the six tracks.
# Run with SIZE=1024x600.
T="${TUXKART:-$HOME/.local/share/customubuntu/tuxkart}"
export TUXKART_DATADIR="$T/data" LIBGL_ALWAYS_SOFTWARE=1
n=0
for name in $(awk '/^[a-z]/ { print $1 }' "$T/data/data/levels.dat"); do
	(cd "$T" && exec ./tuxkart) >"$OUT/$name.log" 2>&1 &
	game=$!
	sleep 1.5
	eval "$(xdotool search --name 'Tux Kart' getwindowgeometry --shell)"
	xdotool mousemove $((X + 411)) $((Y + 346 + n * 21)); sleep .2
	xdotool mousedown 1; sleep .2; xdotool mouseup 1; sleep .3
	shot "$n-title" 0
	key Return; sleep 5
	shot "$n-$name" 0
	grep -q 'READY TO RACE' "$OUT/$name.log" && kill -0 $game 2>/dev/null &&
		echo "ok: $name" || echo "FAILED: $name"
	key Escape; wait $game
	n=$((n + 1))
done
