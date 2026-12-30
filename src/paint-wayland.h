/* Pictures for the Wayland mode, shown through wlroots scene nodes. */
#ifndef PINX_PAINT_WAYLAND_H
#define PINX_PAINT_WAYLAND_H

#include <cairo.h>
#include <stdint.h>
#include <wlr/types/wlr_scene.h>

/* Start painting a w x h (logical) image; finish with paint_end(). */
cairo_t *paint_begin(int w, int h, double scale);
void paint_end(cairo_t *cr, struct wlr_scene_buffer *node, int w, int h);
void rgba(uint32_t rgb, float out[4]);

#endif
