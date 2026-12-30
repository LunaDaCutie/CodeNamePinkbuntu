#!/bin/sh
# Installs pinx and its theme files into the folder $1 (a system root).
# $2 is an icons folder that holds Humanity. Run from the project folder.
set -e
R="$1"; S="$R/usr/share"
mkdir -p "$S/pinx" "$S/xsessions" "$S/icons/Pinx" "$S/themes/Pinx/gtk-3.0" \
	"$S/glib-2.0/schemas" "$R/usr/local/bin" "$R/etc/xdg" "$R/etc/gtk-3.0" "$R/etc/X11"
cp -r --no-preserve=mode config/etc/. "$R/etc/"
install -m755 "$HOME/.local/share/customubuntu/build/pinx" \
	"$HOME/.local/share/customubuntu/build/pinx-wayland" config/bin/* "$R/usr/local/bin/"
install -m644 config/bashrc config/xterm.ad image/brand.sh wallpapers/CREDITS.md "$S/pinx/"
install -m644 wallpapers/classic-default.png "$S/pinx/wallpaper.png"
cp -r --no-preserve=mode config/fastfetch "$R/etc/xdg/"
install -m644 logo/pinkbuntu.txt "$S/pinx/logo.txt"
mkdir -p "$S/icons/hicolor/scalable/apps"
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
