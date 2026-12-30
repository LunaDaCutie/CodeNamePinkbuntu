#!/bin/sh
# Runs once as init inside the VM: finishes the Ubuntu install, then resets (QEMU exits).
export PATH=/usr/sbin:/usr/bin:/sbin:/bin HOME=/root LANG=C.UTF-8 \
	DEBIAN_FRONTEND=noninteractive
mount -t proc proc /proc; mount -t sysfs sys /sys
mount -t devtmpfs dev /dev 2>/dev/null
mkdir -p /dev/pts; mount -t devpts devpts /dev/pts
mount -o remount,rw /
finish() { echo "FIRST-BOOT: $1"; sync; mount -o remount,ro /; echo b >/proc/sysrq-trigger; sleep 9; }
/debootstrap/debootstrap --second-stage || { tail -30 /debootstrap/debootstrap.log; finish FAILED-base; }
rm -f /etc/apt/sources.list
mkdir -p /etc/apt/sources.list.d; mv /ubuntu.sources /etc/apt/sources.list.d/
apt-get install -y -o Dpkg::Options::=--force-confold --no-download --no-install-recommends @PKGS@ || finish FAILED-packages
apt-get clean

/usr/lib/x86_64-linux-gnu/glib-2.0/glib-compile-schemas /usr/share/glib-2.0/schemas
ln -sf @TZ@ /etc/localtime
echo 'LABEL=pinx / ext4 defaults 0 1' >/etc/fstab
useradd -m -s /bin/bash -G video,input,render,sudo luna
for d in Documents Downloads Music Pictures Videos; do mkdir -p /home/luna/$d; done
# tty1 logs straight in and starts the desktop; logging out returns here.
mkdir -p /etc/systemd/system/getty@tty1.service.d
cat >/etc/systemd/system/getty@tty1.service.d/autologin.conf <<'X'
[Service]
ExecStart=
ExecStart=-/sbin/agetty --autologin luna --noclear %I $TERM
X
cat >/home/luna/.bash_profile <<'X'
[ -f ~/.bashrc ] && . ~/.bashrc
if [ "$(tty)" = /dev/tty1 ]; then
	exec pinx-session
fi
X
sh /usr/share/pinx/brand.sh
echo pinkbuntu >/etc/hostname
echo "127.0.0.1 localhost pinkbuntu" >/etc/hosts
touch /home/luna/.hushlogin
chown -R luna:luna /home/luna
systemctl set-default multi-user.target
systemctl enable systemd-networkd systemd-resolved 2>/dev/null
rm -f /first-boot.sh
finish OK
