#!/bin/bash
# Builds a small Ubuntu disk that boots into pinx. Needs no root:
#   unpack - unpack packages and make the disk (under fakeroot)
#   setup  - boot once so Ubuntu configures itself inside the VM
#   flash  - make pinkbuntu.img for USB sticks and SD cards, BIOS and UEFI
set -eo pipefail
cd "$(dirname "$0")/.."
D="$HOME/.local/share/customubuntu"; V="${VMDIR:-$D/vm}"; ROOT="$V/root"
PKGS="linux-image-generic systemd-sysv dbus dbus-user-session libpam-systemd
 udev kmod whiptail libpangocairo-1.0-0 libxrandr2 xserver-xorg-core
 xserver-xorg-input-libinput xserver-xorg-video-intel xinit xauth libxft2
 thunar humanity-icon-theme gsettings-desktop-schemas tzdata
 fastfetch fonts-ubuntu xkb-data libgl1-mesa-dri iproute2 less"
# Open graphics drivers for old cards. The last line has no kernel driver to
# lean on; xserver-xorg-legacy lets X run as root for those cards only.
PKGS="$PKGS xserver-xorg-video-ati xserver-xorg-video-amdgpu
 xserver-xorg-video-nouveau xserver-xorg-video-fbdev
 xserver-xorg-video-r128 xserver-xorg-video-mga xserver-xorg-video-openchrome
 xserver-xorg-video-vesa xserver-xorg-legacy"
# What the classic Intel 3D driver (image/amber.sh) needs.
PKGS="$PKGS libdrm-intel1 libexpat1 libxcb-dri2-0 libxcb-glx0 libxcb-shm0 libxxf86vm1"
# Wayland mode, network, and what release upgrades need.
PKGS="$PKGS libwlroots-0.19 xwayland systemd-resolved ca-certificates sudo
 ubuntu-release-upgrader-core software-properties-common network-manager wpasupplicant wireless-regdb
 polkitd netplan.io"
# The browser's engine.
PKGS="$PKGS netsurf-gtk"
# PinxLight's engine, straight from Mozilla: Ubuntu only has it as a snap.
PKGS="$PKGS firefox-esr"
# USB Wi-Fi sticks the stock set misses; some first show up as a CD drive.
PKGS="$PKGS firmware-carl9170 usb-modeswitch"
# Chromebook keyboards; config/bin/pinx-chromebook starts it only there.
PKGS="$PKGS keyd"
# Documents and spreadsheets; opens and saves Word and Excel files.
PKGS="$PKGS abiword gnumeric"
# Archives: a small window for them, and Extract and Compress in the folders'
# right-click menu. 7zip-rar opens RAR files.
PKGS="$PKGS xarchiver thunar-archive-plugin 7zip 7zip-rar unzip zip bzip2"
# Small games that need only OpenGL 1.1; TuxKart is built by image/tuxkart.sh.
# config/bin/pinx-game starts them.
PKGS="$PKGS gltron chromium-bsu"
# Armagetron crashes at the start in Ubuntu 26.04, so this is the one from Ubuntu
# 26.10 and the libraries it needs. first-boot.sh installs it with the extras.
NEWER="armagetronad-common_0.2.9.3.0-1_all.deb armagetronad_0.2.9.3.0-1_amd64.deb"
NEWER_SHA="f37525894488725ebca4f155aa3886a98bca917f3256154da939f0bf87b02ba2
30160386126987f928108b739b547a516d2799b2072f95dd30e367607f54c7ac"
PKGS="$PKGS libcurl4t64 libglu1-mesa libpng16-16t64 libsdl-image1.2
 libsdl-mixer1.2 libsdl1.2debian libxml2-16"
