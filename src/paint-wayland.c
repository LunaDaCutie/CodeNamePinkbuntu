#include "paint-wayland.h"

#include <drm_fourcc.h>
#include <math.h>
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

struct pen *paint_begin(int w, int h, double scale) {
	cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32,
		(int)ceil(w * scale), (int)ceil(h * scale));
	cairo_t *cr = cairo_create(s);
	cairo_surface_destroy(s);
	cairo_scale(cr, scale, scale);
	return (struct pen *)cr;
}

void paint_end(struct pen *p, struct wlr_scene_buffer *node, int w, int h) {
	cairo_t *cr = (cairo_t *)p;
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
