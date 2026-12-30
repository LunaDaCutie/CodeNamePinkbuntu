# make           the desktop (X11) and its terminal
# make wayland   the optional Wayland mode
# Build output goes in $(B); keep it on the Linux disk under WSL for speed.
B ?= build
CFLAGS ?= -O2 -g
WARN = -std=c11 -Wall -Wextra -Isrc -I$(B)
XPKGS = x11 xext xrandr cairo cairo-xlib pangocairo
WPKGS = wlroots-0.19 wayland-server xkbcommon cairo pangocairo libdrm xcb \
	xcb-ewmh xcb-icccm
PKG = $(shell pkg-config $(1))
SCANNER ?= wayland-scanner
XDG = $(B)/xdg-shell-protocol.h
HDR = $(wildcard src/*.h)

all: $(B)/pinx $(B)/pinxterm

$(B)/pinx: src/pinx.c src/paint-x11.c src/draw.c src/panel.c src/menu.c \
		$(HDR)
	@mkdir -p $(B)
	$(CC) $(CFLAGS) $(WARN) $(call PKG,--cflags $(XPKGS)) $(LDFLAGS) -o $@ \
		$(filter %.c,$^) $(call PKG,--libs $(XPKGS)) -lm

$(B)/pinxterm: src/pinxterm.c
	@mkdir -p $(B)
	$(CC) $(CFLAGS) $(WARN) $(call PKG,--cflags x11 xft) $(LDFLAGS) -o $@ $< \
		$(call PKG,--libs x11 xft fontconfig) -lutil

wayland: $(B)/pinx-wayland
$(B)/pinx-wayland: src/pinx-wayland.c src/paint-wayland.c src/draw.c \
		src/panel.c src/menu.c $(HDR) $(XDG)
	$(CC) $(CFLAGS) $(WARN) -DWLR_USE_UNSTABLE \
		$(call PKG,--cflags $(WPKGS)) $(LDFLAGS) -o $@ \
		$(filter %.c,$^) $(call PKG,--libs $(WPKGS)) -lm

$(XDG):
	@mkdir -p $(B)
	$(SCANNER) server-header $(call PKG,--variable=pkgdatadir \
		wayland-protocols)/stable/xdg-shell/xdg-shell.xml $@

clean:
	rm -f $(B)/pinx $(B)/pinxterm $(B)/pinx-wayland $(XDG)

.PHONY: all clean wayland
