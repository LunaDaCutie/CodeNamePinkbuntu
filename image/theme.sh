#!/bin/sh
# Installs pinx and its theme files into the folder $1 (a system root).
# $2 is an icons folder that holds Humanity. Run from the project folder.
set -e
R="$1"; S="$R/usr/share"
mkdir -p "$S/pinx" "$S/xsessions" "$S/icons/Pinx" "$S/themes/Pinx/gtk-3.0" \
	"$S/glib-2.0/schemas" "$R/usr/local/bin" "$R/etc/xdg" "$R/etc/gtk-3.0" "$R/etc/X11"
cp -r --no-preserve=mode config/etc/. "$R/etc/"
mkdir -p "$R/etc/keyd"
ln -sf /run/pinx-chromebook.conf "$R/etc/keyd/chromebook.conf"
chmod 755 "$R/etc/initramfs-tools/hooks/pinkbuntu"
install -m755 "$HOME/.local/share/customubuntu/build/pinx" \
	"$HOME/.local/share/customubuntu/build/pinx-wayland" \
	"$HOME/.local/share/customubuntu/build/pinxterm" \
	"$HOME/.local/share/customubuntu/build/pinx-wallpaper" \
	"$HOME/.local/share/customubuntu/build/pinx-setup" \
	"$HOME/.local/share/customubuntu/build/pinx-install" config/bin/* "$R/usr/local/bin/"
# What other programs look for when they want a terminal.
for l in x-terminal-emulator xdg-terminal-exec; do
	ln -sf pinxterm "$R/usr/local/bin/$l"
done
# Spare copies for the Wayland mode, used once an upgrade drops Ubuntu's own.
mkdir -p "$R/usr/local/lib/pinx"
for l in libwlroots-0.19.so libliftoff.so.0 libdisplay-info.so.3 libseat.so.1; do
	for d in "$HOME/.local/share/customubuntu/sysroot/usr/lib" /usr/lib; do
		[ -e "$d/x86_64-linux-gnu/$l" ] || continue
		install -m644 "$d/x86_64-linux-gnu/$l" "$R/usr/local/lib/pinx/"
		break
	done
	[ -e "$R/usr/local/lib/pinx/$l" ] || { echo "missing $l"; exit 1; }
done
# The old OpenGL 1.4 driver for GMA graphics; image/amber.sh builds it.
cp -r "$HOME/.local/share/customubuntu/amber" "$R/usr/local/lib/pinx/"
# Games that start through pinx-game.
for l in armagetronad chromium-bsu gltron; do
	ln -sf pinx-game "$R/usr/local/bin/$l"
done
# TuxKart; image/tuxkart.sh builds it.
mkdir -p "$R/usr/local/games" "$R/usr/local/share/games/tuxkart"
install -m755 "$HOME/.local/share/customubuntu/tuxkart/tuxkart" "$R/usr/local/games/"
cp -r --no-preserve=mode "$HOME/.local/share/customubuntu/tuxkart/data/." \
	"$R/usr/local/share/games/tuxkart/"
install -m644 config/cities.txt config/bashrc image/brand.sh image/services.sh wallpapers/CREDITS.md "$S/pinx/"
install -m644 wallpapers/classic-default.png "$S/pinx/wallpaper.png"
cp -r --no-preserve=mode config/fastfetch "$R/etc/xdg/"
install -m644 logo/pinkbuntu.txt "$S/pinx/logo.txt"
mkdir -p "$S/icons/hicolor/scalable/apps" "$S/pinx/browser" \
	"$S/applications" "$R/usr/local/share/applications"
install -m644 config/browser/start.html config/browser/SearchEngines \
	config/browser/logo.png "$S/pinx/browser/"
install -m644 config/browser/pinkbuntu-browser.desktop "$S/applications/"
cp -r --no-preserve=mode config/pinxlight "$S/pinx/"
mv "$S/pinx/pinxlight/pinxlight.desktop" "$S/applications/"
# Our browsers and terminal in the menu, not a second entry for NetSurf or
# Firefox, or for the xterm of older versions.
for f in netsurf-gtk firefox-esr debian-xterm debian-uxterm; do
	printf '[Desktop Entry]\nType=Application\nName=%s\nExec=true\nNoDisplay=true\n' $f \
		>"$R/usr/local/share/applications/$f.desktop"
done
mkdir -p "$S/plymouth/themes/pinkbuntu"
install -m644 logo/boot/*.png logo/boot/pinkbuntu.* "$S/plymouth/themes/pinkbuntu/"
install -m644 config/pinkbuntu-3dtest.desktop config/pinkbuntu-install.desktop \
	config/tuxkart.desktop "$S/applications/"
install -m644 config/mimeapps.list "$R/etc/xdg/"
install -m644 logo/pinkbuntu.svg "$S/icons/hicolor/scalable/apps/"
install -m644 config/gtk-3.0/gtk.css "$S/themes/Pinx/gtk-3.0/"
python3 image/icons.py "$2" "$S/icons/Pinx"
printf '[Desktop Entry]\nName=Pinx\nExec=pinx-session\nType=Application\n' \
	>"$S/xsessions/pinx.desktop"
printf '[Settings]\ngtk-theme-name=Pinx\ngtk-icon-theme-name=Pinx\ngtk-font-name=Ubuntu 10\n' \
	>"$R/etc/gtk-3.0/settings.ini"
cat >"$S/glib-2.0/schemas/90_pinx.gschema.override" <<X
[org.gnome.desktop.interface]
gtk-theme='Pinx'
icon-theme='Pinx'
font-name='Ubuntu 10'
color-scheme='prefer-dark'
X
echo LANG=C.UTF-8 >"$R/etc/locale.conf"
