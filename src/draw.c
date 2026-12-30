#define _GNU_SOURCE
#include "draw.h"

#include <math.h>
#include <pango/pangocairo.h>

static void rgb_parts(uint32_t c, double out[3]) {
	out[0] = ((c >> 16) & 255) / 255.0;
	out[1] = ((c >> 8) & 255) / 255.0;
	out[2] = (c & 255) / 255.0;
}

void set_col(cairo_t *cr, uint32_t c) {
	double f[3];
	rgb_parts(c, f);
	cairo_set_source_rgb(cr, f[0], f[1], f[2]);
}

void fill_bar(cairo_t *cr, double w, double h) {
	(void)w;
	double a[3], b[3];
	rgb_parts(COL_PANEL_TOP, a);
	rgb_parts(COL_PANEL_BOT, b);
	cairo_pattern_t *p = cairo_pattern_create_linear(0, 0, 0, h);
	cairo_pattern_add_color_stop_rgb(p, 0, a[0], a[1], a[2]);
	cairo_pattern_add_color_stop_rgb(p, 1, b[0], b[1], b[2]);
	cairo_set_source(cr, p);
	cairo_fill(cr);
	cairo_pattern_destroy(p);
}

static PangoLayout *make_layout(cairo_t *cr, bool bold, const char *s) {
	PangoLayout *l = pango_cairo_create_layout(cr);
	PangoFontDescription *d = pango_font_description_new();
	pango_font_description_set_family(d, FONT_FAMILY);
	pango_font_description_set_absolute_size(d, FONT_PX * PANGO_SCALE);
	pango_font_description_set_weight(d,
		bold ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL);
	pango_layout_set_font_description(l, d);
	pango_font_description_free(d);
	pango_layout_set_single_paragraph_mode(l, TRUE);
	pango_layout_set_text(l, s ? s : "", -1);
	return l;
}

void text(cairo_t *cr, double x, double cy, double maxw, uint32_t rgb,
		bool bold, const char *s) {
	if (maxw < 4) {
		return;
	}
	PangoLayout *l = make_layout(cr, bold, s);
	pango_layout_set_width(l, (int)(maxw * PANGO_SCALE));
	pango_layout_set_ellipsize(l, PANGO_ELLIPSIZE_END);
	int h;
	pango_layout_get_pixel_size(l, NULL, &h);
	set_col(cr, rgb);
	cairo_move_to(cr, x, cy - h / 2.0);
	pango_cairo_show_layout(cr, l);
	g_object_unref(l);
}

int text_width(const char *s, bool bold) {
	static cairo_t *measure;
	if (!measure) {
		cairo_surface_t *a8 = cairo_image_surface_create(CAIRO_FORMAT_A8, 1, 1);
		measure = cairo_create(a8);
		cairo_surface_destroy(a8);
	}
	PangoLayout *l = make_layout(measure, bold, s);
	int w;
	pango_layout_get_pixel_size(l, &w, NULL);
	g_object_unref(l);
	return w + 1;
}

void heart(cairo_t *cr, double x, double y, double s, uint32_t rgb) {
	cairo_new_path(cr);
	cairo_move_to(cr, x + s / 2, y + s * .92);
	cairo_curve_to(cr, x - s * .35, y + s * .4, x + s * .15, y - s * .15,
		x + s / 2, y + s * .28);
	cairo_curve_to(cr, x + s * .85, y - s * .15, x + s * 1.35, y + s * .4,
		x + s / 2, y + s * .92);
	set_col(cr, rgb);
	cairo_fill(cr);
}

void round_top(cairo_t *cr, double w, double h, double r) {
	cairo_new_path(cr);
	cairo_move_to(cr, 0, h);
	cairo_arc(cr, r, r, r, M_PI, 1.5 * M_PI);
	cairo_arc(cr, w - r, r, r, 1.5 * M_PI, 2 * M_PI);
	cairo_line_to(cr, w, h);
	cairo_close_path(cr);
}

void logo(cairo_t *cr, double cx, double cy, bool plain) {
	set_col(cr, plain ? 0xFFFFFF : COL_ACCENT);
	cairo_set_line_width(cr, 2);
	cairo_new_path(cr);
	cairo_arc(cr, cx, cy, 8, 0, 2 * M_PI);
	cairo_stroke(cr);
	heart(cr, cx - 4.5, cy - 4, 9, plain ? 0xFFFFFF : COL_TEXT);
}
