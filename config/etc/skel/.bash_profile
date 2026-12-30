[ -f ~/.bashrc ] && . ~/.bashrc
# Logging in on the first console starts the desktop.
[ "$(tty)" = /dev/tty1 ] && exec pinx-session