# Graphics benchmark: glmark2 needs OpenGL 2.0, which even GMA 900-3150 get;
# glxgears and glxinfo work with anything.
PKGS="$PKGS glmark2-x11 mesa-utils"
# The rest of stock Ubuntu's hardware support: sound, Bluetooth, mobile modems,
# printers, scanners, USB drives, old PC cards, tablets, closed drivers.
# services.sh keeps these from running until they are needed.
PKGS="$PKGS alsa-utils alsa-ucm-conf alsa-topology-conf firmware-sof-signed
 pipewire-pulse pipewire-alsa wireplumber libspa-0.2-bluetooth bluez rfkill
 modemmanager cups cups-client cups-filters openprinting-ppds
 foomatic-db-compressed-ppds hplip ipp-usb printer-driver-brlaser
 printer-driver-c2esp printer-driver-foo2zjs printer-driver-m2300w
 printer-driver-min12xxw printer-driver-pnm2ppa printer-driver-ptouch
 printer-driver-pxljr printer-driver-sag-gdi printer-driver-splix
 avahi-daemon libnss-mdns sane-utils sane-airscan gvfs gvfs-backends udisks2
 thunar-volman ntfs-3g dosfstools exfatprogs systemd-timesyncd thermald
 pcmciautils inputattach xserver-xorg-input-wacom ubuntu-drivers-common
 rtkit libmtp-runtime"
# Starting from a stick or card, and growing to fill it.
PKGS="$PKGS initramfs-tools zstd grub-pc-bin grub2-common fdisk
 plymouth plymouth-label efibootmgr"
# Your own additions, if there is an extras folder: *.deb to install, files/ to
# copy over the system, setup.sh to run in it. Git leaves the folder alone.
for d in extras/*.deb; do
	[ ! -e "$d" ] || PKGS="$PKGS $(dpkg-deb -f "$d" Depends | sed 's/([^)]*)//g; s/|[^,]*//g; s/,/ /g; s/\blib\(c6\|gcc-s1\|stdc++6\)\b//g')"
done
. /etc/os-release
mkdir -p "$V/debs"

# Its own fresh package lists, so an outdated PC does not matter, and only the
# sources the image itself will use.
cat >"$V/apt.conf" <<X
Dir::State "$V/apt";
Dir::State::status "$V/empty";
Dir::Cache "$V/apt/cache";
Dir::Etc::SourceList "/dev/null";
Dir::Etc::SourceParts "$V/apt/sources";
Dir::Etc::PreferencesParts "$PWD/config/etc/apt/preferences.d";
Debug::NoLocking "1";
X
apt_() { APT_CONFIG="$V/apt.conf" apt-get "$@"; }

