#define _GNU_SOURCE
#include "look.h"

#include <stdio.h>
#include <stdlib.h>

/* Drawn as runs of boxes: nothing to load and nothing to keep. */
void icon(struct pen *p, const struct icon *i, int x, int y, uint32_t rgb) {
	for (int r = 0; r < i->h; r++) {
		for (int c = 0; c < i->w; c++) {
			int from = c;
			while (c < i->w && i->row[r] >> (i->w - 1 - c) & 1) {
				c++;
			}
			fill(p, x + from, y + r, c - from, 1, rgb);
		}
	}
}

const struct icon icon_ring = { 16, 16, {
	0b0000011111100000, 0b0001111111111000, 0b0011110000111100,
	0b0111000000001110, 0b0110000000000110, 0b1110000000000111,
	0b1100000000000011, 0b1100000000000011, 0b1100000000000011,
	0b1100000000000011, 0b1110000000000111, 0b0110000000000110,
	0b0111000000001110, 0b0011110000111100, 0b0001111111111000,
	0b0000011111100000 } };
const struct icon icon_heart = { 8, 7, { 0b01100110, 0b11111111, 0b11111111,
	0b11111111, 0b01111110, 0b00111100, 0b00011000 } };
const struct icon icon_wired = { 16, 14, { /* two linked computers */
	0b1111111110000000, 0b1000000010000000, 0b1000000010000000,
	0b1000000010000000, 0b1000000010000000, 0b1111111110000000,
	0b0000100000000000, 0b0000100111111111, 0b0000100100000001,
	0b0000111100000001, 0b0000000100000001, 0b0000000100000001,
	0b0000000111111111, 0b0000000000000000 } };
const struct icon icon_wifi = { 15, 11, {
	0b000111111111000, 0b011100000001110, 0b110000000000011,
	0b000011111110000, 0b000110000011000, 0b001100000001100,
	0b000000111000000, 0b000001101100000, 0b000000000000000,
	0b000000111000000, 0b000000111000000 } };
const struct icon icon_slash = { 13, 13, {
	0b0000000000011, 0b0000000000110, 0b0000000001100, 0b0000000011000,
	0b0000000110000, 0b0000001100000, 0b0000011000000, 0b0000110000000,
	0b0001100000000, 0b0011000000000, 0b0110000000000, 0b1100000000000,
	0b1000000000000 } };
const struct icon icon_speaker = { 7, 12, { 0b0000001, 0b0000011, 0b0000111,
	0b1111111, 0b1111111, 0b1111111, 0b1111111, 0b1111111, 0b1111111,
	0b0000111, 0b0000011, 0b0000001 } };
const struct icon icon_waves[3] = {
	{ 2, 12, { 0, 0, 0, 0, 0b10, 0b01, 0b01, 0b10, 0, 0, 0, 0 } },
	{ 3, 12, { 0, 0, 0b100, 0b010, 0b001, 0b001, 0b001, 0b001, 0b010, 0b100,
		0, 0 } },
	{ 4, 12, { 0b1000, 0b0100, 0b0010, 0b0010, 0b0001, 0b0001, 0b0001, 0b0001,
		0b0010, 0b0010, 0b0100, 0b1000 } } };
static const struct icon icon_close = { 8, 7, { 0b11000011, 0b01100110,
	0b00111100, 0b00011000, 0b00111100, 0b01100110, 0b11000011 } };
static const struct icon icon_min = { 8, 7, { 0, 0, 0, 0, 0, 0b01111110,
	0b01111110 } };
static const struct icon icon_max = { 9, 8, { 0b111111111, 0b111111111,
	0b100000001, 0b100000001, 0b100000001, 0b100000001, 0b100000001,
	0b111111111 } };
static const struct icon icon_more = { 4, 7, { 0b1000, 0b1100, 0b1110, 0b1111,
	0b1110, 0b1100, 0b1000 } };

