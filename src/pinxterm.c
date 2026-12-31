/*
 * PinxTerm: a small terminal for slow PCs.
 *   pinxterm [-T title] [[-e] program arguments...]
 *
 * It understands what xterm-256color programs send. Output is read in big
 * pieces and drawn at most about 30 times a second, and the keyboard and mouse
 * are looked at between the pieces, so a flood of text cannot lock it up.
 */
#define _GNU_SOURCE
#include <X11/Xatom.h>
#include <X11/Xft/Xft.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#include <X11/keysym.h>
#include <errno.h>
#include <fcntl.h>
#include <locale.h>
#include <poll.h>
#include <pty.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <wchar.h>

#include "fonts.h"

#define FONT "Ubuntu Sans Mono:size=11"
#define PAD 6
#define BAR 12 /* the scroll bar, at the right */
#define HISTORY 2000
#define FRAME_MS 33
#define MAX_COLS 1000
#define MAX_ROWS 500

enum { BOLD = 1, DIM = 2, UNDER = 4, REVERSE = 8, HIDDEN = 16, STRIKE = 32,
	WIDE = 64, TAIL = 128 }; /* TAIL: right half of a wide character */

/* Colors: 0 is the default, 1-256 the palette, the rest 0x1rrggbb. */
#define RGB 0x1000000u

static const uint32_t base[16] = {
	0x1a0a12, 0xff5555, 0x8fe3b0, 0xffc777, 0xc39bff, 0xff4f9a, 0xf4a9c4,
	0xffd6e6, 0x8a5a70, 0xff7b7b, 0xb4f5cc, 0xffdd9e, 0xd9c2ff, 0xff7fb5,
	0xffc4dc, 0xffffff,
};
#define COL_BG 0x000000
#define COL_FG 0xff8fc0
#define COL_CURSOR 0xff4f9a
#define COL_MARK 0xd4537e
#define COL_TROUGH 0x1c0d14
#define COL_THUMB 0x8c3558

struct cell {
	uint32_t ch, fg, bg;
	uint8_t at;
};

struct line {
	struct cell *c;
	int n;
	bool wrap; /* goes on in the next line */
	bool dirty;
};

struct cursor {
	int x, y;
	bool wrapnext, origin;
	struct cell pen; /* colors and style for new text */
	int set, graphics[2]; /* line drawing character sets */
};

static struct {
	/* the screen */
	int cols, rows, top, bot;
	struct line *page, *other; /* shown; the one swapped out */
	bool alt;
	struct cursor cur, saved[2];
	bool *tabs;
	bool wrap, insert, newline, app_cursor, hidden, paste_marks, focus_report;
	int mouse; /* 0, 1000, 1002 or 1003 */
	bool mouse_sgr;
	uint32_t last;
	/* lines that scrolled away; hist[(first + i) % HISTORY] */
	struct line hist[HISTORY];
	int first, nhist, view;
	long pushed; /* lines that ever went there, to number the lines */

	/* the parser */
	enum { GROUND, ESC, CSI, STRING, STRING_ESC, CHARSET, SKIP } state;
	int par[32], npar;
	char prefix, inter;
	char str[512];
	int nstr, charset;
	uint32_t uni;
	int more;

	/* the window */
	Display *d;
	Window win;
	Pixmap pic;
	int scr, w, h, cw, ch, ascent;
	GC gc;
	XftDraw *draw;
	struct fonts fonts;
	XIM im;
	XIC ic;
	bool focused, dirty, urgent;
	int cx, cy; /* where the cursor was drawn */
	int bar_y, bar_h; /* the scroll bar's handle, as drawn */
	bool sliding;
	int grip; /* where on the handle the mouse holds it */
	const char *title;

	/* marked text, in line numbers */
	bool marked, marking;
	int unit; /* 1 letters, 2 words, 3 lines */
	long ay, by;
	int ax, bx;
	Time click;
	int clicks, clickx, clicky, held, mx, my;
	char *text;
	bool incr;

	/* the program inside */
	int fd;
	pid_t pid;
	char *out;
	size_t nout, cap;
} T;

enum { DELETE, PING, PROTOCOLS, NAME, UTF8, CLIP, TARGETS, INCR, BUFFER, PID,
	TEXT8, NATOMS };
static Atom A[NATOMS];

static void *need(void *p) {
	if (!p) {
		fputs("pinxterm: out of memory\n", stderr);
		exit(1);
	}
	return p;
}

