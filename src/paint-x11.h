/*
 * Pictures are painted once and handed to the X server as window
 * backgrounds. It repaints exposed areas by itself, without waking us.
 */
#ifndef PINX_PAINT_X11_H
#define PINX_PAINT_X11_H

#include <X11/Xlib.h>
#include <cairo.h>

void paint_init(Display *dpy);
cairo_t *paint_begin(int w, int h);
void paint_end(cairo_t *cr, Window win);
/* Like paint_end, but keeps the picture and returns it. */
Pixmap paint_keep(cairo_t *cr, Window win);

#endif
