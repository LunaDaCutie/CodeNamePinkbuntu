/* The top panel's contents and the network state, for both display modes. */
#ifndef PINX_PANEL_H
#define PINX_PANEL_H

#include "draw.h"
#include "menu.h"

struct top {
	int x[MENU_COUNT + 1]; /* where each menu title starts */
	int net_x, vol_x; /* network and volume icons */
};

void panel_draw_top(struct pen *p, int w, int menu_open, struct top *t);
/* The menu under x, or -1. */
int panel_menu_at(const struct top *t, int x);
/* Where the menu opens. */
int panel_menu_x(const struct top *t, int which);

/* A file descriptor that wakes up when a network link changes, or -1. */
int net_watch(void);
/* The same for the volume. */
int vol_watch(void);
void net_drain(int fd); /* reads either empty */

#endif
