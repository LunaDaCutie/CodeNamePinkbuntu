<img src="logo/pinkbuntu.svg" width="96" alt="Pinkbuntu logo: a heart in a ring">

# Pinkbuntu

A light, dark pink desktop for old netbooks, on a small Ubuntu 26.04 base.
It has the classic two-panel layout of Ubuntu 11.x. Goals: idle under 1 GB of
RAM and usable on an Intel Atom N455 with GMA 3150 graphics.

The desktop is one small X11 window manager with the panels built in: square,
flat windows, no animations and no compositor. Newer PCs can use the optional Wayland mode instead: System >
Switch to Wayland, or `pinx-mode wayland`. The first, Wayland-only version is
kept under the tag `wayland-version`.

Work in progress. The desktop is called Pinx.

![The desktop on 1 GB of RAM at 1024x600](screenshot-vm.png)
![Files and the Applications menu](screenshot-folders.png)
![The first start asks for a name, a password and a city](screenshot-setup.png)
![Install to Disk lists the disks to choose from](screenshot-install.png)

- `src/` the window manager and panels, `pinx` (X11) and `pinx-wayland`
- `config/` shell, browsers, fetch and GTK theme
- `logo/` the logo and its ASCII art
- `wallpapers/` classic Ubuntu wallpapers in pink, see `CREDITS.md` there
- `image/` builds and runs a test disk in QEMU
- `tests/` runs the desktop on an invisible screen with simulated input

## Old hardware

Any 64-bit PC is meant to work, back to the first ones from 2003. Only open
drivers are used:

- Intel GMA 900, 950, 3100, 3150: Intel's own old X driver
  (3D through today's Mesa or the classic Mesa Amber driver, OpenGL 1.4;
  System > 3D Driver or `pinx-gpu` switches)
- newer Intel, ATI/AMD Radeon and NVIDIA: the kernel's drivers
- ATI Rage 128, Matrox, VIA: their old X drivers
- anything else, and GMA 500/600/3600: a plain picture without 3D

Tested in emulation (first Opteron, Core 2 class CPU, 1 GB of RAM) and started
on one real netbook with an Atom N455 and GMA 3150, where the graphics chip
draws 3D with the classic driver.

## Putting it on a USB stick or SD card

Download the image from the
[releases page](https://github.com/LunaDaCutie/CodeNamePinkbuntu/releases).

No installer is needed. The image becomes the whole system disk: write it to a
stick or card of 4 GB or more, start the PC from it, and it grows to fill all
the space on the first start. This erases what was on the stick or card. The
first start also makes a 500 MB swap file on it, if there is room.

- Rufus: pick the `.img` file, and "DD Image" if it asks
- balenaEtcher, Popsicle (System76): pick the `.img` file and flash

To also have it on a disk inside the PC, start from the stick and open System
Tools > Install to Disk. Pick the disk and give your password. **It erases that
whole disk**, Windows included. It copies the system as it is, with your user
and files. The stick stays as it was and still starts by itself.

It starts on BIOS or CSM and on UEFI. If the download ends in `.xz`,
balenaEtcher takes it as it is; for the others unpack it first (7-Zip).

To build it yourself on Ubuntu or WSL, after compiling the desktop:

    image/build.sh unpack
    image/build.sh setup
    image/build.sh flash

The image ends up in `~/.local/share/customubuntu/vm/pinkbuntu.img`.

To add your own packages, make an `extras` folder first, with `.deb` files, a
`files/` folder to copy over the system, and a `setup.sh` to run in it. The
ready-made image has NoirGuard added this way.

## What is in it

- Network: NetworkManager. The panel's network icon lists Wi-Fi networks and
  asks for the password; Network Settings has the rest.
- Wi-Fi and Ethernet drivers: Ubuntu's stock kernel with all its modules and
  firmware. Some Broadcom Wi-Fi cards need closed firmware; the network menu
  then offers to fetch it over a cable.
- Sound: PipeWire. The panel's speaker icon and the volume keys set the volume.
- Chromebook keyboards: the top row does what is printed on it. Search with a
  top key gives F1 to F10, Search+Backspace is Delete, Search with an arrow is
  Home, End, Page Up or Page Down, and Alt+Search is Caps Lock. It turns itself
  on when it sees a Chromebook; `sudo pinx-chromebook on` or `off` decides by
  hand. The Chromebook has to be able to start other systems first, which
  usually means replacing its firmware. Only tried in an emulated PC so far.
- Power: System > Power Mode has saver, balanced and performance, on PCs that
  can switch.
- Web: a small browser (the NetSurf engine) that searches with FrogFind. Pages
  that need modern JavaScript will not work in it.
- Modern web: PinxLight. It is Mozilla's own Firefox ESR, unchanged, with our
  settings and dark pink square look. `apt` keeps it up to date. It is much
  heavier than the small browser; on a PC with 1 GB of RAM, keep few tabs open.
- The project page opens at login; `touch ~/.config/pinx/no-welcome` stops that.
- 3D test: System Tools > Graphics Benchmark runs glmark2 and says whether the
  graphics chip or the CPU does the drawing.
- Protection: NoirGuard blocks known-bad sites and scans files. It starts with
  no lists; click "Update list" in it to download them. It is a build of a
  separate project whose code is not in this repo.
- Office: AbiWord and Gnumeric, which open and save Word and Excel files.
- Archives: Xarchiver (zip, 7z, tar, RAR), also in the folders' right-click menu.
- Game: TuxKart 0.4.0, Steve Baker's original from 2004, for graphics chips with
  OpenGL 1. Arrow keys drive, `F` fires, `P` pauses, Escape quits.
  `image/tuxkart.sh` builds it from the original source, GPL 2.
- More OpenGL 1 games: Armagetron Advanced, GLtron and Chromium B.S.U.
- Files: Thunar. Terminal: PinxTerm, our own (`src/pinxterm.c`).

Alt+F1 opens the menus; the arrow keys reach all of them, network included.

## Upgrading

Pinkbuntu uses Ubuntu's own packages, so it follows Ubuntu's releases. When a
new one is out, run `pinkbuntu-upgrade`. It installs all updates first, then
moves to the new release. The name, desktop and settings stay. Tried for real
from 26.04 to 26.10, in both display modes.

The first start shows one small window that asks for a user name, a password
and your city, which sets the clock. There is no automatic login and no default
password, and `sudo` asks for yours.

Not affiliated with or endorsed by Canonical. Ubuntu is a trademark of
Canonical Ltd. Firefox is a trademark of the Mozilla Foundation. City names
come from [GeoNames](https://www.geonames.org) (CC BY 4.0).

What changed: [CHANGELOG.md](CHANGELOG.md). License and warranty: [LICENSE](LICENSE).