/* A box that stands out, or is pressed in. */
void raised(struct pen *p, int x, int y, int w, int h, uint32_t face, bool in) {
	fill(p, x, y, w, h, in ? COL_LIGHT : COL_DARK);
	fill(p, x, y, w - 1, h - 1, in ? COL_DARK : COL_LIGHT);
	fill(p, x + 1, y + 1, w - 2, h - 2, face);
}

void look_title(struct pen *p, int w, const char *name, bool active,
		bool fixed) {
	static const struct icon *art[] = { &icon_close, &icon_min, &icon_max };
	fill(p, 0, 0, w, TITLE_H, active ? COL_ACCENT : COL_LINE);
	fill(p, 1, 1, w - 2, TITLE_H - 1, active ? COL_TITLE : COL_PANEL);
	for (int i = 0; i < BTN_COUNT; i++) {
		int x = 5 + i * 19;
		raised(p, x, 4, 18, 17, active ? COL_BUTTON : COL_PANEL, false);
		icon(p, art[i], x + 5, 9, active && !(i == BTN_MAX && fixed)
			? 0xFFFFFF : COL_TEXT_DIM);
	}
	text(p, 70, 13, w - 78, active ? 0xFFFFFF : COL_TEXT_DIM, true, name);
}

int title_button(int x, int y) {
	int b = (x - 5) / 19;
	return y >= 1 && x >= 5 && b < BTN_COUNT ? b : -1;
}

void look_bottom(struct pen *p, int w, const struct task *t, int n, int ws,
		const int *busy, struct bottom *b) {
	fill(p, 0, 0, w, PANEL_H, COL_PANEL);
	fill(p, 0, 0, w, 1, COL_LIGHT);

	/* show desktop */
	fill(p, 7, 6, 15, 11, COL_TEXT);
	fill(p, 9, 8, 11, 7, COL_PANEL);
	fill(p, 10, 19, 9, 2, COL_ACCENT);

	b->ws_x = w - NWS * WS_W - 8;
	b->ntasks = n;
	b->task_w = n ? (b->ws_x - TASK_X - 10) / n : 0;
	b->task_w = b->task_w > 180 ? 180 : b->task_w;
	for (int i = 0; i < n; i++, t++) {
		int x = TASK_X + i * b->task_w;
		raised(p, x, 3, b->task_w - 3, PANEL_H - 5,
			t->active ? COL_BUTTON : COL_PANEL, t->active);
		char *label = NULL;
		if (asprintf(&label, t->minimized ? "[%s]" : "%s", t->name) >= 0) {
			text(p, x + 8, PANEL_H / 2 + 1, b->task_w - 18,
				t->minimized ? COL_TEXT_DIM : COL_TEXT, false, label);
			free(label);
		}
	}
	for (int i = 0; i < NWS; i++) {
		int x = b->ws_x + i * WS_W;
		raised(p, x, 4, WS_W - 2, PANEL_H - 8,
			i == ws ? COL_ACCENT : COL_PANEL, i == ws);
		if (busy[i]) { /* a little window */
			fill(p, x + 6, 9, 10, 7, COL_TEXT);
			fill(p, x + 7, 11, 8, 4, i == ws ? COL_ACCENT : COL_PANEL);
		}
	}
}

int menu_width(const struct menu *m) {
	int max = 150;
	for (int i = 0; i < m->n; i++) {
		int w = text_width(m->items[i].label, false) + 40;
		max = w > max ? w : max;
	}
	return max > 340 ? 340 : max;
}

void look_menu(struct pen *p, const struct menu *m) {
	raised(p, 0, 0, m->w, m->rows * MENU_ROW + 2, COL_MENU, false);
	for (int r = 0; r < m->rows; r++) {
		int i = r + m->scroll, y = 1 + r * MENU_ROW;
		uint32_t col = COL_TEXT;
		if (i == m->hover) {
			fill(p, 1, y, m->w - 2, MENU_ROW, COL_ACCENT);
			col = 0xFFFFFF;
		}
		text(p, 12, y + MENU_ROW / 2, m->w - 34, col, false,
			m->items[i].label);
		if (m->items[i].sub) {
			icon(p, &icon_more, m->w - 14, y + 9, col);
		}
	}
}
