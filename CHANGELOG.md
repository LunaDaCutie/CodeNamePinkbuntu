# Changelog

Newest first. Everything so far is a test version.

## 0.2: the first image you can flash (30 December 2026)

**New**

- One image for USB sticks and SD cards. No installer: it is the whole system
  disk, and it grows to fill the stick or card on the first start.
- Starts on BIOS or CSM and on UEFI, with Secure Boot on or off.
- The first start asks for your user name, password and time zone. No more
  automatic login, and no ready-made password.
- A loading screen: the heart logo beats while the system starts.
- NoirGuard, a traffic blocker and virus scanner, is already installed. It does
  nothing online until you click "Update list".
- Graphics Benchmark in System Tools (glmark2). It says whether the graphics
  chip or the CPU does the drawing.
- A license.

**Better**

- Old Intel graphics (GMA) are set up to do 3D on the chip, not the CPU.
- The desktop and the main programs do not need OpenGL at all.

**Fixed**

- Every PC now gets its own machine ID.
- `sudo` asks for your password.

## 0.1: the desktop (30 December 2026)

**Desktop**

- Pinx, our own window manager and desktop: two panels, menus, four
  workspaces, in the style of Ubuntu 11.x, dark and pink.
- The Pinkbuntu name and heart logo, also in the terminal's system info.
- Pink versions of the classic Ubuntu wallpapers, and a black terminal with
  pink text.
- X11 by default, with an optional Wayland mode for modern PCs.

**Programs**

- A small browser that searches with FrogFind.
- AbiWord and Gnumeric for documents and spreadsheets, offline.
- Network menu with Wi-Fi, and power modes.
- `pinkbuntu-upgrade` moves to the next Ubuntu release.

**Hardware**

- The same drivers, firmware, printers, modems and sound support as stock
  Ubuntu, started only when needed.
- Open drivers for old graphics cards, and an installer for the closed
  firmware some Broadcom Wi-Fi cards need.

**Fixed**

- Switching windows no longer gets stuck when a window closes or the PC is
  busy.
- Windows that grow after opening stay on the screen.
