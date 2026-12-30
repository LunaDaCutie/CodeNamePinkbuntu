# PinxTerm against tmux, which knows the same codes: the screens must match.
export LANG=C.UTF-8 LC_ALL=C.UTF-8
cc -g -O1 -fsanitize=address,undefined -std=c11 -Wall -Wextra \
	$("$PKG_CONFIG" --cflags x11 xft) $LDFLAGS -o /tmp/dump tests/term-dump.c \
	src/fonts.c -Isrc \
	$("$PKG_CONFIG" --libs x11 xft fontconfig) -lutil || echo "no build"
export ASAN_OPTIONS=detect_leaks=0
python3 tests/term-record.py /tmp/rec
good=0; bad=
for r in /tmp/rec/*.rec; do
	n=$(basename "$r" .rec); [ $n = junk ] && continue
	/tmp/dump 100x28 <"$r" >/tmp/rec/$n.ours 2>/tmp/rec/$n.err || cat /tmp/rec/$n.err
	tmux -L t -f /dev/null new-session -d -x 100 -y 28 \
		"tmux -L t set -g status off; stty raw -echo; cat $r; sleep 9" \; set -g status off
	for _ in 1 2 3 4 5 6 7 8; do sleep .1; tmux -L t capture-pane -p | expand | sed "s/ *$//" >/tmp/rec/$n.a
		cmp -s /tmp/rec/$n.a /tmp/rec/$n.ours && break; done
	tmux -L t kill-server; sleep .02
	if cmp -s /tmp/rec/$n.a /tmp/rec/$n.ours; then good=$((good+1)); else bad="$bad $n"; fi
done
echo "same as tmux: $good, different:${bad:- none}"
for n in $bad; do cp /tmp/rec/$n.rec "$OUT/"; done
sleep .5
for s in 100x28 1x1 2x3 300x90; do sleep .3 # pinx must forget the last window
	/tmp/dump $s </tmp/rec/junk.rec >/dev/null 2>/tmp/err && echo "junk $s: ok" || { echo "junk $s: BAD"; head -20 /tmp/err; }
done
NARROW=1 /tmp/dump </tmp/rec/junk.rec >/dev/null 2>/tmp/err && echo "resizing: ok" || { echo "resizing: BAD"; head -30 /tmp/err; }
NARROW=1 /tmp/dump </tmp/rec/random3.rec >/dev/null 2>/tmp/err || head -30 /tmp/err
shot 1-end; alive term
