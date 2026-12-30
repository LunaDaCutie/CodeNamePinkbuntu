#!/bin/sh
# Installs plume and its theme files into the folder $1 (a system root).
# $2 is an icons folder that holds Humanity. Run from the project folder.
set -e
R="$1"; S="$R/usr/share"
mkdir -p "$S/plume" "$S/wayland-sessions" "$S/icons/Plume" "$S/themes/Plume/gtk-3.0" \
	"$S/glib-2.0/schemas" "$R/usr/local/bin" "$R/etc/xdg" "$R/etc/gtk-3.0"
install -m755 "$HOME/.local/share/customubuntu/build/plume" config/bin/* "$R/usr/local/bin/"
install -m644 config/bashrc wallpapers/CREDITS.md "$S/plume/"
install -m644 wallpapers/classic-default.png "$S/plume/wallpaper.png"
cp -r --no-preserve=mode config/foot config/fastfetch "$R/etc/xdg/"
install -m644 config/gtk-3.0/gtk.css "$S/themes/Plume/gtk-3.0/"
python3 image/icons.py "$2" "$S/icons/Plume"
printf '[Desktop Entry]\nName=Plume\nExec=plume-session\nType=Application\n' \
	>"$S/wayland-sessions/plume.desktop"
printf '[Settings]\ngtk-theme-name=Plume\ngtk-icon-theme-name=Plume\ngtk-font-name=Ubuntu 10\n' \
	>"$R/etc/gtk-3.0/settings.ini"
cat >"$S/glib-2.0/schemas/90_plume.gschema.override" <<X
[org.gnome.desktop.interface]
gtk-theme='Plume'
icon-theme='Plume'
font-name='Ubuntu 10'
color-scheme='prefer-dark'
X
echo LANG=C.UTF-8 >"$R/etc/locale.conf"
