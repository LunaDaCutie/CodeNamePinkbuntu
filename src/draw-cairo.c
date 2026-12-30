/* Drawing for the Wayland mode, where the picture is ours to paint. */
#include "draw.h"

#include <pango/pangocairo.h>

static void color(cairo_t *cr, uint32_t c) {
	cairo_set_source_rgb(cr, (c >> 16 & 255) / 255.0, (c >> 8 & 255) / 255.0,
		(c & 255) / 255.0);
}

void fill(struct pen *p, int x, int y, int w, int h, uint32_t rgb) {
	cairo_t *cr = (cairo_t *)p;
	if (w > 0 && h > 0) {
		color(cr, rgb);
		cairo_rectangle(cr, x, y, w, h);
		cairo_fill(cr);
	}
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
	char *ok = g_utf8_make_valid(s ? s : "", -1);
	pango_layout_set_text(l, ok, -1);
	g_free(ok);
	return l;
}

void text(struct pen *p, int x, int cy, int maxw, uint32_t rgb, bool bold,
		const char *s) {
	cairo_t *cr = (cairo_t *)p;
	if (maxw < 4) {
		return;
	}
	PangoLayout *l = make_layout(cr, bold, s);
	pango_layout_set_width(l, maxw * PANGO_SCALE);
	pango_layout_set_ellipsize(l, PANGO_ELLIPSIZE_END);
	int h;
	pango_layout_get_pixel_size(l, NULL, &h);
	color(cr, rgb);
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
