# Build output goes in $(B); keep it on the Linux disk under WSL for speed.
B ?= build
PKGS = wlroots-0.19 wayland-server xkbcommon cairo pangocairo libdrm xcb xcb-ewmh xcb-icccm
CFLAGS ?= -O2 -g
CFLAGS += -std=c11 -Wall -Wextra -DWLR_USE_UNSTABLE -Isrc -I$(B) \
	$(shell pkg-config --cflags $(PKGS))
LDLIBS = $(shell pkg-config --libs $(PKGS)) -lm
SCANNER ?= wayland-scanner
PROTO ?= $(shell pkg-config --variable=pkgdatadir wayland-protocols)
OBJ = $(B)/plume.o $(B)/draw.o $(B)/menu.o

$(B)/plume: $(OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(B)/%.o: src/%.c src/draw.h src/menu.h $(B)/xdg-shell-protocol.h
	$(CC) $(CFLAGS) -c -o $@ $<

$(B)/xdg-shell-protocol.h:
	@mkdir -p $(B)
	$(SCANNER) server-header $(PROTO)/stable/xdg-shell/xdg-shell.xml $@

clean:
	rm -f $(OBJ) $(B)/plume $(B)/xdg-shell-protocol.h

.PHONY: clean
