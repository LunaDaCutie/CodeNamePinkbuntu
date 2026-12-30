#!/bin/bash
# Builds a small Ubuntu disk that boots into pinx. Needs no root:
#   unpack - unpack packages and make the disk (under fakeroot)
#   setup  - boot once so Ubuntu configures itself inside the VM
set -eo pipefail
cd "$(dirname "$0")/.."
D="$HOME/.local/share/customubuntu"; V="${VMDIR:-$D/vm}"; ROOT="$V/root"
PKGS="linux-image-generic systemd-sysv dbus dbus-user-session libpam-systemd
 udev kmod libpangocairo-1.0-0 libxrandr2 xserver-xorg-core
 xserver-xorg-input-libinput xserver-xorg-video-intel xinit xauth xterm
 thunar humanity-icon-theme gsettings-desktop-schemas tzdata
 fastfetch fonts-ubuntu xkb-data libgl1-mesa-dri iproute2 less"
# Open graphics drivers for old cards. The last line has no kernel driver to
# lean on; xserver-xorg-legacy lets X run as root for those cards only.
PKGS="$PKGS xserver-xorg-video-ati xserver-xorg-video-amdgpu
 xserver-xorg-video-nouveau xserver-xorg-video-fbdev
 xserver-xorg-video-r128 xserver-xorg-video-mga xserver-xorg-video-openchrome
 xserver-xorg-video-vesa xserver-xorg-legacy"
# Wayland mode, network, and what release upgrades need.
PKGS="$PKGS libwlroots-0.19 xwayland systemd-resolved ca-certificates sudo
 ubuntu-release-upgrader-core network-manager wpasupplicant wireless-regdb
 polkitd netplan.io"
# The browser's engine.
PKGS="$PKGS netsurf-gtk"
# Documents and spreadsheets; opens and saves Word and Excel files.
PKGS="$PKGS abiword gnumeric"
. /etc/os-release
mkdir -p "$V/debs"

# Its own fresh package lists, so an outdated PC does not matter.
apt_() { apt-get -o Dir::State="$V/apt" -o Dir::State::status="$V/empty" \
	-o Dir::Cache="$V/apt/cache" -o Debug::NoLocking=1 "$@"; }

unpack() {
	[ -e "$ROOT" ] && { echo "remove $ROOT first"; exit 1; }
	: >"$V/empty"; mkdir -p "$V/apt/lists/partial" "$V/apt/cache/archives/partial"
	apt_ update -qq
	( # everything the desktop needs, resolved as if nothing were installed
		cd "$V/debs"
		apt_ -s install \
			--no-install-recommends $PKGS | awk '/^Inst/{print $2}' \
			| xargs -P 6 -n 20 apt-get -o Dir::State="$V/apt" \
			-o Dir::State::status="$V/empty" -o Dir::Cache="$V/apt/cache" \
			download -qq
	) &
	local dl=$!
	(cd "$V" && apt-get download -qq debootstrap && dpkg-deb -x debootstrap_*.deb tool)
	export DEBOOTSTRAP_DIR="$V/tool/usr/share/debootstrap"
	"$V/tool/usr/sbin/debootstrap" --foreign --variant=minbase \
		"$VERSION_CODENAME" "$ROOT" http://archive.ubuntu.com/ubuntu \
		| tail -2
	wait $dl
	cp "$V"/debs/*.deb "$ROOT/var/cache/apt/archives/"
	mkdir -p "$ROOT/var/lib/apt/lists"
	cp "$V"/apt/lists/*ubuntu* "$ROOT/var/lib/apt/lists/" 2>/dev/null || true
	cp /etc/apt/sources.list.d/ubuntu.sources "$V/ubuntu.sources"

	dpkg-deb -x "$V"/debs/humanity-icon-theme_*.deb "$V/hum"
	sh image/theme.sh "$ROOT" "$V/hum/usr/share/icons"
	install -m644 "$V/ubuntu.sources" "$ROOT/ubuntu.sources"
	sed "s|@PKGS@|$(echo $PKGS)|; s|@TZ@|$(readlink /etc/localtime)|" image/first-boot.sh >"$ROOT/first-boot.sh"
	chmod 755 "$ROOT/first-boot.sh"
	rm -f "$V/disk.img"
	/usr/sbin/mke2fs -q -t ext4 -L pinx -d "$ROOT" "$V/disk.img" 6G
	dpkg-deb --fsys-tarfile "$(ls "$V"/debs/linux-image-[0-9]*.deb | head -1)" \
		| tar -xO --wildcards './boot/vmlinuz-*' >"$V/vmlinuz"
	ls -lh "$V/disk.img" "$V/vmlinuz"; du -sh "$ROOT"
}

case "$1" in
unpack)
	if [ -z "$FAKEROOTKEY" ]; then exec fakeroot bash image/build.sh unpack; fi
	unpack ;;
setup)
	image/run.sh setup ;;
*) echo "usage: $0 unpack|setup"; exit 1 ;;
esac
