/* What the desktop looks like, for both display modes. */
#ifndef PINX_LOOK_H
#define PINX_LOOK_H

#include "draw.h"
#include "menu.h"

#define NWS 4
#define WS_W 24
#define TASK_X 30

struct task {
	const char *name;
	bool active, minimized;
};

struct bottom {
	int ws_x, task_w, ntasks; /* where things ended up, for clicks */
};

enum { BTN_CLOSE, BTN_MIN, BTN_MAX, BTN_COUNT };

void raised(struct pen *p, int x, int y, int w, int h, uint32_t face, bool in);
void look_title(struct pen *p, int w, const char *name, bool active,
	bool fixed);
/* The title bar button at x, y, or -1. */
int title_button(int x, int y);
void look_bottom(struct pen *p, int w, const struct task *t, int n, int ws,
	const int *busy, struct bottom *b);
void look_menu(struct pen *p, const struct menu *m);
int menu_width(const struct menu *m);

/* Small pictures: one bit a pixel, highest bit first. */
struct icon {
	int w, h;
	uint32_t row[16];
};
extern const struct icon icon_ring, icon_heart, icon_wired, icon_wifi,
	icon_slash, icon_speaker, icon_waves[3];
void icon(struct pen *p, const struct icon *i, int x, int y, uint32_t rgb);

#endif