unpack() {
	[ -e "$ROOT" ] && { echo "remove $ROOT first"; exit 1; }
	: >"$V/empty"; mkdir -p "$V/apt/lists/partial" "$V/apt/cache/archives/partial" "$V/apt/sources"
	sed "s/@NAME@/$VERSION_CODENAME/g" image/ubuntu.sources >"$V/ubuntu.sources"
	cp "$V/ubuntu.sources" "$V/apt/sources/"
	sed "s|/etc/apt/keyrings|$PWD/config&|" config/etc/apt/sources.list.d/mozilla.sources \
		>"$V/apt/sources/mozilla.sources"
	apt_ update -qq
	# The classic Intel driver, built once.
	[ -e "$D/amber/dri/i915_dri.so" ] || VMDIR="$V" bash image/amber.sh
	# TuxKart, built once.
	[ -e "$D/tuxkart/tuxkart" ] || VMDIR="$V" bash image/tuxkart.sh
	( # everything the desktop needs, resolved as if nothing were installed
		cd "$V/debs"
		apt_ -s install \
			--no-install-recommends $PKGS | awk '/^Inst/{print $2}' \
			| APT_CONFIG="$V/apt.conf" xargs -P 6 -n 20 apt-get download -qq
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
	cp "$V"/apt/lists/*_dists_* "$ROOT/var/lib/apt/lists/" 2>/dev/null || true

	dpkg-deb -x "$V"/debs/humanity-icon-theme_*.deb "$V/hum"
	sh image/theme.sh "$ROOT" "$V/hum/usr/share/icons"
	install -m644 "$V/ubuntu.sources" "$ROOT/ubuntu.sources"
	sed "s|@PKGS@|$(echo $PKGS)|; s|@TZ@|$(readlink /etc/localtime)|" image/first-boot.sh >"$ROOT/first-boot.sh"
	chmod 755 "$ROOT/first-boot.sh"
	[ ! -d extras ] || cp -r extras "$ROOT/extras"
	mkdir -p "$ROOT/extras" "$V/newer"
	for f in $NEWER; do
		curl -sfL -o "$V/newer/$f" "https://launchpad.net/ubuntu/+archive/primary/+files/$f"
	done
	paste -d' ' <(echo "$NEWER_SHA") <(printf ' %s\n' $NEWER) |
		(cd "$V/newer" && sha256sum -c --quiet)
	cp "$V/newer"/*.deb "$ROOT/extras/"
	rm -f "$V/disk.img"
	/usr/sbin/mke2fs -q -t ext4 -L pinx -d "$ROOT" "$V/disk.img" 6G
	dpkg-deb --fsys-tarfile "$(ls "$V"/debs/linux-image-[0-9]*.deb | head -1)" \
		| tar -xO --wildcards './boot/vmlinuz-*' >"$V/vmlinuz"
	ls -lh "$V/disk.img" "$V/vmlinuz"; du -sh "$ROOT"
}

flash() {
	local r="$V/flash-root.img" out="$V/pinkbuntu.img" f="$V/flash"
	rm -rf "$f" "$r" "$out"; mkdir -p "$f/x" "$f/boot"
	(cd "$f" && apt_ download -qq shim-signed grub-efi-amd64-signed grub-efi-ia32-bin
	for d in *.deb; do dpkg-deb -x "$d" x; done)
	cp "$f/x/usr/lib/shim/shimx64.efi.signed.latest" "$f/boot/BOOTX64.EFI"
	cp "$f/x/usr/lib/shim/mmx64.efi" "$f/boot/"
	cp "$f/x/usr/lib/grub/x86_64-efi-signed/grubx64.efi.signed" "$f/boot/grubx64.efi"
	cp -r "$f/x/usr/lib/grub/i386-efi" "$f/boot/"
	unshare -r /usr/sbin/mke2fs -q -t ext4 -d "$f/boot" "$f/boot.img" 64M

	cp --sparse=always "$V/disk.img" "$r"
	/usr/sbin/e2fsck -fp "$r" || [ $? -eq 1 ]
	printf 'write image/flash-setup.sh /flash-setup.sh\nsif /flash-setup.sh mode 0100755\n' \
		| /usr/sbin/debugfs -w "$r" -f -

	# An MBR table: the oldest BIOSes know no other, and UEFI reads it too.
	# 3565 MB in all, which fits every "4 GB" stick.
	truncate -s 3565M "$out"
	printf 'label: dos\nstart=1MiB, size=64MiB, type=ef\nstart=65MiB, type=83, bootable\n' \
		| /usr/sbin/sfdisk -q "$out"
	qemu-system-x86_64 -machine q35 -accel kvm -cpu host -smp 4 -m 2G -no-reboot \
		-drive "file=$r,format=raw,if=virtio" \
		-drive "file=$out,format=raw,if=virtio,discard=unmap,detect-zeroes=unmap" \
		-drive "file=$f/boot.img,format=raw,if=virtio" \
		-nic none -display none -serial stdio -monitor none -kernel "$V/vmlinuz" \
		-append "root=/dev/vda rw console=ttyS0 init=/flash-setup.sh" \
		</dev/null 2>&1 | tee "$V/flash.log"
	grep -qa 'FLASH: OK' "$V/flash.log" || { echo "failed, see $V/flash.log"; exit 1; }
	dd if="$out" of="$r" bs=1M skip=65 conv=sparse status=none
	/usr/sbin/e2fsck -fn "$r"
	rm -rf "$r" "$f"
	ls -lsh "$out"
}

case "$1" in
unpack)
	if [ -z "$FAKEROOTKEY" ]; then exec fakeroot bash image/build.sh unpack; fi
	unpack ;;
setup)
	log="$V/setup.log"
	bash image/run.sh setup </dev/null 2>&1 | tee "$log"
	grep -qa 'FIRST-BOOT: OK' "$log" || { echo "setup failed, see $log"; exit 1; }
	# The setup replaces files it is running from, so tidy the disk after it.
	/usr/sbin/e2fsck -fp "$V/disk.img" || [ $? -eq 1 ] ;;
flash) flash ;;
*) echo "usage: $0 unpack|setup|flash"; exit 1 ;;
esac
