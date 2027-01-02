#!/bin/bash
# Builds TuxKart 0.4.0 (2004), Steve Baker's original: it only needs OpenGL 1.
# Ubuntu dropped it in 2008. Needs no root; the result goes to
# ~/.local/share/customubuntu/tuxkart, where image/theme.sh picks it up.
set -eo pipefail
here="$(cd "$(dirname "$0")" && pwd)/tuxkart"
D="$HOME/.local/share/customubuntu"; W="$D/tuxkart-build"; export S="$W/sys"; L=usr/lib/x86_64-linux-gnu
SHA=2d9048435ac558debf92d430efa55ccf15c68e1253c97648babe67437ff82c12
export APT_CONFIG="${APT_CONFIG:-${VMDIR:-$D/vm}/apt.conf}" # build.sh made it
mkdir -p "$W/debs" "$S"; cd "$W"
src=tuxkart-0.4.0.tar.gz
[ -e "$src" ] || curl -sfLo "$src" "https://tuxkart.sourceforge.net/dist/$src"
echo "$SHA  $src" | sha256sum -c --quiet
(cd debs
for p in libplib-dev libgl-dev libglx-dev libgl1 libglx0 libglvnd0 libx11-dev \
	libx11-6 libxcb1 libxau6 libxdmcp6 x11proto-dev libasound2-dev libasound2t64; do
	ls "${p}"_* >/dev/null 2>&1 || echo $p
done | xargs -r apt-get download -qq)
for d in debs/*.deb; do dpkg-deb -x "$d" "$S"; done
rm -rf tuxkart-0.4.0 out; tar xf "$src"
patch -s -d tuxkart-0.4.0 -p1 <"$here/tuxkart.patch"
mkdir -p out/bin out/data
# PLIB goes into the program itself, so the system needs no extra package.
printf '%s\0' tuxkart-0.4.0/src/*.cxx "$here/alsa.cxx" | xargs -0 -P 6 -n 4 \
	sh -c 'for f; do g++ -c -O2 -mtune=bonnell -std=gnu++98 -fpermissive -w \
		"-DTUXKART_DATADIR=\"/usr/local/share/games/tuxkart\"" \
		-I"$S/usr/include" "-ffile-prefix-map=$S=" -o "out/$(basename "$f" .cxx).o" "$f" || exit 255; done' sh
g++ -s -o out/bin/tuxkart out/*.o -L"$S/$L" -Wl,-rpath-link,"$S/$L" \
	-Wl,--as-needed -Wl,-Bstatic -lplibpu -lplibfnt -lplibssg -lplibsg -lplibpw \
	-lplibjs -lplibsl -lplibul -Wl,-Bdynamic -lGL -lX11 -lasound
for d in data fonts images models mods wavs; do
	cp -r "tuxkart-0.4.0/$d" out/data/
	rm -f "out/data/$d"/Makefile*
done
cp tuxkart-0.4.0/{AUTHORS,COPYING} out/data/
if grep -q "$HOME" out/bin/tuxkart; then echo "the build folder is still in there"; exit 1; fi
rm -rf "$D/tuxkart"; mkdir "$D/tuxkart"; mv out/bin/tuxkart out/data "$D/tuxkart/"
ls -l "$D/tuxkart/tuxkart"; du -sh "$D/tuxkart"
