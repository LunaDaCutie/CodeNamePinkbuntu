/* Menu contents: Applications / Places / System. No drawing or input here. */
#ifndef PLUME_MENU_H
#define PLUME_MENU_H

#include <stdbool.h>
#include <wlr/types/wlr_scene.h>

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
	struct wlr_scene_buffer *node;
};

enum { MENU_APPS, MENU_PLACES, MENU_SYSTEM, MENU_COUNT };

struct menu *menu_build(int which, bool nested);
void menu_free(struct menu *m);

#endif