static int64_t now_ms(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

static int limit(int v, int lo, int hi) {
	return v < lo ? lo : v > hi ? hi : v;
}

/* ---- sending to the program ---- */

static void flush_out(void) {
	while (T.nout) {
		ssize_t n = write(T.fd, T.out, T.nout);
		if (n <= 0) {
			return; /* full: poll says when there is room */
		}
		T.nout -= (size_t)n;
		memmove(T.out, T.out + n, T.nout);
	}
}

static void send_bytes(const char *s, size_t n) {
	if (T.nout + n > 64u << 20) {
		return; /* the program has stopped reading */
	}
	if (T.nout + n > T.cap) {
		T.cap = (T.nout + n) * 2;
		T.out = need(realloc(T.out, T.cap));
	}
	memcpy(T.out + T.nout, s, n);
	T.nout += n;
	flush_out();
}

static void sendf(const char *fmt, ...) {
	char b[128];
	va_list v;
	va_start(v, fmt);
	int n = vsnprintf(b, sizeof(b), fmt, v);
	va_end(v);
	send_bytes(b, (size_t)limit(n, 0, sizeof(b) - 1));
}

/* ---- the screen ---- */

static struct cell blank(void) {
	return (struct cell){ ' ', 0, T.cur.pen.bg, 0 };
}

static void unmark(void) {
	if (T.marked) {
		T.marked = false;
		for (int y = 0; y < T.rows; y++) {
			T.page[y].dirty = true;
		}
		T.dirty = true;
	}
}

/* Text under the mark changed, so the mark no longer fits. */
static void touch(int y) {
	T.page[y].dirty = T.dirty = true;
	if (T.marked) {
		long n = T.pushed + y;
		if (n >= (T.ay < T.by ? T.ay : T.by) &&
				n <= (T.ay > T.by ? T.ay : T.by)) {
			unmark();
		}
	}
}

static void erase(int y, int from, int to) {
	struct cell *c = T.page[y].c, b = blank();
	from = limit(from, 0, T.cols);
	to = limit(to, 0, T.cols);
	if (from >= to) {
		return;
	}
	if (from > 0 && (c[from].at & TAIL)) {
		c[from - 1].ch = ' ';
		c[from - 1].at = 0;
	}
	if (to < T.cols && (c[to].at & TAIL)) {
		c[to].ch = ' ';
		c[to].at = 0;
	}
	for (int x = from; x < to; x++) {
		c[x] = b;
	}
	if (to == T.cols) {
		T.page[y].wrap = false;
	}
	touch(y);
}

static void remember(struct line *l) {
	struct line *h;
	if (T.nhist < HISTORY) {
		h = &T.hist[(T.first + T.nhist++) % HISTORY];
	} else {
		h = &T.hist[T.first];
		T.first = (T.first + 1) % HISTORY;
		free(h->c);
	}
	int n = T.cols;
	while (n && l->c[n - 1].ch == ' ' && !l->c[n - 1].bg && !l->c[n - 1].at) {
		n--;
	}
	h->n = n;
	h->wrap = l->wrap;
	h->c = n ? need(malloc((size_t)n * sizeof(struct cell))) : NULL;
	if (n) {
		memcpy(h->c, l->c, (size_t)n * sizeof(struct cell));
	}
	T.pushed++;
	if (T.view) {
		T.view = limit(T.view + 1, 0, T.nhist);
	}
}

static void forget(void) {
	for (int i = 0; i < T.nhist; i++) {
		free(T.hist[(T.first + i) % HISTORY].c);
	}
	T.first = T.nhist = T.view = 0;
	unmark();
}

/* Moves the lines top..bot up (n > 0) or down, with blank ones coming in. */
static void scroll(int top, int bot, int n) {
	int size = bot - top + 1;
	bool keep = n > 0 && top == 0 && !T.alt;
	bool up = n > 0;
	n = limit(abs(n), 0, size);
	if (!n) {
		return;
	}
	if (!keep) {
		unmark();
	}
	while (n--) {
		struct line l;
		if (up) {
			l = T.page[top];
			if (keep) {
				remember(&l);
			}
			memmove(T.page + top, T.page + top + 1,
				(size_t)(size - 1) * sizeof(l));
			T.page[bot] = l;
			erase(bot, 0, T.cols);
		} else {
			l = T.page[bot];
			memmove(T.page + top + 1, T.page + top,
				(size_t)(size - 1) * sizeof(l));
			T.page[top] = l;
			erase(top, 0, T.cols);
		}
	}
	for (int y = top; y <= bot; y++) {
		T.page[y].dirty = true;
	}
	T.dirty = true;
}

static void go(int x, int y) {
	int lo = T.cur.origin ? T.top : 0, hi = T.cur.origin ? T.bot : T.rows - 1;
	T.cur.x = limit(x, 0, T.cols - 1);
	T.cur.y = limit(y, lo, hi);
	T.cur.wrapnext = false;
	T.dirty = true;
}

static void down(void) {
	if (T.cur.y == T.bot) {
		scroll(T.top, T.bot, 1);
	} else if (T.cur.y < T.rows - 1) {
		T.cur.y++;
	}
	T.dirty = true;
}

static void up(void) {
	if (T.cur.y == T.top) {
		scroll(T.top, T.bot, -1);
	} else if (T.cur.y > 0) {
		T.cur.y--;
	}
	T.dirty = true;
}

static void shift_cells(int n) { /* n > 0 makes room, n < 0 closes a gap */
	struct cell *c = T.page[T.cur.y].c;
	int x = T.cur.x, rest = T.cols - x, k = limit(abs(n), 0, rest);
	if (n > 0) {
		memmove(c + x + k, c + x, (size_t)(rest - k) * sizeof(*c));
		erase(T.cur.y, x, x + k);
	} else {
		memmove(c + x, c + x + k, (size_t)(rest - k) * sizeof(*c));
		erase(T.cur.y, T.cols - k, T.cols);
	}
	/* no half of a wide character may be left alone */
	for (int i = 0; i < T.cols; i++) {
		bool tail = i + 1 < T.cols && (c[i + 1].at & TAIL);
		if (((c[i].at & WIDE) && !tail) ||
				((c[i].at & TAIL) && (i == 0 || !(c[i - 1].at & WIDE)))) {
			c[i].ch = ' ';
			c[i].at = 0;
		}
	}
	touch(T.cur.y);
}

static void put(uint32_t u) {
	/* the line drawing set, from ` to ~ */
	static const uint16_t lines[] = {
		0x25c6, 0x2592, 0x2409, 0x240c, 0x240d, 0x240a, 0xb0, 0xb1, 0x2424,
		0x240b, 0x2518, 0x2510, 0x250c, 0x2514, 0x253c, 0x23ba, 0x23bb, 0x2500,
		0x23bc, 0x23bd, 0x251c, 0x2524, 0x2534, 0x252c, 0x2502, 0x2264, 0x2265,
		0x3c0, 0x2260, 0xa3, 0xb7,
	};
	struct cursor *k = &T.cur;
	if (k->graphics[k->set] && u >= 0x60 && u <= 0x7e) {
		u = lines[u - 0x60];
	}
	int w = u < 0x300 ? 1 : wcwidth((wchar_t)u);
	if (w < 0) {
		w = 1;
	}
	if (w == 0 || w > T.cols) {
		return; /* accents that belong on the letter before are left out */
	}
	if (T.wrap && (k->wrapnext || k->x + w > T.cols)) {
		T.page[k->y].wrap = true;
		k->x = 0;
		down();
		k->wrapnext = false;
	}
	k->x = limit(k->x, 0, T.cols - w);
	if (T.insert) {
		shift_cells(w);
	}
	struct cell *c = T.page[k->y].c + k->x;
	if ((c[0].at & TAIL) && k->x > 0) {
		c[-1].ch = ' ';
		c[-1].at = 0;
	}
	if ((c[w - 1].at & WIDE) && k->x + w < T.cols) {
		c[w].ch = ' ';
		c[w].at = 0;
	}
	c[0] = k->pen;
	c[0].ch = u;
	if (w == 2) {
		c[0].at |= WIDE;
		c[1] = k->pen;
		c[1].ch = ' ';
		c[1].at |= TAIL;
	}
	touch(k->y);
	T.last = u;
	k->x += w;
	if (k->x >= T.cols) {
		k->x = T.cols - 1;
		k->wrapnext = true;
	}
}

static struct line *new_page(int cols, int rows) {
	struct line *p = need(calloc((size_t)rows, sizeof(*p)));
	for (int y = 0; y < rows; y++) {
		p[y].c = need(malloc((size_t)cols * sizeof(struct cell)));
		for (int x = 0; x < cols; x++) {
			p[y].c[x] = (struct cell){ ' ', 0, 0, 0 };
		}
		p[y].n = cols;
		p[y].dirty = true;
	}
	return p;
}

static void free_page(struct line *p, int rows) {
	for (int y = 0; p && y < rows; y++) {
		free(p[y].c);
	}
	free(p);
}

static void copy_line(struct line *to, const struct line *from, int cols) {
	int n = from->n < cols ? from->n : cols;
	if (n > 0) {
		memcpy(to->c, from->c, (size_t)n * sizeof(struct cell));
		if (to->c[n - 1].at & WIDE) {
			to->c[n - 1].ch = ' ';
			to->c[n - 1].at = 0;
		}
	}
	to->wrap = from->wrap && from->n <= cols;
}

static void set_alt(bool on) {
	if (on == T.alt) {
		return;
	}
	struct line *p = T.page;
	T.page = T.other;
	T.other = p;
	T.alt = on;
	T.view = 0;
	T.marked = false;
	for (int y = 0; y < T.rows; y++) {
		T.page[y].dirty = true;
	}
	T.dirty = true;
}

static void resize(int cols, int rows) {
	cols = limit(cols, 1, MAX_COLS);
	rows = limit(rows, 1, MAX_ROWS);
	if (cols == T.cols && rows == T.rows) {
		return;
	}
	bool alt = T.alt;
	struct cursor *k = alt ? &T.saved[0] : &T.cur; /* the main screen's */
	unmark();
	if (T.page) {
		set_alt(false);
		/* lines that no longer fit go up into the history */
		int over = limit(k->y - rows + 1, 0, T.rows);
		int back = rows > T.rows ? limit(rows - T.rows, 0, T.nhist) : 0;
		struct line *p = new_page(cols, rows);
		for (int y = 0; y < over; y++) {
			remember(&T.page[y]);
		}
		for (int y = back - 1; y >= 0; y--) { /* and come back from there */
			struct line *h = &T.hist[(T.first + --T.nhist) % HISTORY];
			copy_line(&p[y], h, cols);
			free(h->c);
			T.pushed--;
		}
		for (int y = over; y < T.rows && y - over + back < rows; y++) {
			copy_line(&p[y - over + back], &T.page[y], cols);
		}
		k->y += back - over;
		free_page(T.page, T.rows);
		T.page = p;
		p = new_page(cols, rows);
		for (int y = 0; y < rows && y < T.rows; y++) {
			copy_line(&p[y], &T.other[y], cols);
		}
		free_page(T.other, T.rows);
		T.other = p;
	} else {
		T.page = new_page(cols, rows);
		T.other = new_page(cols, rows);
	}
	T.tabs = need(realloc(T.tabs, (size_t)cols * sizeof(bool)));
	for (int x = 0; x < cols; x++) {
		T.tabs[x] = x % 8 == 0;
	}
	T.cols = cols;
	T.rows = rows;
	T.top = 0;
	T.bot = rows - 1;
	T.view = 0;
	struct cursor *all[] = { &T.cur, &T.saved[0], &T.saved[1] };
	for (int i = 0; i < 3; i++) {
		all[i]->x = limit(all[i]->x, 0, cols - 1);
		all[i]->y = limit(all[i]->y, 0, rows - 1);
		all[i]->wrapnext = false;
	}
	set_alt(alt);
	T.dirty = true;
	struct winsize z = { (unsigned short)rows, (unsigned short)cols,
		(unsigned short)(cols * T.cw), (unsigned short)(rows * T.ch) };
	if (T.pid) {
		ioctl(T.fd, TIOCSWINSZ, &z);
	}
}

static void reset(void) {
	set_alt(false);
	memset(&T.cur, 0, sizeof(T.cur));
	memset(T.saved, 0, sizeof(T.saved));
	T.wrap = true;
	T.insert = T.newline = T.app_cursor = T.hidden = false;
	T.paste_marks = T.focus_report = T.mouse_sgr = false;
	T.mouse = 0;
	T.top = 0;
	T.bot = T.rows - 1;
	for (int x = 0; x < T.cols; x++) {
		T.tabs[x] = x % 8 == 0;
	}
	for (int y = 0; y < T.rows; y++) {
		erase(y, 0, T.cols);
	}
}

/* ---- control codes ---- */

static void set_title(const char *s) {
	XStoreName(T.d, T.win, s);
	XChangeProperty(T.d, T.win, A[NAME], A[UTF8], 8, PropModeReplace,
		(const unsigned char *)s, (int)strlen(s));
}

static void set_mode(int m, bool on) {
	if (T.prefix != '?') {
		if (m == 4) {
			T.insert = on;
		} else if (m == 20) {
			T.newline = on;
		}
		return;
	}
	switch (m) {
	case 1: T.app_cursor = on; break;
	case 6: T.cur.origin = on; go(0, on ? T.top : 0); break;
	case 7: T.wrap = on; break;
	case 25: T.hidden = !on; T.dirty = true; break;
	case 1000: case 1002: case 1003: T.mouse = on ? m : 0; break;
	case 1004: T.focus_report = on; break;
	case 1006: T.mouse_sgr = on; break;
	case 2004: T.paste_marks = on; break;
	case 47: case 1047: case 1048: case 1049:
		if (on && m >= 1048) {
			T.saved[0] = T.cur;
		}
		if (m != 1048 && on != T.alt) {
			set_alt(on);
			for (int y = 0; on && y < T.rows; y++) {
				erase(y, 0, T.cols);
			}
		}
		if (!on && m >= 1048) {
			T.cur = T.saved[0];
		}
		T.dirty = true;
		break;
	default: break;
	}
}

static void set_style(void) {
	struct cell *p = &T.cur.pen;
	for (int i = 0; i < T.npar; i++) {
		int v = T.par[i];
		if (v == 0) {
			*p = (struct cell){ 0 };
		} else if (v == 1) {
			p->at |= BOLD;
		} else if (v == 2) {
			p->at |= DIM;
		} else if (v == 4) {
			p->at |= UNDER;
		} else if (v == 7) {
			p->at |= REVERSE;
		} else if (v == 8) {
			p->at |= HIDDEN;
		} else if (v == 9) {
			p->at |= STRIKE;
		} else if (v == 22) {
			p->at &= (uint8_t)~(BOLD | DIM);
		} else if (v == 24) {
			p->at &= (uint8_t)~UNDER;
		} else if (v == 27) {
			p->at &= (uint8_t)~REVERSE;
		} else if (v == 28) {
			p->at &= (uint8_t)~HIDDEN;
		} else if (v == 29) {
			p->at &= (uint8_t)~STRIKE;
		} else if (v >= 30 && v <= 37) {
			p->fg = (uint32_t)v - 29;
		} else if (v >= 40 && v <= 47) {
			p->bg = (uint32_t)v - 39;
		} else if (v >= 90 && v <= 97) {
			p->fg = (uint32_t)v - 81;
		} else if (v >= 100 && v <= 107) {
			p->bg = (uint32_t)v - 91;
		} else if (v == 39) {
			p->fg = 0;
		} else if (v == 49) {
			p->bg = 0;
		} else if (v == 38 || v == 48) {
			uint32_t *to = v == 38 ? &p->fg : &p->bg;
			if (i + 2 < T.npar && T.par[i + 1] == 5) {
				*to = (uint32_t)limit(T.par[i + 2], 0, 255) + 1;
				i += 2;
			} else if (i + 4 < T.npar && T.par[i + 1] == 2) {
				*to = RGB | (uint32_t)limit(T.par[i + 2], 0, 255) << 16 |
					(uint32_t)limit(T.par[i + 3], 0, 255) << 8 |
					(uint32_t)limit(T.par[i + 4], 0, 255);
				i += 4;
			} else {
				return;
			}
		}
	}
}

static void csi(char f) {
	int p = T.par[0], n = p ? p : 1, q = T.npar > 1 ? T.par[1] : 0;
	int x = T.cur.x, y = T.cur.y;
	int off = T.cur.origin ? T.top : 0;
	n = limit(n, 1, 100000);
	if (T.inter) {
		if (T.inter == '!' && f == 'p') { /* soft reset */
			T.cur.pen = (struct cell){ 0 };
			T.cur.origin = T.insert = T.hidden = T.app_cursor = false;
			T.cur.set = T.cur.graphics[0] = T.cur.graphics[1] = 0;
			T.wrap = true;
			T.top = 0;
			T.bot = T.rows - 1;
		}
		return;
	}
	if (T.prefix && !strchr("hlcnJK", f)) {
		return;
	}
	if (strchr("@PXJK", f)) {
		T.cur.wrapnext = false;
	}
	switch (f) {
	case '@': shift_cells(n); break;
	case 'P': shift_cells(-n); break;
	case 'A': go(x, y >= T.top ? limit(y - n, T.top, y) : y - n); break;
	case 'B': case 'e':
		go(x, y <= T.bot ? limit(y + n, y, T.bot) : y + n); break;
	case 'C': case 'a': go(x + n, y); break;
	case 'D': go(x - n, y); break;
	case 'E': go(0, y <= T.bot ? limit(y + n, y, T.bot) : y + n); break;
	case 'F': go(0, y >= T.top ? limit(y - n, T.top, y) : y - n); break;
	case 'G': case '`': go(n - 1, y); break;
	case 'd': go(x, n - 1 + off); break;
	case 'H': case 'f': go((q ? q : 1) - 1, n - 1 + off); break;
	case 'I': case 'Z':
		n = limit(n, 1, T.cols);
		while (n--) {
			do {
				x += f == 'I' ? 1 : -1;
			} while (x > 0 && x < T.cols - 1 && !T.tabs[x]);
		}
		go(x, y);
		break;
	case 'J':
		if (p == 3) {
			if (!T.alt) {
				forget();
			}
			break;
		}
		if (p == 0) {
			erase(y, x, T.cols);
		} else if (p == 1) {
			erase(y, 0, x + 1);
		}
		for (int i = p == 0 ? y + 1 : 0; i < (p == 1 ? y : T.rows); i++) {
			erase(i, 0, T.cols);
		}
		break;
	case 'K': erase(y, p == 0 ? x : 0, p == 1 ? x + 1 : T.cols); break;
	case 'X': erase(y, x, x + limit(n, 1, T.cols)); break;
	case 'L': case 'M':
		if (y >= T.top && y <= T.bot) {
			/* only a full scroll goes to the history, not deleted lines */
			bool alt = T.alt;
			T.alt = true;
			scroll(y, T.bot, f == 'L' ? -n : n);
			T.alt = alt;
			T.cur.x = 0;
			T.cur.wrapnext = false;
		}
		break;
	case 'S': scroll(T.top, T.bot, n); break;
	case 'T':
		if (T.npar < 2) {
			scroll(T.top, T.bot, -n);
		}
		break;
	case 'b':
		for (n = limit(n, 1, T.cols * T.rows); T.last && n--;) {
			struct cursor *k = &T.cur;
			int g = k->graphics[k->set];
			k->graphics[k->set] = 0;
			put(T.last);
			k->graphics[k->set] = g;
		}
		break;
	case 'c':
		if (T.prefix == '>') {
			sendf("\033[>0;10;0c");
		} else if (!T.prefix) {
			sendf("\033[?62;22c");
		}
		break;
	case 'g':
		if (p == 0) {
			T.tabs[x] = false;
		} else if (p == 3) {
			memset(T.tabs, 0, (size_t)T.cols * sizeof(bool));
		}
		break;
	case 'h': case 'l':
		for (int i = 0; i < T.npar; i++) {
			set_mode(T.par[i], f == 'h');
		}
		break;
	case 'm': set_style(); break;
	case 'n':
		if (p == 5) {
			sendf("\033[0n");
		} else if (p == 6) {
			sendf("\033[%s%d;%dR", T.prefix == '?' ? "?" : "", y - off + 1,
				x + 1);
		}
		break;
	case 'r': {
		int bot = q ? limit(q, 1, T.rows) : T.rows;
		if (n < bot) {
			T.top = n - 1;
			T.bot = bot - 1;
			go(0, T.cur.origin ? T.top : 0);
		}
		break;
	}
	case 's': T.saved[T.alt] = T.cur; break;
	case 'u': T.cur = T.saved[T.alt]; T.dirty = true; break;
	case 't':
		if (p == 18) {
			sendf("\033[8;%d;%dt", T.rows, T.cols);
		}
		break;
	default: break;
	}
}

static void string_done(void) {
	T.str[T.nstr] = 0;
	if ((T.charset == ']') && (!strncmp(T.str, "0;", 2) ||
			!strncmp(T.str, "2;", 2))) {
		set_title(T.str + 2);
	}
}

static void escape(char c) {
	T.state = GROUND;
	switch (c) {
	case '[':
		T.state = CSI;
		memset(T.par, 0, sizeof(T.par));
		T.npar = 1;
		T.prefix = T.inter = 0;
		break;
	case ']': case 'P': case '^': case '_': case 'X':
		T.state = STRING;
		T.charset = c;
		T.nstr = 0;
		break;
	case '(': case ')': case '*': case '+':
		T.state = CHARSET;
		T.charset = c;
		break;
	case '#': case '%': case ' ': T.state = SKIP; break;
	case '7': T.saved[T.alt] = T.cur; break;
	case '8': T.cur = T.saved[T.alt]; T.dirty = true; break;
	case 'D': down(); break;
	case 'E': T.cur.x = 0; T.cur.wrapnext = false; down(); break;
	case 'M': up(); break;
	case 'H': T.tabs[T.cur.x] = true; break;
	case 'c': reset(); break;
	default: break;
	}
}

static void control(unsigned char c) {
	switch (c) {
	case '\a': T.urgent = !T.focused; break;
	case '\b': go(T.cur.x - (T.cur.x > 0), T.cur.y); break;
	case '\t':
		do {
			T.cur.x++;
		} while (T.cur.x < T.cols - 1 && !T.tabs[T.cur.x]);
		go(T.cur.x, T.cur.y);
		break;
	case '\n': case '\v': case '\f':
		if (T.newline) {
			T.cur.x = 0;
		}
		T.cur.wrapnext = false;
		down();
		break;
	case '\r': go(0, T.cur.y); break;
	case 14: T.cur.set = 1; break;
	case 15: T.cur.set = 0; break;
	default: break;
	}
}

static void feed(unsigned char c) {
	if (T.state == STRING || T.state == STRING_ESC) {
		if (T.state == STRING_ESC && c != '\\') {
			T.state = GROUND; /* cut off: this starts something new */
			escape((char)c);
		} else if (c == '\a' || T.state == STRING_ESC) {
			string_done();
			T.state = GROUND;
		} else if (c == 27) {
			T.state = STRING_ESC;
		} else if (c == 24 || c == 26) {
			T.state = GROUND;
		} else if (c >= 32 && T.nstr < (int)sizeof(T.str) - 1) {
			T.str[T.nstr++] = (char)c;
		}
		return;
	}
	if (c == 27) {
		T.state = ESC;
		T.more = 0;
		return;
	}
	if (c < 32 || c == 127) {
		if (c == 24 || c == 26) {
			T.state = GROUND;
		}
		T.more = 0;
		control(c);
		return;
	}
	switch (T.state) {
	case ESC:
		escape((char)c);
		return;
	case CHARSET:
		if (T.charset == '(' || T.charset == ')') {
			T.cur.graphics[T.charset == ')'] = c == '0';
		}
		T.state = GROUND;
		return;
	case SKIP:
		T.state = GROUND;
		return;
	case CSI:
		if (c >= '0' && c <= '9') {
			int *p = &T.par[T.npar - 1];
			*p = *p > 99999 ? *p : *p * 10 + c - '0';
		} else if (c == ';' || c == ':') {
			if (T.npar < 32) {
				T.npar++;
			}
		} else if (c >= '<' && c <= '?') {
			T.prefix = (char)c;
		} else if (c < 0x40) {
			T.inter = (char)c;
		} else {
			T.state = GROUND;
			csi((char)c);
		}
		return;
	default: break;
	}
	/* UTF-8 */
	if (c < 0x80) {
		T.more = 0;
		put(c);
	} else if (c >= 0xc2 && c < 0xf5) {
		T.more = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
		T.uni = c & (0x3fu >> T.more);
	} else if (c < 0xc0 && T.more) {
		T.uni = T.uni << 6 | (c & 0x3f);
		if (--T.more == 0) {
			bool bad = T.uni > 0x10ffff || (T.uni >= 0xd800 && T.uni < 0xe000);
			if (bad || T.uni >= 0xa0) {
				put(bad ? 0xfffd : T.uni);
			}
		}
	} else {
		T.more = 0;
		put(0xfffd);
	}
}

/* ---- drawing ---- */

static uint32_t rgb(uint32_t c, uint32_t def) {
	if (!c) {
		return def;
	}
	if (c & RGB) {
		return c & 0xffffff;
	}
	c--;
	if (c < 16) {
		return base[c];
	}
	if (c >= 232) {
		return (8 + 10 * (c - 232)) * 0x10101;
	}
	uint32_t v[3] = { (c - 16) / 36, (c - 16) / 6 % 6, (c - 16) % 6 }, r = 0;
	for (int i = 0; i < 3; i++) {
		r = r << 8 | (v[i] ? 55 + 40 * v[i] : 0);
	}
	return r;
}

static XftColor color(uint32_t c) {
	static struct { uint32_t c; XftColor x; bool used; } seen[64];
	unsigned i = (c * 2654435761u) >> 26;
	if (!seen[i].used || seen[i].c != c) {
		Visual *v = DefaultVisual(T.d, T.scr);
		Colormap m = DefaultColormap(T.d, T.scr);
		if (seen[i].used) {
			XftColorFree(T.d, v, m, &seen[i].x);
		}
		XRenderColor r = { (unsigned short)((c >> 16 & 255) * 257),
			(unsigned short)((c >> 8 & 255) * 257),
			(unsigned short)((c & 255) * 257), 0xffff };
		seen[i].used = XftColorAllocValue(T.d, v, m, &r, &seen[i].x);
		seen[i].c = c;
	}
	return seen[i].x;
}

static struct line *line_at(int y) { /* what row y shows now */
	return y < T.view ? &T.hist[(T.first + T.nhist - T.view + y) % HISTORY] :
		&T.page[y - T.view];
}

static bool in_mark(int x, long n) {
	if (!T.marked) {
		return false;
	}
	bool turn = T.ay > T.by || (T.ay == T.by && T.ax > T.bx);
	long y0 = turn ? T.by : T.ay, y1 = turn ? T.ay : T.by;
	int x0 = turn ? T.bx : T.ax, x1 = turn ? T.ax : T.bx;
	return (n > y0 || (n == y0 && x >= x0)) && (n < y1 || (n == y1 && x <= x1));
}

struct look {
	uint32_t fg, bg;
	uint8_t at;
};

static struct look look_of(const struct cell *c, int x, int y, long n) {
	uint32_t fc = c->fg;
	if ((c->at & BOLD) && fc >= 1 && fc <= 8) {
		fc += 8;
	}
	struct look k = { rgb(fc, COL_FG), rgb(c->bg, COL_BG),
		c->at & (BOLD | UNDER | STRIKE) };
	if (c->at & DIM) {
		k.fg = (k.fg >> 1 & 0x7f7f7f) + (k.bg >> 1 & 0x7f7f7f);
	}
	if (c->at & REVERSE) {
		uint32_t t = k.fg;
		k.fg = k.bg;
		k.bg = t;
	}
	if (c->at & HIDDEN) {
		k.fg = k.bg;
	}
	if (in_mark(x, n)) {
		k.bg = COL_MARK;
		k.fg = 0;
	}
	if (T.focused && x == T.cx && y == T.cy) {
		k.bg = COL_CURSOR;
		k.fg = 0;
	}
	return k;
}

static void draw_row(int y) {
	static const struct cell none = { ' ', 0, 0, 0 };
	struct line *l = line_at(y);
	long n = T.pushed - T.view + y;
	int py = PAD + y * T.ch;
	XftGlyphFontSpec g[256];
	for (int x = 0; x < T.cols;) {
		const struct cell *c = x < l->n ? &l->c[x] : &none;
		struct look k = look_of(c, x, y, n);
		int start = x, ng = 0;
		for (; x < T.cols && ng < 255; x++) {
			c = x < l->n ? &l->c[x] : &none;
			if (x > start && !(c->at & TAIL)) {
				struct look o = look_of(c, x, y, n);
				if (o.fg != k.fg || o.bg != k.bg || o.at != k.at) {
					break;
				}
			}
			if (c->ch != ' ' && !(c->at & TAIL)) {
				XftFont *f = fonts_for(&T.fonts, c->ch, k.at & BOLD);
				g[ng].font = f;
				g[ng].glyph = XftCharIndex(T.d, f, c->ch);
				g[ng].x = (short)(PAD + x * T.cw);
				g[ng++].y = (short)(py + T.ascent);
			}
		}
		XftColor fg = color(k.fg), bg = color(k.bg);
		XftDrawRect(T.draw, &bg, PAD + start * T.cw, py,
			(unsigned)((x - start) * T.cw), (unsigned)T.ch);
		if (ng) {
			XftDrawGlyphFontSpec(T.draw, &fg, g, ng);
		}
		if (k.at & (UNDER | STRIKE)) {
			XftDrawRect(T.draw, &fg, PAD + start * T.cw, py +
				(k.at & UNDER ? T.ascent + 2 : T.ascent * 2 / 3),
				(unsigned)((x - start) * T.cw), 1);
		}
	}
	if (!T.focused && y == T.cy && T.cx >= 0) {
		XSetForeground(T.d, T.gc, COL_CURSOR);
		XDrawRectangle(T.d, T.pic, T.gc, PAD + T.cx * T.cw, py,
			(unsigned)T.cw - 1, (unsigned)T.ch - 1);
	}
}

/* The handle shows which part of all lines is on the screen. */
static void draw_bar(void) {
	int h = 0, y = 0;
	if (T.nhist && !T.alt) {
		h = limit((int)((long)T.h * T.rows / (T.nhist + T.rows)), 24, T.h);
		y = (int)((long)(T.h - h) * (T.nhist - T.view) / T.nhist);
	}
	if (h == T.bar_h && y == T.bar_y) {
		return;
	}
	T.bar_h = h;
	T.bar_y = y;
	int x = T.w - BAR;
	XSetForeground(T.d, T.gc, h ? COL_TROUGH : COL_BG);
	XFillRectangle(T.d, T.pic, T.gc, x, 0, BAR, (unsigned)T.h);
	if (h) {
		XSetForeground(T.d, T.gc, T.sliding ? COL_CURSOR : COL_THUMB);
		XFillRectangle(T.d, T.pic, T.gc, x + 1, y + 1, BAR - 2, (unsigned)h - 2);
	}
	XCopyArea(T.d, T.pic, T.win, T.gc, x, 0, BAR, (unsigned)T.h, x, 0);
}

static void render(void) {
	draw_bar();
	int oy = T.cy, ox = T.cx;
	T.cy = T.cur.y + T.view;
	T.cx = T.hidden || T.cy >= T.rows ? -1 : T.cur.x;
	if (T.cx > 0 && (T.page[T.cur.y].c[T.cx].at & TAIL)) {
		T.cx--;
	}
	int from = -1;
	for (int y = 0; y <= T.rows; y++) {
		bool todo = false;
		if (y < T.rows) {
			struct line *l = line_at(y);
			todo = l->dirty || (y == oy && (oy != T.cy || ox != T.cx)) ||
				(y == T.cy && (oy != T.cy || ox != T.cx));
			l->dirty = false;
		}
		if (todo) {
			draw_row(y);
			from = from < 0 ? y : from;
		} else if (from >= 0) {
			XCopyArea(T.d, T.pic, T.win, T.gc, 0, PAD + from * T.ch,
				(unsigned)T.w, (unsigned)((y - from) * T.ch), 0,
				PAD + from * T.ch);
			from = -1;
		}
	}
	T.dirty = false;
}

static void all_dirty(void) {
	for (int y = 0; y < T.rows; y++) {
		line_at(y)->dirty = true;
		T.page[y].dirty = true;
	}
	T.dirty = true;
}

static void new_picture(void) {
	if (T.pic) {
		XFreePixmap(T.d, T.pic);
	}
	T.pic = XCreatePixmap(T.d, T.win, (unsigned)T.w, (unsigned)T.h,
		(unsigned)DefaultDepth(T.d, T.scr));
	XSetForeground(T.d, T.gc, COL_BG);
	XFillRectangle(T.d, T.pic, T.gc, 0, 0, (unsigned)T.w, (unsigned)T.h);
	if (T.draw) {
		XftDrawChange(T.draw, T.pic);
	} else {
		T.draw = need(XftDrawCreate(T.d, T.pic, DefaultVisual(T.d, T.scr),
			DefaultColormap(T.d, T.scr)));
	}
	XClearWindow(T.d, T.win);
	T.bar_h = -1;
	all_dirty();
}

static void look_back(int lines) {
	int v = limit(T.view + lines, 0, T.alt ? 0 : T.nhist);
	if (v != T.view) {
		T.view = v;
		all_dirty();
	}
}

/* ---- marking, copying and pasting ---- */

static int utf8(uint32_t u, char *o) {
	if (u < 0x80) {
		o[0] = (char)u;
		return 1;
	}
	int n = u < 0x800 ? 2 : u < 0x10000 ? 3 : 4;
	for (int i = n - 1; i > 0; i--, u >>= 6) {
		o[i] = (char)(0x80 | (u & 0x3f));
	}
	o[0] = (char)((0xf00 >> n & 0xff) | u);
	return n;
}

static struct line *line_no(long n) {
	long y = n - T.pushed;
	if (y >= 0) {
		return y < T.rows ? &T.page[y] : NULL;
	}
	return -y <= T.nhist ? &T.hist[(T.first + T.nhist + y) % HISTORY] : NULL;
}

static char *marked_text(void) {
	long y0 = T.ay < T.by ? T.ay : T.by, y1 = T.ay < T.by ? T.by : T.ay;
	char *s = need(malloc((size_t)(y1 - y0 + 1) * ((size_t)T.cols * 4 + 1) + 1));
	size_t n = 0;
	for (long y = y0; y <= y1; y++) {
		struct line *l = line_no(y);
		if (!l) {
			continue;
		}
		size_t end = n;
		bool whole = in_mark(T.cols - 1, y);
		for (int x = 0; x < T.cols && x < l->n; x++) {
			if (in_mark(x, y) && !(l->c[x].at & TAIL)) {
				n += (size_t)utf8(l->c[x].ch, s + n);
				if (l->c[x].ch != ' ' || l->wrap || !whole) {
					end = n;
				}
			}
		}
		n = end;
		if (y < y1 && !l->wrap) {
			s[n++] = '\n';
		}
	}
	s[n] = 0;
	return s;
}

static bool word(long y, int x) {
	struct line *l = line_no(y);
	uint32_t c = l && x < l->n ? l->c[x].ch : ' ';
	return c > 0x7f || (c > ' ' && !strchr("\"'`()[]{}<>|;,&", (int)c));
}

static void stretch(void) { /* grow the mark to whole words or lines */
	bool turn = T.ay > T.by || (T.ay == T.by && T.ax > T.bx);
	int *x0 = turn ? &T.bx : &T.ax, *x1 = turn ? &T.ax : &T.bx;
	long y0 = turn ? T.by : T.ay, y1 = turn ? T.ay : T.by;
	if (T.unit == 3) {
		*x0 = 0;
		*x1 = T.cols - 1;
	} else if (T.unit == 2) {
		while (*x0 > 0 && word(y0, *x0) && word(y0, *x0 - 1)) {
			--*x0;
		}
		while (*x1 < T.cols - 1 && word(y1, *x1) && word(y1, *x1 + 1)) {
			++*x1;
		}
	}
}

static void cell_at(int px, int py, int *x, int *y) {
	*x = limit((px - PAD) / T.cw, 0, T.cols - 1);
	*y = limit((py - PAD) / T.ch, 0, T.rows - 1);
}

static void own(Time t) {
	free(T.text);
	T.text = marked_text();
	XSetSelectionOwner(T.d, XA_PRIMARY, T.win, t);
	XSetSelectionOwner(T.d, A[CLIP], T.win, t);
}

static void ask_paste(Atom from, Time t) {
	XConvertSelection(T.d, from, A[UTF8], A[BUFFER], T.win, t);
}

static void on_selection_request(XSelectionRequestEvent *r) {
	XEvent e = { .xselection = { .type = SelectionNotify,
		.requestor = r->requestor, .selection = r->selection,
		.target = r->target, .time = r->time, .property = None } };
	Atom p = r->property ? r->property : r->target;
	if (r->target == A[TARGETS]) {
		Atom all[] = { A[TARGETS], A[UTF8], A[TEXT8], XA_STRING };
		XChangeProperty(T.d, r->requestor, p, XA_ATOM, 32, PropModeReplace,
			(unsigned char *)all, 4);
		e.xselection.property = p;
	} else if (T.text && (r->target == A[UTF8] || r->target == A[TEXT8] ||
			r->target == XA_STRING)) {
		XChangeProperty(T.d, r->requestor, p, r->target, 8, PropModeReplace,
			(unsigned char *)T.text, (int)strlen(T.text));
		e.xselection.property = p;
	}
	XSendEvent(T.d, r->requestor, False, 0, &e);
}

/* Reads what another program put there; big texts come in pieces. */
static void take_paste(void) {
	Atom type;
	int fmt;
	unsigned long n = 0, rest = 0;
	unsigned char *s = NULL;
	if (XGetWindowProperty(T.d, T.win, A[BUFFER], 0, 16 << 20, True,
			AnyPropertyType, &type, &fmt, &n, &rest, &s) != Success) {
		return;
	}
	if (type == A[INCR]) {
		T.incr = true;
		if (T.paste_marks) {
			sendf("\033[200~");
		}
	} else if (s && fmt == 8) {
		if (T.paste_marks && !T.incr) {
			sendf("\033[200~");
		}
		for (unsigned long i = 0; i < n; i++) {
			/* pasted text must not be able to act as control codes */
			s[i] = s[i] == '\n' ? '\r' : s[i];
			if ((s[i] < 32 && s[i] != '\r' && s[i] != '\t') || s[i] == 127) {
				s[i] = ' ';
			}
		}
		send_bytes((char *)s, n);
		if (T.paste_marks && (!T.incr || !n)) {
			sendf("\033[201~");
		}
		T.incr = T.incr && n;
	} else if (T.incr) {
		T.incr = false;
		if (T.paste_marks) {
			sendf("\033[201~");
		}
	}
	if (s) {
		XFree(s);
	}
}

/* ---- keyboard and mouse ---- */

static void on_key(XKeyEvent *e) {
	char b[128];
	KeySym k = NoSymbol;
	int n = 0;
	if (T.ic) {
		Status st;
		n = Xutf8LookupString(T.ic, e, b, sizeof(b) - 1, &k, &st);
		if (st == XBufferOverflow) {
			return;
		}
		if (st == XLookupChars) {
			k = NoSymbol;
		}
	} else {
		n = XLookupString(e, b, sizeof(b) - 1, &k, NULL);
		if (n == 1 && (b[0] & 0x80)) { /* Latin-1 */
			n = utf8((unsigned char)b[0], b);
		}
	}
	bool shift = e->state & ShiftMask, ctrl = e->state & ControlMask,
		alt = e->state & Mod1Mask;
	if (ctrl && shift && (k == XK_C || k == XK_c)) {
		if (T.marked) {
			own(e->time);
		}
		return;
	}
	if ((ctrl && shift && (k == XK_V || k == XK_v)) ||
			(shift && k == XK_Insert)) {
		ask_paste(k == XK_Insert ? XA_PRIMARY : A[CLIP], e->time);
		return;
	}
	if (shift && (k == XK_Page_Up || k == XK_Page_Down) && !T.alt) {
		look_back((k == XK_Page_Up ? 1 : -1) * (T.rows > 2 ? T.rows - 1 : 1));
		return;
	}
	if (shift && !ctrl && !alt && (k == XK_Up || k == XK_Down) && !T.alt) {
		look_back(k == XK_Up ? 1 : -1);
		return;
	}
	int m = 1 + shift + 2 * alt + 4 * ctrl;
	static const struct { KeySym k, pad; char f; } arrows[] = {
		{ XK_Up, XK_KP_Up, 'A' }, { XK_Down, XK_KP_Down, 'B' },
		{ XK_Right, XK_KP_Right, 'C' }, { XK_Left, XK_KP_Left, 'D' },
		{ XK_Home, XK_KP_Home, 'H' }, { XK_End, XK_KP_End, 'F' },
	};
	static const struct { KeySym k, pad; int n; } others[] = {
		{ XK_Insert, XK_KP_Insert, 2 }, { XK_Delete, XK_KP_Delete, 3 },
		{ XK_Page_Up, XK_KP_Page_Up, 5 }, { XK_Page_Down, XK_KP_Page_Down, 6 },
		{ XK_F5, 0, 15 }, { XK_F6, 0, 17 }, { XK_F7, 0, 18 }, { XK_F8, 0, 19 },
		{ XK_F9, 0, 20 }, { XK_F10, 0, 21 }, { XK_F11, 0, 23 },
		{ XK_F12, 0, 24 },
	};
	bool sent = false;
	for (size_t i = 0; k && !sent && i < sizeof(arrows) / sizeof(*arrows); i++) {
		if (k == arrows[i].k || k == arrows[i].pad) {
			if (m > 1) {
				sendf("\033[1;%d%c", m, arrows[i].f);
			} else {
				sendf("\033%c%c", T.app_cursor ? 'O' : '[', arrows[i].f);
			}
			sent = true;
		}
	}
	for (size_t i = 0; k && !sent && i < sizeof(others) / sizeof(*others); i++) {
		if (k == others[i].k || k == others[i].pad) {
			if (m > 1) {
				sendf("\033[%d;%d~", others[i].n, m);
			} else {
				sendf("\033[%d~", others[i].n);
			}
			sent = true;
		}
	}
	if (!sent && k >= XK_F1 && k <= XK_F4) {
		if (m > 1) {
			sendf("\033[1;%d%c", m, (char)('P' + (k - XK_F1)));
		} else {
			sendf("\033O%c", (char)('P' + (k - XK_F1)));
		}
		sent = true;
	}
	if (!sent && k == XK_ISO_Left_Tab) {
		sendf("\033[Z");
		sent = true;
	}
	if (!sent && k == XK_BackSpace) {
		sendf("%s%c", alt ? "\033" : "", ctrl ? '\b' : 127);
		sent = true;
	}
	if (!sent && n > 0) {
		if (alt) {
			send_bytes("\033", 1);
		}
		send_bytes(b, (size_t)n);
		sent = true;
	}
	if (sent) {
		look_back(-T.view);
	}
}

/* Tells programs that asked for it about the mouse. */
static void report(int button, int x, int y, unsigned state, bool release) {
	int v = button + (state & ShiftMask ? 4 : 0) + (state & Mod1Mask ? 8 : 0) +
		(state & ControlMask ? 16 : 0);
	if (T.mouse_sgr) {
		sendf("\033[<%d;%d;%d%c", v, x + 1, y + 1, release ? 'm' : 'M');
	} else if (x < 223 && y < 223) {
		char b[6] = { 27, '[', 'M',
			(char)(32 + (release ? (v & ~3) | 3 : v)), (char)(33 + x),
			(char)(33 + y) };
		send_bytes(b, 6);
	}
}

static void on_press(XButtonEvent *e) {
	int x, y;
	if (e->button == Button1 && e->x >= T.w - BAR && T.bar_h > 0) {
		if (e->y >= T.bar_y && e->y < T.bar_y + T.bar_h) {
			T.sliding = T.dirty = true;
			T.grip = e->y - T.bar_y;
			T.bar_h = -1; /* draw it in its other color */
		} else { /* beside the handle: a page that way */
			look_back((e->y < T.bar_y ? 1 : -1) * limit(T.rows - 1, 1, MAX_ROWS));
		}
		return;
	}
	cell_at(e->x, e->y, &x, &y);
	if (T.mouse && !(e->state & ShiftMask) && e->button <= 5) {
		T.held = e->button <= 3 ? (int)e->button : 0;
		T.mx = x;
		T.my = y;
		report(e->button <= 3 ? (int)e->button - 1 : (int)e->button + 60, x, y,
			e->state, false);
		return;
	}
	if (e->button == Button4 || e->button == Button5) {
		bool back = e->button == Button4;
		if (T.alt) { /* less, nano and man have no history to look at */
			for (int i = 0; i < 3; i++) {
				sendf("\033%c%c", T.app_cursor ? 'O' : '[', back ? 'A' : 'B');
			}
		} else {
			look_back(back ? 3 : -3);
		}
	} else if (e->button == Button2) {
		ask_paste(XA_PRIMARY, e->time);
	} else if (e->button == Button3 && T.marked) { /* moves the nearer end */
		T.bx = x;
		T.by = T.pushed - T.view + y;
		all_dirty();
		own(e->time);
	} else if (e->button == Button1) {
		bool again = e->time - T.click < 400 && abs(e->x - T.clickx) < 4 &&
			abs(e->y - T.clicky) < 4;
		T.clicks = again ? T.clicks % 3 + 1 : 1;
		T.click = e->time;
		T.clickx = e->x;
		T.clicky = e->y;
		unmark();
		T.unit = T.clicks;
		T.ax = T.bx = x;
		T.ay = T.by = T.pushed - T.view + y;
		T.marking = true;
		if (T.unit > 1) {
			T.marked = true;
			stretch();
			all_dirty();
		}
	}
}

static void on_motion(XMotionEvent *e) {
	XEvent next; /* only the newest position matters */
	while (XCheckTypedWindowEvent(T.d, T.win, MotionNotify, &next)) {
		*e = next.xmotion;
	}
	int x, y;
	if (T.sliding) {
		draw_bar();
		int room = T.h - T.bar_h;
		if (room > 0 && T.bar_h > 0) {
			int top = limit(e->y - T.grip, 0, room);
			look_back((int)((long)(room - top) * T.nhist / room) - T.view);
		}
		return;
	}
	cell_at(e->x, e->y, &x, &y);
	if (T.marking) {
		if (e->y < 0) {
			look_back(1);
		} else if (e->y > T.h) {
			look_back(-1);
		}
		long n = T.pushed - T.view + y;
		if (!T.marked && x == T.ax && n == T.ay) {
			return;
		}
		T.marked = true;
		T.bx = x;
		T.by = n;
		stretch();
		all_dirty();
	} else if (T.mouse >= 1002 && (T.held || T.mouse == 1003) &&
			!(e->state & ShiftMask) && (x != T.mx || y != T.my)) {
		T.mx = x;
		T.my = y;
		report((T.held ? T.held - 1 : 3) + 32, x, y, e->state, false);
	}
}

static void on_release(XButtonEvent *e) {
	int x, y;
	if (e->button == Button1 && T.sliding) {
		T.sliding = false;
		T.dirty = true;
		T.bar_h = -1;
		return;
	}
	cell_at(e->x, e->y, &x, &y);
	if (e->button == Button1 && T.marking) {
		T.marking = false;
		if (T.marked) {
			own(e->time);
		}
	} else if (T.held && e->button <= 3) {
		T.held = 0;
		if (T.mouse) {
			report((int)e->button - 1, x, y, e->state, true);
		}
	}
}

/* ---- the window ---- */

static void leave(int code) {
	if (T.pid > 0) {
		kill(-T.pid, SIGHUP); /* the program and all it started */
	}
	exit(code);
}

static int on_xlost(Display *d) {
	(void)d;
	if (T.pid > 0) {
		kill(-T.pid, SIGHUP);
	}
	_exit(0);
}

static void on_event(XEvent *e) {
	if (XFilterEvent(e, None)) {
		return;
	}
	switch (e->type) {
	case Expose:
		XCopyArea(T.d, T.pic, T.win, T.gc, e->xexpose.x, e->xexpose.y,
			(unsigned)e->xexpose.width, (unsigned)e->xexpose.height,
			e->xexpose.x, e->xexpose.y);
		break;
	case ConfigureNotify: {
		XEvent next;
		while (XCheckTypedWindowEvent(T.d, T.win, ConfigureNotify, &next)) {
			*e = next;
		}
		if (e->xconfigure.width != T.w || e->xconfigure.height != T.h) {
			T.w = e->xconfigure.width;
			T.h = e->xconfigure.height;
			resize((T.w - 2 * PAD - BAR) / T.cw, (T.h - 2 * PAD) / T.ch);
			new_picture();
			render();
			XCopyArea(T.d, T.pic, T.win, T.gc, 0, 0, (unsigned)T.w,
				(unsigned)T.h, 0, 0);
		}
		break;
	}
	case KeyPress: on_key(&e->xkey); break;
	case ButtonPress: on_press(&e->xbutton); break;
	case ButtonRelease: on_release(&e->xbutton); break;
	case MotionNotify: on_motion(&e->xmotion); break;
	case FocusIn: case FocusOut:
		if (e->xfocus.mode == NotifyGrab || e->xfocus.mode == NotifyUngrab ||
				e->xfocus.detail == NotifyPointer) {
			break;
		}
		T.focused = e->type == FocusIn;
		if (T.ic) {
			(T.focused ? XSetICFocus : XUnsetICFocus)(T.ic);
		}
		if (T.focus_report) {
			sendf("\033[%c", T.focused ? 'I' : 'O');
		}
		all_dirty();
		break;
	case SelectionRequest: on_selection_request(&e->xselectionrequest); break;
	case SelectionNotify:
		if (e->xselection.property == A[BUFFER]) {
			take_paste();
		}
		break;
	case PropertyNotify:
		if (T.incr && e->xproperty.atom == A[BUFFER] &&
				e->xproperty.state == PropertyNewValue) {
			take_paste();
		}
		break;
	case ClientMessage:
		if (e->xclient.message_type == A[PROTOCOLS] &&
				(Atom)e->xclient.data.l[0] == A[DELETE]) {
			leave(0);
		}
		break;
	case MappingNotify: XRefreshKeyboardMapping(&e->xmapping); break;
	default: break;
	}
}

static void open_window(void) {
	static char *names[] = { "WM_DELETE_WINDOW", "_NET_WM_PING", "WM_PROTOCOLS",
		"_NET_WM_NAME", "UTF8_STRING", "CLIPBOARD", "TARGETS", "INCR",
		"PINXTERM_PASTE", "_NET_WM_PID", "text/plain;charset=utf-8" };
	T.d = XOpenDisplay(NULL);
	if (!T.d) {
		fputs("pinxterm: no X display\n", stderr);
		exit(1);
	}
	XSetIOErrorHandler(on_xlost);
	T.scr = DefaultScreen(T.d);
	XInternAtoms(T.d, names, NATOMS, False, A);
	const char *font = getenv("PINXTERM_FONT");
	fonts_open(&T.fonts, T.d, font ? font : FONT, 0, true);
	XGlyphInfo g;
	XftTextExtents8(T.d, T.fonts.main[0], (const FcChar8 *)"MMMMMMMMMM", 10, &g);
	T.cw = limit((g.xOff + 5) / 10, 1, 200);
	T.ascent = T.fonts.main[0]->ascent;
	T.ch = limit(T.ascent + T.fonts.main[0]->descent, 1, 200);
	T.w = 100 * T.cw + 2 * PAD + BAR;
	T.h = 28 * T.ch + 2 * PAD;

	XSetWindowAttributes at = { .background_pixel = COL_BG,
		.bit_gravity = NorthWestGravity,
		.event_mask = ExposureMask | StructureNotifyMask | KeyPressMask |
			ButtonPressMask | ButtonReleaseMask | PointerMotionMask |
			FocusChangeMask | PropertyChangeMask };
	T.win = XCreateWindow(T.d, DefaultRootWindow(T.d), 0, 0, (unsigned)T.w,
		(unsigned)T.h, 0, CopyFromParent, InputOutput, CopyFromParent,
		CWBackPixel | CWBitGravity | CWEventMask, &at);
	XGCValues v = { .graphics_exposures = False };
	T.gc = XCreateGC(T.d, T.win, GCGraphicsExposures, &v);
	XSizeHints *s = need(XAllocSizeHints());
	s->flags = PResizeInc | PBaseSize | PMinSize;
	s->width_inc = T.cw;
	s->height_inc = T.ch;
	s->base_width = 2 * PAD + BAR;
	s->base_height = 2 * PAD;
	s->min_width = 20 * T.cw + 2 * PAD + BAR;
	s->min_height = 4 * T.ch + 2 * PAD;
	XWMHints wm = { .flags = InputHint, .input = True };
	XClassHint c = { "pinxterm", "PinxTerm" };
	XSetWMProperties(T.d, T.win, NULL, NULL, NULL, 0, s, &wm, &c);
	XFree(s);
	XSetWMProtocols(T.d, T.win, &A[DELETE], 1);
	long pid = getpid();
	XChangeProperty(T.d, T.win, A[PID], XA_CARDINAL, 32, PropModeReplace,
		(unsigned char *)&pid, 1);
	set_title(T.title);
	XDefineCursor(T.d, T.win, XCreateFontCursor(T.d, XC_xterm));
	XSetLocaleModifiers("");
	T.im = XOpenIM(T.d, NULL, NULL, NULL);
	if (!T.im) {
		XSetLocaleModifiers("@im=none");
		T.im = XOpenIM(T.d, NULL, NULL, NULL);
	}
	if (T.im) {
		T.ic = XCreateIC(T.im, XNInputStyle, XIMPreeditNothing |
			XIMStatusNothing, XNClientWindow, T.win, XNFocusWindow, T.win,
			NULL);
	}
	T.cx = T.cy = -1;
	resize(100, 28);
	reset();
	new_picture();
	XMapWindow(T.d, T.win);
}

/* ---- the program inside ---- */

static void on_child(int sig) {
	(void)sig; /* only here to wake up ppoll */
}

static void start(char **argv) {
	char *shell = getenv("SHELL");
	char *def[] = { shell && *shell ? shell : "/bin/sh", NULL };
	struct winsize z = { (unsigned short)T.rows, (unsigned short)T.cols,
		(unsigned short)(T.cols * T.cw), (unsigned short)(T.rows * T.ch) };
	char id[32];
	snprintf(id, sizeof(id), "%lu", T.win);
	XFlush(T.d);
	T.pid = forkpty(&T.fd, NULL, NULL, &z);
	if (T.pid < 0) {
		perror("pinxterm");
		exit(1);
	}
	if (!T.pid) {
		sigset_t none;
		sigemptyset(&none);
		sigprocmask(SIG_SETMASK, &none, NULL);
		signal(SIGCHLD, SIG_DFL);
		signal(SIGPIPE, SIG_DFL);
		setenv("TERM", "xterm-256color", 1);
		setenv("COLORTERM", "truecolor", 1);
		setenv("WINDOWID", id, 1);
		unsetenv("LINES");
		unsetenv("COLUMNS");
		argv = argv && *argv ? argv : def;
		execvp(argv[0], argv);
		fprintf(stderr, "pinxterm: %s: %s\n", argv[0], strerror(errno));
		sleep(3); /* time to read it */
		_exit(127);
	}
	fcntl(T.fd, F_SETFL, O_NONBLOCK);
	fcntl(T.fd, F_SETFD, FD_CLOEXEC);
}

/* Returns false once nothing more will come. */
static bool read_some(void) {
	static unsigned char b[65536];
	ssize_t n = read(T.fd, b, sizeof(b));
	if (n > 0) {
		for (ssize_t i = 0; i < n; i++) {
			feed(b[i]);
		}
		return true;
	}
	return n < 0 && (errno == EAGAIN || errno == EINTR);
}

int main(int argc, char **argv) {
	char **run = NULL;
	T.title = "Terminal";
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "-e") && i + 1 < argc) {
			run = argv + i + 1;
			break;
		} else if (!strcmp(argv[i], "-T") && i + 1 < argc) {
			T.title = argv[++i];
		} else if (*argv[i] != '-') {
			run = argv + i;
			break;
		} else {
			fprintf(stderr, "usage: pinxterm [-T title] [[-e] program...]\n");
			return 1;
		}
	}
	if (!setlocale(LC_CTYPE, "") || MB_CUR_MAX == 1) {
		setlocale(LC_CTYPE, "C.UTF-8"); /* for the width of characters */
	}
	sigset_t block, before;
	sigemptyset(&block);
	sigaddset(&block, SIGCHLD);
	sigprocmask(SIG_BLOCK, &block, &before);
	sigdelset(&before, SIGCHLD);
	struct sigaction sa = { .sa_handler = on_child };
	sigaction(SIGCHLD, &sa, NULL);
	signal(SIGPIPE, SIG_IGN);
	open_window();
	start(run);

	int64_t drawn = 0;
	for (;;) {
		while (XPending(T.d)) {
			XEvent e;
			XNextEvent(T.d, &e);
			on_event(&e);
		}
		int64_t t = now_ms();
		int wait = -1;
		if (T.dirty) {
			wait = (int)limit((int)(drawn + FRAME_MS - t), 0, FRAME_MS);
			if (!wait) {
				render();
				drawn = now_ms();
				wait = -1;
			}
		}
		if (T.urgent) { /* a beep while another window is active */
			XWMHints h = { .flags = InputHint | XUrgencyHint, .input = True };
			XSetWMHints(T.d, T.win, &h);
			T.urgent = false;
		}
		XFlush(T.d);
		if (XEventsQueued(T.d, QueuedAlready)) {
			continue;
		}
		struct pollfd p[] = { { ConnectionNumber(T.d), POLLIN, 0 },
			{ T.fd, (short)(POLLIN | (T.nout ? POLLOUT : 0)), 0 } };
		struct timespec ts = { wait / 1000, wait % 1000 * 1000000L };
		ppoll(p, 2, wait < 0 ? NULL : &ts, &before);
		if (p[1].revents & POLLOUT) {
			flush_out();
		}
		bool more = !(p[1].revents & (POLLIN | POLLHUP | POLLERR)) ||
			read_some();
		/* The shell is gone: close, even if something it left running still
		 * holds on to the terminal. */
		if (!more || waitpid(T.pid, NULL, WNOHANG) == T.pid) {
			leave(0);
		}
	}
}
