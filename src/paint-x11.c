#include "paint-x11.h"

#include <cairo-xlib.h>

static Display *dpy;

void paint_init(Display *d) {
	dpy = d;
}

cairo_t *paint_begin(int w, int h) {
	int scr = DefaultScreen(dpy);
	Pixmap pm = XCreatePixmap(dpy, DefaultRootWindow(dpy), w > 0 ? w : 1,
		h > 0 ? h : 1, DefaultDepth(dpy, scr));
	cairo_surface_t *s = cairo_xlib_surface_create(dpy, pm,
		DefaultVisual(dpy, scr), w > 0 ? w : 1, h > 0 ? h : 1);
	cairo_t *cr = cairo_create(s);
	cairo_surface_destroy(s);
	return cr;
}

Pixmap paint_keep(cairo_t *cr, Window win) {
	cairo_surface_t *s = cairo_get_target(cr);
	Pixmap pm = cairo_xlib_surface_get_drawable(s);
	cairo_surface_flush(s);
	cairo_destroy(cr);
	XSetWindowBackgroundPixmap(dpy, win, pm);
	XClearWindow(dpy, win);
	return pm;
}

void paint_end(cairo_t *cr, Window win) {
	/* the window keeps the picture alive after we let go of it */
	XFreePixmap(dpy, paint_keep(cr, win));
}
