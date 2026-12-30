#!/bin/sh
# Sets which services start. Run as root inside the system.
rm -f /etc/systemd/network/80-wired.network # NetworkManager does this now
chmod 600 /etc/netplan/01-pinkbuntu.yaml
systemctl disable systemd-networkd.service systemd-networkd.socket \
	systemd-networkd-wait-online.service NetworkManager-wait-online.service
systemctl enable NetworkManager systemd-resolved pinx-power
exit 0
