#!/bin/sh
# Sets which services start. Run as root inside the system.
# Hardware helpers wait for their hardware or first use, so they cost no RAM
# on PCs that do not need them.
rm -f /etc/systemd/network/80-wired.network # NetworkManager does this now
chmod 600 /etc/netplan/01-pinkbuntu.yaml
systemctl disable systemd-networkd.service systemd-networkd.socket \
	systemd-networkd-wait-online.service NetworkManager-wait-online.service
systemctl enable NetworkManager systemd-resolved systemd-timesyncd pinx-power \
	pinkbuntu-newuser pinkbuntu-grow
[ ! -e /usr/lib/systemd/system/keyd.service ] || systemctl enable keyd
# Printing starts with the first print job or a visit to localhost:631.
systemctl disable cups.service cups.path avahi-daemon.service
systemctl enable cups.socket avahi-daemon.socket
# Mobile modems: started by config/etc/udev/rules.d/80-pinx-modem.rules.
systemctl disable ModemManager.service
# Bluetooth starts by itself when there is an adapter. Sound starts when a
# program first plays something.
systemctl --global disable pipewire.service pipewire-pulse.service \
	filter-chain.service mpris-proxy.service
systemctl --global enable pipewire.socket pipewire-pulse.socket
# People who may use sudo may also set up printers.
for u in $(getent group sudo | cut -d: -f4 | tr , ' '); do
	usermod -aG lpadmin "$u"
done
# The loading screen; image/flash-setup.sh puts it into the start files.
t=/usr/share/plymouth/themes
[ ! -e /usr/sbin/plymouthd ] || update-alternatives --quiet --install \
	$t/default.plymouth default.plymouth $t/pinkbuntu/pinkbuntu.plymouth 200
exit 0
