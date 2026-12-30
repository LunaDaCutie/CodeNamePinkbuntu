# Build output goes in $(B); keep it on the Linux disk under WSL for speed.
B ?= build
PKGS = x11 xext xrandr cairo cairo-xlib pangocairo
CFLAGS ?= -O2 -g
CFLAGS += -std=c11 -Wall -Wextra -Isrc \
	$(shell pkg-config --cflags $(PKGS))
LDLIBS = $(shell pkg-config --libs $(PKGS)) -lm
OBJ = $(B)/plume.o $(B)/draw.o $(B)/menu.o

$(B)/plume: $(OBJ)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(B)/%.o: src/%.c src/draw.h src/menu.h
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -f $(OBJ) $(B)/plume

.PHONY: clean
