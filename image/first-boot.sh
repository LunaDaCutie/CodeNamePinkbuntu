#!/bin/sh
# Runs once as init inside the VM: finishes the Ubuntu install, then resets (QEMU exits).
export PATH=/usr/sbin:/usr/bin:/sbin:/bin HOME=/root LANG=C.UTF-8 \
	DEBIAN_FRONTEND=noninteractive
kernel_mounts() {
	[ -e /proc/self ] || mount -t proc proc /proc
	[ -e /sys/kernel ] || mount -t sysfs sys /sys
	[ -e /dev/null ] || mount -t devtmpfs dev /dev
	mkdir -p /dev/pts; [ -e /dev/pts/ptmx ] || mount -t devpts devpts /dev/pts
}
finish() {
	echo "FIRST-BOOT: $1"
	kernel_mounts
	sync
	echo u >/proc/sysrq-trigger; sleep 1
	echo b >/proc/sysrq-trigger; sleep 9
}
kernel_mounts
mount -o remount,rw /
/debootstrap/debootstrap --second-stage || { tail -30 /debootstrap/debootstrap.log; finish FAILED-base; }
kernel_mounts # the line above took them away again
rm -f /etc/apt/sources.list
mkdir -p /etc/apt/sources.list.d; mv /ubuntu.sources /etc/apt/sources.list.d/
apt-get install -y -o Dpkg::Options::=--force-confold --no-download --no-install-recommends @PKGS@ || finish FAILED-packages
apt-get clean

/usr/lib/x86_64-linux-gnu/glib-2.0/glib-compile-schemas /usr/share/glib-2.0/schemas
ln -sf @TZ@ /etc/localtime
echo 'LABEL=pinx / ext4 defaults 0 1' >/etc/fstab
# No user and no password in the image: the first start asks for both.
for d in Documents Downloads Music Pictures Videos; do mkdir -p /etc/skel/$d; done
mkdir -p /var/lib/pinx; : >/var/lib/pinx/need-user
sh /usr/share/pinx/brand.sh
echo pinkbuntu >/etc/hostname
echo "127.0.0.1 localhost pinkbuntu" >/etc/hosts
systemctl set-default multi-user.target
sh /usr/share/pinx/services.sh 2>/dev/null
if [ -d /extras ]; then
	set -- /extras/*.deb
	[ ! -e "$1" ] || dpkg -i "$@" || finish FAILED-extras
	[ ! -d /extras/files ] || cp -r --no-preserve=ownership /extras/files/. /
	[ ! -e /extras/setup.sh ] || sh -e /extras/setup.sh || finish FAILED-extras
	rm -rf /extras; apt-get clean
fi
rm -f /first-boot.sh
finish OK
