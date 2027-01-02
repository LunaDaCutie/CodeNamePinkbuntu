# Changelog

Newest first. Everything so far is a test version.

## 0.7: more OpenGL 1 games (2 January 2027)

**New**

- Three more games that need only OpenGL 1.1: Armagetron Advanced and GLtron
  (light cycles) and Chromium B.S.U. (a space shooter). They start in a
  640x480 window; their own menus change that. Armagetron is the version from
  Ubuntu 26.10, because the one in 26.04 crashes at the start.

## 0.6: TuxKart and archives (2 January 2027)

**New**

- Archives: Xarchiver opens and makes zip, 7z and tar files and opens RAR
  files. In the folders, the right-click menu has Extract Here and Create
  Archive.
- TuxKart, the 2004 original: Applications > Games. It needs nothing newer than
  OpenGL 1.1, so old Intel graphics can run it. It is built from the original
  source with small changes: sound through ALSA, a window that fits a netbook
  screen, a correct picture in wide windows, and at most 60 frames a second.

## 0.5: install to disk, sound, old Intel 3D (31 December 2026)

**New**

- System Tools > Install to Disk copies the running system to a disk inside
  the PC, with your user and files. It lists the disks by name and size, you
  pick one, and it asks for your password before it erases anything. It uses
  the whole disk, so it cannot sit next to Windows. The stick is not changed
  and still works by itself.
- Volume: a speaker icon in the panel with a menu, the mouse wheel on it, and
  the keyboard's volume and mute keys.
- System > 3D Driver, on PCs with old Intel graphics (GMA 900 to 3150). Today's
  Mesa does not reach the chip on a real GMA 3150 netbook and draws with the
  CPU. The classic OpenGL 1.4 driver from Mesa Amber now comes along, and is
  picked by itself when the new one cannot use the chip. It works on a real
  GMA 3150.
- PinxTerm has a scroll bar. Shift+Up and Shift+Down move one line.
- Chromebook keyboards: the top row does what is printed on it, and Search
  gives the missing keys (F1 to F10, Delete, Home, End, Page Up, Page Down).
  It turns itself on when it sees a Chromebook and costs other PCs no RAM. Not
  yet tried on a real one.
- The keyboard's brightness keys change the screen and the light under the
  keys.

**Better**

- Starts sooner from slow sticks: what is read before the system runs is half
  the size.

## 0.4: square and flat (30 December 2026)

**New**

- A simpler look: square windows, flat colours, no rounded corners, gradients
  or animations. Panels, menus, workspaces and shortcuts work as before. The
  X11 desktop no longer needs the big drawing libraries it used.
- PinxLight, a second browser for modern websites. It is Mozilla's Firefox ESR
  with light settings and our dark pink square look, and `apt` updates it. With
  one page open in 1 GB of RAM, the system uses about 120 MB less than with
  plain Firefox. Many tabs or YouTube still fill 1 GB quickly.
- The first start is one small window: user name, password and your city.
  It knows 64,000 cities and sets the clock from yours, without internet.
- A swap file of 500 MB, made on the first start, for when the RAM is full. It
  is smaller or left out when the stick or card has too little space.

**Better**

- NoirGuard's service needs about 10 MB of RAM with its lists loaded, where it
  took over 100 MB.
- The login prompt says Pinkbuntu.

**Fixed**

- On some starts the kernel kept about 650 MB of RAM to itself, for a server
  feature. With 1 GB that was slow at best, and sometimes the system did not
  start at all. That feature is now off. 0.2 and 0.3 have this problem.
- NoirGuard could not download its site and address lists when their one server
  was down. It now tries three.

## 0.3: PinxTerm (30 December 2026)

**New**

- PinxTerm, our own small terminal, replaces xterm. It needs less than half of
  xterm's own memory and prints long output faster. Ctrl+Shift+C and V copy and
  paste, Shift+Page Up looks back.

**Better**

- The first start asks for your city or country in plain words, in any
  spelling of upper and lower case. `sudo pinkbuntu-timezone` changes it later.
- `apt` reaches the whole Ubuntu archive: main, universe, restricted and
  multiverse, with updates, security and backports. `add-apt-repository` works
  too.

**Fixed**

- Clicking a window now always switches to it, also after another program took
  the keyboard for itself.
- Programs that start slowly no longer pull the keyboard away from the window
  you are in.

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
