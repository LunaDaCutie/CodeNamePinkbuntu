#!/usr/bin/env python3
"""Draws the boot screen's pictures: the logo's ring.png and heart-0..7.png,
and name.png in the Ubuntu font.
Run it with: ./dev.sh python3 logo/boot/draw.py"""
import ctypes, os
lib = ctypes.CDLL("libcairo.so.2")
lib.cairo_image_surface_create.restype = lib.cairo_create.restype = \
    lib.cairo_font_options_create.restype = ctypes.c_void_p
class Pen:
    def __init__(self, surface):
        self.c = ctypes.c_void_p(lib.cairo_create(surface))
    def __getattr__(self, name):
        f = getattr(lib, "cairo_" + name)
        return lambda *a: f(self.c, *map(ctypes.c_double, a))
SIZE = 160
here = os.path.dirname(os.path.abspath(__file__))
def picture(name, draw, w=SIZE, h=SIZE, scale=SIZE / 100):
    s = ctypes.c_void_p(lib.cairo_image_surface_create(0, w, h))
    c = Pen(s)
    c.scale(scale, scale)
    draw(c)
    lib.cairo_surface_write_to_png(s, os.path.join(here, name).encode())
def rgb(c, h):
    c.set_source_rgb(*(int(h[i:i + 2], 16) / 255 for i in (0, 2, 4)))
def ring(c):
    rgb(c, "D4537E"); c.set_line_width(10); c.arc(50, 50, 40, 0, 7); c.stroke()
def heart(size, glow):
    def draw(c):
        c.translate(50, 51); c.scale(size, size); c.translate(-50, -51)
        a, b = (0xF4, 0xC0, 0xD1), (0xFF, 0x7F, 0xAE)
        c.set_source_rgb(*((x + (y - x) * glow) / 255 for x, y in zip(a, b)))
        c.move_to(50, 73)
        c.curve_to(18, 51, 28, 29, 40, 31); c.curve_to(47, 32, 50, 40, 50, 40)
        c.curve_to(50, 40, 53, 32, 60, 31); c.curve_to(72, 29, 82, 51, 50, 73)
        c.fill()
    return draw
picture("ring.png", ring)
for i in range(8):
    picture(f"heart-{i}.png", heart(.86 + .36 * i / 7, i / 7))

def name(c):
    text = b"PinkBuntu"
    lib.cairo_select_font_face(c.c, b"Ubuntu", 0, 0)
    o = lib.cairo_font_options_create()
    lib.cairo_font_options_set_antialias(ctypes.c_void_p(o), 2) # no colored edges
    lib.cairo_set_font_options(c.c, ctypes.c_void_p(o))
    c.set_font_size(38)
    e = (ctypes.c_double * 6)() # x/y bearing, width, height, x/y advance
    lib.cairo_text_extents(c.c, text, e)
    rgb(c, "F4C0D1"); c.move_to(120 - e[2] / 2 - e[0], 34)
    lib.cairo_show_text(c.c, text)
picture("name.png", name, 240, 48, 1)
