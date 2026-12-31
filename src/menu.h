/* Menu contents: Applications / Places / System. No drawing or input here. */
#ifndef PINX_MENU_H
#define PINX_MENU_H

#include <stdbool.h>

enum action { ACT_NONE, ACT_SPAWN, ACT_SPAWN_TERM, ACT_LOGOUT };

struct menu;

struct item {
	char *label;
	char *cmd;
	enum action act;
	struct menu *sub;
};

struct menu {
	struct item *items;
	int n;
	/* filled in while the menu is on screen */
	int x, y, w, rows, scroll, hover;
	unsigned long win; /* X11 window */
	struct wlr_scene_buffer *node; /* Wayland picture */
};

/* MENU_NET and MENU_VOL hang from their icons, apart from the titled ones. */
enum { MENU_APPS, MENU_PLACES, MENU_SYSTEM, MENU_COUNT, MENU_NET = MENU_COUNT,
	MENU_VOL, MENU_ALL };

/* The volume in percent as pinx-volume left it, or one of these. */
enum { VOL_NONE = -2, VOL_UNKNOWN = -1 };
int volume_now(bool *mute);

struct menu *menu_build(int which, bool nested);
void menu_free(struct menu *m);

#endif
