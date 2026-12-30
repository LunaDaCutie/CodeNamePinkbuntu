/*
 * pinx-wallpaper: puts the wallpaper on the screen and ends. The picture then
 * belongs to the X server, so pinx itself needs no picture library.
 */
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <cairo-xlib.h>
#include <stdio.h>
#include <stdlib.h>

#include "draw.h"

/* PNG only: cairo reads it already, so no image library is needed. */
static cairo_surface_t *load(void) {
	const char *env = getenv("PINX_WALLPAPER"), *home = getenv("HOME");
	const char *share = getenv("PINX_SHARE");
	char path[3][4096];
	snprintf(path[0], sizeof(path[0]), "%s", env ? env : "");
	snprintf(path[1], sizeof(path[1]), "%s/.config/pinx/wallpaper.png",
		home ? home : "");
	snprintf(path[2], sizeof(path[2]), "%s/wallpaper.png",
		share ? share : "/usr/share/pinx");
	for (int i = 0; i < 3; i++) {
		cairo_surface_t *s = cairo_image_surface_create_from_png(path[i]);
		if (cairo_surface_status(s) == CAIRO_STATUS_SUCCESS) {
			return s;
		}
		cairo_surface_destroy(s);
	}
	return NULL;
}

static int ignore(Display *d, XErrorEvent *e) {
	(void)d;
	(void)e;
	return 0; /* the old picture may be gone already */
}

int main(void) {
	Display *d = XOpenDisplay(NULL);
	XSetErrorHandler(ignore);
	cairo_surface_t *img = load();
	if (!d || !img) {
		return 1; /* the plain colour stays */
	}
	int scr = DefaultScreen(d);
	Window root = DefaultRootWindow(d);
	int w = DisplayWidth(d, scr), h = DisplayHeight(d, scr);
	Pixmap pic = XCreatePixmap(d, root, w, h, DefaultDepth(d, scr));
	cairo_surface_t *s = cairo_xlib_surface_create(d, pic,
		DefaultVisual(d, scr), w, h);
	cairo_t *cr = cairo_create(s);
	/* scaled to cover the screen, cropping what sticks out */
	double iw = cairo_image_surface_get_width(img);
	double ih = cairo_image_surface_get_height(img);
	double k = w / iw > h / ih ? w / iw : h / ih;
	cairo_translate(cr, (w - iw * k) / 2, (h - ih * k) / 2);
	cairo_scale(cr, k, k);
	cairo_set_source_surface(cr, img, 0, 0);
	cairo_paint(cr);
	cairo_destroy(cr);
	cairo_surface_destroy(s);

	/* The usual agreement: the picture outlives us, and whoever sets the next
	 * one frees it through this property. */
	Atom prop = XInternAtom(d, "_XROOTPMAP_ID", False), type;
	int fmt;
	unsigned long n, left;
	unsigned char *old = NULL;
	XWindowAttributes now;
	XGrabServer(d);
	if (!XGetWindowAttributes(d, root, &now) || now.width != w ||
			now.height != h) {
		return 0; /* the screen changed meanwhile; pinx started another one */
	}
	if (XGetWindowProperty(d, root, prop, 0, 1, False, XA_PIXMAP, &type, &fmt,
			&n, &left, &old) == Success && old && n == 1) {
		XKillClient(d, *(Pixmap *)old);
	}
	XChangeProperty(d, root, prop, XA_PIXMAP, 32, PropModeReplace,
		(unsigned char *)&pic, 1);
	XSetWindowBackgroundPixmap(d, root, pic);
	XClearWindow(d, root);
	XSetCloseDownMode(d, RetainPermanent);
	XUngrabServer(d);
	XCloseDisplay(d);
	return 0;
}
