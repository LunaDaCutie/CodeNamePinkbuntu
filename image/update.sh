#!/bin/bash
# Updates an existing VM disk in place, keeping the files in it.
#   update.sh <folder with new .deb files> <package names...>
#   update.sh                 only pinx and its theme
set -eo pipefail
cd "$(dirname "$0")/.."
V="${VMDIR:-$HOME/.local/share/customubuntu/vm}"; P="$V/payload"
pgrep -f "file=${DISK:-$V/disk.img}" >/dev/null && { echo "shut the VM down first"; exit 1; }
debs="${1:-}"; [ $# -eq 0 ] || shift
rm -rf "$P"; mkdir -p "$P/debs" "$P/files"
[ -z "$debs" ] || cp "$debs"/*.deb "$P/debs/"
sh image/theme.sh "$P/files" "${ICONS:-/usr/share/icons}"
cat >"$P/update.sh" <<X
[ -z "$*" ] || cp /mnt/debs/*.deb /var/cache/apt/archives/
[ -z "$*" ] || apt-get install -y -o Dpkg::Options::=--force-confold --no-download \
	--no-install-recommends $* || exit 1
apt-get clean
# the desktop was called plume at first
rm -rf /usr/share/plume /usr/share/themes/Plume /usr/share/icons/Plume \
	/usr/share/xsessions/plume.desktop /usr/local/bin/plume* \
	/usr/share/glib-2.0/schemas/90_plume.gschema.override
cp -r --no-preserve=ownership /mnt/files/. /
sh /usr/share/pinx/brand.sh
/usr/lib/x86_64-linux-gnu/glib-2.0/glib-compile-schemas /usr/share/glib-2.0/schemas
printf '%s\\n' '[ -f ~/.bashrc ] && . ~/.bashrc' \
	'[ "\$(tty)" = /dev/tty1 ] && exec pinx-session' >/home/luna/.bash_profile
ln -sf $(readlink /etc/localtime) /etc/localtime
X
cat >"$V/stub" <<'X'
#!/bin/sh
export PATH=/usr/sbin:/usr/bin:/sbin:/bin HOME=/root LANG=C.UTF-8 DEBIAN_FRONTEND=noninteractive
mount -t proc proc /proc; mount -t sysfs sys /sys; mkdir -p /dev/pts
mount -t devpts devpts /dev/pts; mount -o remount,rw /; mount /dev/vdb /mnt
sh -e /mnt/update.sh && echo "UPDATE: OK" || echo "UPDATE: FAILED"
umount /mnt; sync; mount -o remount,ro /; echo b >/proc/sysrq-trigger; sleep 9
X
rm -f "$V/payload.img"
unshare -r /usr/sbin/mke2fs -q -t ext4 -d "$P" "$V/payload.img" 400M
/usr/sbin/e2fsck -fp "${DISK:-$V/disk.img}" >/dev/null || [ $? -le 1 ]
/usr/sbin/debugfs -w "${DISK:-$V/disk.img}" -f - >/dev/null 2>&1 <<X
rm /pinx-update
write $V/stub /pinx-update
sif /pinx-update mode 0100755
X
timeout 100 bash image/run.sh update </dev/null >"$V/update.log" 2>&1 || true
grep -a "UPDATE:" "$V/update.log" || tail -20 "$V/update.log"
