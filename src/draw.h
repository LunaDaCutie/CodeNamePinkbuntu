/* Theme values and cairo/pango drawing helpers for plume. */
#ifndef PLUME_DRAW_H
#define PLUME_DRAW_H

#include <cairo.h>
#include <stdbool.h>
#include <stdint.h>
#include <wlr/types/wlr_scene.h>

/* Colours are 0xRRGGBB. */
#define COL_DESKTOP 0x4B1528
#define COL_PANEL_TOP 0x3A1A29
#define COL_PANEL_BOT 0x26101A
#define COL_LINE 0x72243E
#define COL_TEXT 0xF4C0D1
#define COL_TEXT_DIM 0xB07A90
#define COL_ACCENT 0xD4537E
#define COL_MENU 0x2B1420
#define COL_BUTTON 0x5E2A40

#define FONT_FAMILY "Ubuntu"
#define FONT_PX 13

#define PANEL_H 25
#define TITLE_H 25
#define GRIP 5
#define MENU_ROW 24

/* Start painting a w x h (logical) image; finish with paint_end(). */
cairo_t *paint_begin(int w, int h, double scale);
void paint_end(cairo_t *cr, struct wlr_scene_buffer *node, int w, int h);

void set_col(cairo_t *cr, uint32_t rgb);
void rgba(uint32_t rgb, float out[4]);
void round_top(cairo_t *cr, double w, double h, double r);
void fill_bar(cairo_t *cr, double w, double h);
/* Draws one ellipsized line, vertically centred on cy. */
void text(cairo_t *cr, double x, double cy, double maxw, uint32_t rgb,
	bool bold, const char *s);
int text_width(const char *s, bool bold);
void heart(cairo_t *cr, double x, double y, double size, uint32_t rgb);

#endif
