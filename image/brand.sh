#!/bin/sh
# Names the installed system Pinkbuntu. Run as root inside it; apt runs it
# again after every install, so the version is right after an upgrade too.
# ID stays "ubuntu", so Ubuntu's own packages and tools keep working.
set -e
. /usr/lib/os-release
sed -e 's/^NAME=.*/NAME="Pinkbuntu"/' \
	-e "s/^PRETTY_NAME=.*/PRETTY_NAME=\"Pinkbuntu $VERSION_ID\"/" \
	-e 's/^LOGO=.*/LOGO=pinkbuntu/' /usr/lib/os-release >/etc/os-release.new
mv -f /etc/os-release.new /etc/os-release # was a link to Ubuntu's file
# The login prompt.
printf 'Pinkbuntu %s \\n \\l\n\n' "$VERSION_ID" >/etc/issue
