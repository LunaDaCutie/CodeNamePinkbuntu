/*
 * Pictures are painted once and handed to the X server as window
 * backgrounds. It repaints exposed areas by itself, without waking us.
 */
#ifndef PINX_PAINT_X11_H
#define PINX_PAINT_X11_H

#include <X11/Xlib.h>
#include <stdint.h>

struct pen;

void paint_init(Display *dpy);
struct pen *paint_begin(int w, int h);
void paint_end(struct pen *p, Window win);
unsigned long pixel(uint32_t rgb);

#endif
