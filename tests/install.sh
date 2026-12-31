# The installer's window with made-up disks: nothing is written anywhere.
cat >/tmp/inst <<'X'
#!/bin/sh
if [ "$1" = list ]; then
	printf 'sda\t120\t120 GB SAMSUNG SSD 860 EVO, SSD, has Windows files\nsdc\t2\t2 GB Flash Disk, USB, too small\n'
	printf 'sdb\t250\t250 GB WDC WD2500BEVT-22ZCT0, hard disk, looks empty\n'
	exit
fi
read -r pass; echo "$pass|$*" >>/tmp/got; [ "$pass" = 'my pa$$' ] || exit 1
echo "P 0 Getting the disk ready"; sleep .3; echo "P 42 Copying the system"; sleep 1.2
[ "$1" = sda ] && { echo "E That disk is in use. Close what is open from it."; exit 1; }
echo "P 100 Done"; echo OK
X
chmod +x /tmp/inst; PINX_INSTALL=/tmp/inst "$B/pinx-install" & P=$!
sleep 1; shot 1-list; key Return; key Down; key Down; shot 2-second-fits; key Up; key Return; shot 3-confirm
xdotool type wrong; key Return; sleep .3; shot 4-wrong; xdotool type 'my pa$$'; shot 5-typed; key Return; shot 6-work .7
key alt+F4; kill -0 $P && echo "cannot be closed while it works: ok"; sleep 1; shot 7-failed; key Return
key Down; key Down; key Return; xdotool type 'my pa$$'; key Return; sleep 2; shot 8-done; key alt+F4; sleep .2
kill -0 $P 2>/dev/null && echo "still open: BAD" || echo "closed: ok"; cat /tmp/got
