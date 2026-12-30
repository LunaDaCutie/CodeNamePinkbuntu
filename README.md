<img src="logo/pinkbuntu.svg" width="96" alt="Pinkbuntu logo: a heart in a ring">

# Pinkbuntu

A light, dark pink desktop for old netbooks, on a small Ubuntu 26.04 base.
It has the classic two-panel layout of Ubuntu 11.x. Goals: idle under 1 GB of
RAM and usable on an Intel Atom N455 with GMA 3150 graphics.

The desktop is one small X11 window manager with the panels built in and no
compositor. Newer PCs can use the optional Wayland mode instead: System >
Switch to Wayland, or `pinx-mode wayland`. The first, Wayland-only version is
kept under the tag `wayland-version`.

Work in progress. The desktop is called Pinx.

- `src/` the window manager and panels, `pinx` (X11) and `pinx-wayland`
- `config/` terminal, shell, fetch and GTK theme
- `logo/` the logo and its ASCII art
- `wallpapers/` classic Ubuntu wallpapers in pink, see `CREDITS.md` there
- `image/` builds and runs a test disk in QEMU
- `tests/` runs the desktop on an invisible screen with simulated input

## Old hardware

Any 64-bit PC is meant to work, back to the first ones from 2003. Only open
drivers are used:

- Intel GMA 900, 950, 3100, 3150: Intel's own old X driver
- newer Intel, ATI/AMD Radeon and NVIDIA: the kernel's drivers
- ATI Rage 128, Matrox, VIA: their old X drivers
- anything else, and GMA 500/600/3600: a plain picture without 3D

Tested so far only in emulation (first Opteron, Core 2 class CPU, 1 GB of RAM),
not yet on real old graphics chips.

## What is in it

- Network: NetworkManager. The panel's network icon lists Wi-Fi networks and
  asks for the password; Network Settings has the rest.
- Wi-Fi and Ethernet drivers: Ubuntu's stock kernel with all its modules and
  firmware. Some Broadcom Wi-Fi cards need closed firmware; the network menu
  then offers to fetch it over a cable.
- Power: System > Power Mode has saver, balanced and performance, on PCs that
  can switch.
- Web: a small browser (the NetSurf engine) that searches with FrogFind. Pages
  that need modern JavaScript will not work in it.
  The project page opens at login; `touch ~/.config/pinx/no-welcome` stops that.
- Office: AbiWord and Gnumeric, which open and save Word and Excel files.
- Files: Thunar. Terminal: xterm.

Alt+F1 opens the menus; the arrow keys reach all of them, network included.

## Upgrading

Pinkbuntu uses Ubuntu's own packages, so it follows Ubuntu's releases. When a
new one is out, run `pinkbuntu-upgrade`. It installs all updates first, then
moves to the new release. The name, desktop and settings stay. Tried for real
from 26.04 to 26.10, in both display modes.

The test image logs in by itself and `sudo` asks for no password. Do not use
it as it is on a PC that others can reach.

Not affiliated with or endorsed by Canonical. Ubuntu is a trademark of
Canonical Ltd.
