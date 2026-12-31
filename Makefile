# make           the desktop (X11) and its terminal
# make wayland   the optional Wayland mode
# Build output goes in $(B); keep it on the Linux disk under WSL for speed.
B ?= build
CFLAGS ?= -O2 -g
WARN = -std=c11 -Wall -Wextra -Isrc -I$(B)
XPKGS = x11 xrandr xft fontconfig
WPKGS = wlroots-0.19 wayland-server xkbcommon cairo pangocairo libdrm xcb \
	xcb-ewmh xcb-icccm
PKG = $(shell pkg-config $(1))
SCANNER ?= wayland-scanner
XDG = $(B)/xdg-shell-protocol.h
HDR = $(wildcard src/*.h)

all: $(B)/pinx $(B)/pinxterm $(B)/pinx-wallpaper $(B)/pinx-setup $(B)/pinx-install

$(B)/pinx: src/pinx.c src/draw-x11.c src/fonts.c src/look.c src/panel.c \
		src/menu.c $(HDR)
	@mkdir -p $(B)
	$(CC) $(CFLAGS) $(WARN) $(call PKG,--cflags $(XPKGS)) $(LDFLAGS) -o $@ \
		$(filter %.c,$^) $(call PKG,--libs $(XPKGS))

$(B)/pinxterm: src/pinxterm.c src/fonts.c src/fonts.h
	@mkdir -p $(B)
	$(CC) $(CFLAGS) $(WARN) $(call PKG,--cflags x11 xft) $(LDFLAGS) -o $@ \
		$(filter %.c,$^) \
		$(call PKG,--libs x11 xft fontconfig) -lutil

$(B)/pinx-setup $(B)/pinx-install: $(B)/pinx-%: src/%.c src/draw-x11.c src/fonts.c src/look.c $(HDR)
	@mkdir -p $(B)
	$(CC) $(CFLAGS) $(WARN) $(call PKG,--cflags $(XPKGS)) $(LDFLAGS) -o $@ \
		$(filter %.c,$^) $(call PKG,--libs $(XPKGS))

$(B)/pinx-wallpaper: src/wallpaper.c src/draw.h
	@mkdir -p $(B)
	$(CC) $(CFLAGS) $(WARN) $(call PKG,--cflags cairo-xlib) $(LDFLAGS) \
		-o $@ $< $(call PKG,--libs x11 cairo cairo-xlib)

wayland: $(B)/pinx-wayland
$(B)/pinx-wayland: src/pinx-wayland.c src/paint-wayland.c \
		src/draw-cairo.c src/look.c src/panel.c src/menu.c $(HDR) $(XDG)
	$(CC) $(CFLAGS) $(WARN) -DWLR_USE_UNSTABLE \
		$(call PKG,--cflags $(WPKGS)) $(LDFLAGS) -o $@ \
		$(filter %.c,$^) $(call PKG,--libs $(WPKGS)) -lm

$(XDG):
	@mkdir -p $(B)
	$(SCANNER) server-header $(call PKG,--variable=pkgdatadir \
		wayland-protocols)/stable/xdg-shell/xdg-shell.xml $@

clean:
	rm -f $(B)/pinx $(B)/pinxterm $(B)/pinx-wallpaper \
		$(B)/pinx-setup $(B)/pinx-install $(B)/pinx-wayland $(XDG)

.PHONY: all clean wayland
