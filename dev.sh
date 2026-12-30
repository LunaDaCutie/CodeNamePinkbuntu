#!/bin/bash
# Runs a command with the private dev libraries (no root install needed).
#   ./dev.sh make            build
#   ./dev.sh run [args]      build, then start plume in a window
set -e
cd "$(dirname "$0")"
D="$HOME/.local/share/customubuntu"
R="$D/sysroot"
L=usr/lib/x86_64-linux-gnu
export B="${B:-$D/build}"
export PATH="$R/usr/bin:$PATH"
export LD_LIBRARY_PATH="$R/$L"
export PKG_CONFIG="$R/usr/bin/pkgconf"
export PKG_CONFIG_SYSROOT_DIR="$R"
export PKG_CONFIG_LIBDIR="$R/$L/pkgconfig:$R/usr/share/pkgconfig:/$L/pkgconfig:/usr/share/pkgconfig"
export PROTO="$R/usr/share/wayland-protocols"
export LIBRARY_PATH="$R/$L" LDFLAGS="-L$R/$L -Wl,-rpath-link,$R/$L"

# Theme files, used straight from this folder.
export PLUME_SHARE="$PWD/config"
export PLUME_WALLPAPER="${PLUME_WALLPAPER:-$PWD/wallpapers/classic-default.png}"
export PATH="$PWD/config/bin:$PATH"
export XDG_CONFIG_DIRS="$PWD/config:/etc/xdg"
export XDG_DATA_DIRS="$R/usr/share:/usr/local/share:/usr/share"
export TERMINFO_DIRS="$R/usr/share/terminfo:/etc/terminfo:/lib/terminfo:/usr/share/terminfo"

# Dev packages ship libfoo.so -> libfoo.so.1; point it at the system's copy
# when the library itself was already installed.
find "$R/$L" -maxdepth 1 -xtype l | while read -r l; do
	t="/$L/$(basename "$(readlink "$l")")"
	[ -e "$t" ] && ln -sfn "$t" "$l"
done

if [ "$1" = run ]; then
	shift
	make -s -j"$(nproc)"
	exec "$B/plume" "$@"
fi
exec "$@"
