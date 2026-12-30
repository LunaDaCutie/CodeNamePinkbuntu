/*
 * Theme values and the few things pinx draws: flat boxes, small pixel
 * pictures and text. draw-x11.c has the X server do the work; draw-cairo.c is
 * for the Wayland mode. What the desktop looks like is in look.c.
 */
#ifndef PINX_DRAW_H
#define PINX_DRAW_H

#include <stdbool.h>
#include <stdint.h>

/* Colours are 0xRRGGBB. */
#define COL_DESKTOP 0x4B1528
#define COL_PANEL 0x30151F
#define COL_LIGHT 0x72243E /* raised edges: light on top, dark below */
#define COL_DARK 0x14080D
#define COL_LINE 0x72243E
#define COL_TEXT 0xF4C0D1
#define COL_TEXT_DIM 0xB07A90
#define COL_ACCENT 0xD4537E
#define COL_TITLE 0x9C2F57 /* title bar of the active window */
#define COL_MENU 0x2B1420
#define COL_BUTTON 0x5E2A40

#define FONT_FAMILY "Ubuntu"
#define FONT_PX 13

#define PANEL_H 25
#define TITLE_H 25
#define GRIP 5
#define MENU_ROW 24

struct pen; /* a picture being drawn */

void fill(struct pen *p, int x, int y, int w, int h, uint32_t rgb);
/* Draws one line, vertically centred on cy; "..." marks a cut. */
void text(struct pen *p, int x, int cy, int maxw, uint32_t rgb, bool bold,
	const char *s);
int text_width(const char *s, bool bold);

#endif
