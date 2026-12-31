#define _GNU_SOURCE
#include "panel.h"

#include <dirent.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/inotify.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "look.h"

#define NET_W 26
#define VOL_W 28

static const char *names[MENU_COUNT] = { "Applications", "Places", "System" };

enum net { NET_OFF, NET_WIRED, NET_WIFI };

/* ---- network ---- */

int net_watch(void) {
	int fd = socket(AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC | SOCK_NONBLOCK,
		NETLINK_ROUTE);
	struct sockaddr_nl a = { .nl_family = AF_NETLINK, .nl_groups = RTMGRP_LINK };
	if (fd >= 0 && bind(fd, (struct sockaddr *)&a, sizeof(a)) < 0) {
		close(fd);
		return -1;
	}
	return fd;
}

void net_drain(int fd) {
	char buf[8192];
	while (read(fd, buf, sizeof(buf)) > 0) {
	}
}

int vol_watch(void) {
	const char *dir = getenv("XDG_RUNTIME_DIR");
	int fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
	char path[512];
	snprintf(path, sizeof(path), "%s/pinx-volume", dir ? dir : "/tmp");
	/* It has to be there to be watched; the directory itself is too busy. */
	FILE *f = fopen(path, "a");
	if (f) {
		fclose(f);
	}
	if (fd >= 0 && inotify_add_watch(fd, path, IN_CLOSE_WRITE) < 0) {
		close(fd);
		return -1;
	}
	return fd;
}

static enum net net_state(void) {
	enum net st = NET_OFF;
	DIR *d = opendir("/sys/class/net");
	if (!d) {
		return st;
	}
	for (struct dirent *e; (e = readdir(d));) {
		char path[512], line[16] = "";
		/* only real devices have this; skips lo and virtual links */
		snprintf(path, sizeof(path), "/sys/class/net/%s/device", e->d_name);
		if (e->d_name[0] == '.' || access(path, F_OK)) {
			continue;
		}
		snprintf(path, sizeof(path), "/sys/class/net/%s/operstate", e->d_name);
		FILE *f = fopen(path, "r");
		if (f) {
			if (!fgets(line, sizeof(line), f)) {
				line[0] = 0;
			}
			fclose(f);
		}
		if (strcmp(line, "up\n")) {
			continue;
		}
		snprintf(path, sizeof(path), "/sys/class/net/%s/phy80211", e->d_name);
		if (access(path, F_OK)) {
			st = NET_WIRED;
			break; /* the cable wins, as it does for traffic */
		}
		st = NET_WIFI;
	}
	closedir(d);
	return st;
}

static void net_icon(struct pen *p, int x, enum net st, bool open) {
	uint32_t on = open ? 0xFFFFFF : COL_TEXT;
	if (st == NET_WIRED) {
		icon(p, &icon_wired, x + 1, 6, on);
		return;
	}
	icon(p, &icon_wifi, x + 1, 7, st == NET_WIFI ? on : COL_TEXT_DIM);
	if (st == NET_OFF) {
		icon(p, &icon_slash, x + 2, 6, open ? 0xFFFFFF : COL_ACCENT);
	}
}

static void vol_icon(struct pen *p, int x, bool open) {
	bool mute;
	int v = volume_now(&mute);
	uint32_t on = open ? 0xFFFFFF : COL_TEXT;
	bool off = mute || v == VOL_NONE || v == 0;
	icon(p, &icon_speaker, x + 1, 6, off ? COL_TEXT_DIM : on);
	if (off) {
		icon(p, &icon_slash, x + 2, 6, open ? 0xFFFFFF : COL_ACCENT);
		return;
	}
	for (int i = 0; i < 3; i++) { /* not known yet: a middle one */
		if ((v < 0 ? 50 : v) > i * 34) {
			icon(p, &icon_waves[i], x + 9 + i * 3, 6, on);
		}
	}
}

/* ---- top panel ---- */

void panel_draw_top(struct pen *p, int w, int menu_open, struct top *t) {
	fill(p, 0, 0, w, PANEL_H, COL_PANEL);
	fill(p, 0, PANEL_H - 1, w, 1, COL_LIGHT);

	int x = 26;
	t->x[0] = 0;
	for (int i = 0; i < MENU_COUNT; i++) {
		int tw = text_width(names[i], false), end = x + tw + 8;
		if (menu_open == i) {
			fill(p, t->x[i], 0, end - t->x[i], PANEL_H - 1, COL_ACCENT);
		}
		text(p, x, PANEL_H / 2, tw + 2,
			menu_open == i ? 0xFFFFFF : COL_TEXT, false, names[i]);
		t->x[i + 1] = end;
		x = end + 8;
	}
	uint32_t ring = menu_open == MENU_APPS ? 0xFFFFFF : COL_ACCENT;
	icon(p, &icon_ring, 6, 4, ring);
	icon(p, &icon_heart, 10, 9, menu_open == MENU_APPS ? 0xFFFFFF : COL_TEXT);

	char buf[64];
	time_t now = time(NULL);
	struct tm tm;
	localtime_r(&now, &tm);
	strftime(buf, sizeof(buf), "%a %d %b, %H:%M", &tm);
	int tw = text_width(buf, false);
	text(p, w - tw - 10, PANEL_H / 2, tw + 2, COL_TEXT, false, buf);

	t->net_x = w - tw - 18 - NET_W;
	if (menu_open == MENU_NET) {
		fill(p, t->net_x, 0, NET_W, PANEL_H - 1, COL_ACCENT);
	}
	net_icon(p, t->net_x + 4, net_state(), menu_open == MENU_NET);
	t->vol_x = t->net_x - VOL_W;
	if (menu_open == MENU_VOL) {
		fill(p, t->vol_x, 0, VOL_W, PANEL_H - 1, COL_ACCENT);
	}
	vol_icon(p, t->vol_x + 4, menu_open == MENU_VOL);
}

int panel_menu_at(const struct top *t, int x) {
	for (int i = 0; i < MENU_COUNT; i++) {
		if (x >= t->x[i] && x < t->x[i + 1]) {
			return i;
		}
	}
	if (x >= t->vol_x && x < t->net_x) {
		return MENU_VOL;
	}
	return x >= t->net_x && x < t->net_x + NET_W ? MENU_NET : -1;
}

int panel_menu_x(const struct top *t, int which) {
	return which == MENU_NET ? t->net_x : which == MENU_VOL ? t->vol_x :
		t->x[which];
}
