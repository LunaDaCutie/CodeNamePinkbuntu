#define _GNU_SOURCE
#include "paint-x11.h"

#include <X11/Xft/Xft.h>
#include <stdlib.h>
#include <string.h>

#include "draw.h"
#include "fonts.h"

struct pen {
	Pixmap pix;
};

static Display *dpy;
static int scr;
static GC gc;
static XftDraw *xft;
static struct fonts fonts;

void paint_init(Display *d) {
	dpy = d;
	scr = DefaultScreen(d);
	gc = XCreateGC(d, DefaultRootWindow(d), 0, NULL);
	fonts_open(&fonts, d, FONT_FAMILY, FONT_PX, false);
}

struct pen *paint_begin(int w, int h) {
	static struct pen p; /* one picture at a time */
	p.pix = XCreatePixmap(dpy, DefaultRootWindow(dpy), w > 0 ? w : 1,
		h > 0 ? h : 1, DefaultDepth(dpy, scr));
	if (!xft) {
		xft = XftDrawCreate(dpy, p.pix, DefaultVisual(dpy, scr),
			DefaultColormap(dpy, scr));
	} else {
		XftDrawChange(xft, p.pix);
	}
	return &p;
}

void paint_end(struct pen *p, Window win) {
	XSetWindowBackgroundPixmap(dpy, win, p->pix);
	XClearWindow(dpy, win);
	XftDrawChange(xft, DefaultRootWindow(dpy));
	XFreePixmap(dpy, p->pix); /* the window keeps it alive */
}

void fill(struct pen *p, int x, int y, int w, int h, uint32_t rgb) {
	if (w > 0 && h > 0) {
		XSetForeground(dpy, gc, pixel(rgb));
		XFillRectangle(dpy, p->pix, gc, x, y, w, h);
	}
}

unsigned long pixel(uint32_t rgb) {
	static struct { uint32_t rgb; unsigned long px; } seen[24];
	static int n;
	for (int i = 0; i < n && i < 24; i++) {
		if (seen[i].rgb == rgb) {
			return seen[i].px;
		}
	}
	XColor c = { .red = (rgb >> 16 & 255) * 257, .green = (rgb >> 8 & 255) * 257,
		.blue = (rgb & 255) * 257, .flags = DoRed | DoGreen | DoBlue };
	XAllocColor(dpy, DefaultColormap(dpy, scr), &c);
	seen[n % 24].rgb = rgb;
	seen[n++ % 24].px = c.pixel;
	return c.pixel;
}

/* The next character, and how many bytes it takes; broken text gives U+FFFD. */
static int next(const char *s, FcChar32 *u) {
	int n = FcUtf8ToUcs4((const FcChar8 *)s, u, (int)strnlen(s, 6));
	if (n <= 0) {
		*u = 0xfffd;
		return 1;
	}
	*u = *u < 32 || *u == 127 ? ' ' : *u;
	return n;
}

static int advance(FcChar32 u, bool bold) {
	XGlyphInfo g;
	XftTextExtents32(dpy, fonts_for(&fonts, u, bold), &u, 1, &g);
	return g.xOff;
}

int text_width(const char *s, bool bold) {
	int w = 0;
	FcChar32 u;
	while (*s) {
		s += next(s, &u);
		w += advance(u, bold);
	}
	return w + 1;
}

void text(struct pen *p, int x, int cy, int maxw, uint32_t rgb, bool bold,
		const char *s) {
	(void)p;
	if (maxw < 4) {
		return;
	}
	XftColor col = { .pixel = pixel(rgb), .color = { (rgb >> 16 & 255) * 257,
		(rgb >> 8 & 255) * 257, (rgb & 255) * 257, 0xffff } };
	XftFont *f = fonts.main[bold];
	int y = cy + (f->ascent - f->descent + 1) / 2, dot = advance('.', bold);
	bool cut = text_width(s, bold) > maxw + 1;
	int end = x + maxw - (cut ? 3 * dot : 0);
	FcChar32 u;
	while (*s) {
		s += next(s, &u);
		int w = advance(u, bold);
		if (cut && x + w > end) {
			for (int i = 0; i < 3; i++, x += dot) {
				XftDrawString8(xft, &col, f, x, y, (const FcChar8 *)".", 1);
			}
			return;
		}
		XftDrawString32(xft, &col, fonts_for(&fonts, u, bold), x, y, &u, 1);
		x += w;
	}
}
