#define _GNU_SOURCE
#include "draw.h"

#include <drm_fourcc.h>
#include <math.h>
#include <pango/pangocairo.h>
#include <stdlib.h>
#include <wlr/interfaces/wlr_buffer.h>

struct image {
	struct wlr_buffer base;
	cairo_surface_t *surface;
};

static void image_destroy(struct wlr_buffer *b) {
	struct image *img = wl_container_of(b, img, base);
	wlr_buffer_finish(b);
	cairo_surface_destroy(img->surface);
	free(img);
}

static bool image_begin(struct wlr_buffer *b, uint32_t flags, void **data,
		uint32_t *format, size_t *stride) {
	struct image *img = wl_container_of(b, img, base);
	if (flags & WLR_BUFFER_DATA_PTR_ACCESS_WRITE) {
		return false;
	}
	*data = cairo_image_surface_get_data(img->surface);
	*stride = cairo_image_surface_get_stride(img->surface);
	*format = DRM_FORMAT_ARGB8888;
	return true;
}

static void image_end(struct wlr_buffer *b) {
	(void)b;
}

static const struct wlr_buffer_impl image_impl = {
	.destroy = image_destroy,
	.begin_data_ptr_access = image_begin,
	.end_data_ptr_access = image_end,
};

cairo_t *paint_begin(int w, int h, double scale) {
	cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32,
		(int)ceil(w * scale), (int)ceil(h * scale));
	cairo_t *cr = cairo_create(s);
	cairo_surface_destroy(s);
	cairo_scale(cr, scale, scale);
	return cr;
}

void paint_end(cairo_t *cr, struct wlr_scene_buffer *node, int w, int h) {
	cairo_surface_t *s = cairo_get_target(cr);
	struct image *img = calloc(1, sizeof(*img));
	if (!img || cairo_status(cr) != CAIRO_STATUS_SUCCESS) {
		free(img);
		cairo_destroy(cr);
		return;
	}
	cairo_surface_flush(s);
	img->surface = cairo_surface_reference(s);
	cairo_destroy(cr);
	wlr_buffer_init(&img->base, &image_impl, cairo_image_surface_get_width(s),
		cairo_image_surface_get_height(s));
	wlr_scene_buffer_set_buffer(node, &img->base);
	wlr_scene_buffer_set_dest_size(node, w, h);
	wlr_buffer_drop(&img->base); /* the scene node keeps its own lock */
}

void rgba(uint32_t c, float out[4]) {
	out[0] = ((c >> 16) & 255) / 255.f;
	out[1] = ((c >> 8) & 255) / 255.f;
	out[2] = (c & 255) / 255.f;
	out[3] = 1.f;
}

void set_col(cairo_t *cr, uint32_t c) {
	float f[4];
	rgba(c, f);
	cairo_set_source_rgb(cr, f[0], f[1], f[2]);
}

void round_top(cairo_t *cr, double w, double h, double r) {
	cairo_new_path(cr);
	cairo_move_to(cr, 0, h);
	cairo_arc(cr, r, r, r, M_PI, 1.5 * M_PI);
	cairo_arc(cr, w - r, r, r, 1.5 * M_PI, 2 * M_PI);
	cairo_line_to(cr, w, h);
	cairo_close_path(cr);
}

void fill_bar(cairo_t *cr, double w, double h) {
	(void)w;
	float a[4], b[4];
	rgba(COL_PANEL_TOP, a);
	rgba(COL_PANEL_BOT, b);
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
	cairo_t *cr = paint_begin(1, 1, 1);
	PangoLayout *l = make_layout(cr, bold, s);
	int w;
	pango_layout_get_pixel_size(l, &w, NULL);
	g_object_unref(l);
	cairo_destroy(cr);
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
