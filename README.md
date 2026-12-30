<img src="logo/pinkbuntu.svg" width="96" alt="Pinkbuntu logo: a heart in a ring">

# Pinkbuntu

A light, dark pink desktop for old netbooks, on a small Ubuntu 26.04 base.
It has the classic two-panel layout of Ubuntu 11.x. Goals: idle under 1 GB of
RAM and usable on an Intel Atom N455 with GMA 3150 graphics.

It is an X11 window manager with the panels built in: no compositor and no
Wayland session. The older Wayland version is kept under the tag
`wayland-version`.

Work in progress. The desktop is called Pinx.

- `src/` the window manager and panels (one program)
- `config/` terminal, shell, fetch and GTK theme
- `logo/` the logo and its ASCII art
- `wallpapers/` classic Ubuntu wallpapers in pink, see `CREDITS.md` there
- `image/` builds and runs a test disk in QEMU
- `tests/` runs the desktop on an invisible screen with simulated input

Not affiliated with or endorsed by Canonical. Ubuntu is a trademark of
Canonical Ltd.
