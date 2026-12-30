#!/bin/sh
# Names the installed system Pinkbuntu. Run as root inside it.
# ID stays "ubuntu", so Ubuntu's own packages and tools keep working.
set -e
. /usr/lib/os-release
rm -f /etc/os-release # a link to Ubuntu's file, which stays as it is
sed -e 's/^NAME=.*/NAME="Pinkbuntu"/' \
	-e "s/^PRETTY_NAME=.*/PRETTY_NAME=\"Pinkbuntu $VERSION_ID\"/" \
	-e '/^LOGO=/d' /usr/lib/os-release >/etc/os-release
echo LOGO=pinkbuntu >>/etc/os-release
printf 'Pinkbuntu %s \\n \\l\n\n' "$VERSION_ID" >/etc/issue
echo pinkbuntu >/etc/hostname
echo '127.0.0.1 localhost pinkbuntu' >/etc/hosts
for h in /home/*; do touch "$h/.hushlogin"; done
