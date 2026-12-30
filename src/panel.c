#define _GNU_SOURCE
#include "panel.h"

#include <dirent.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "draw.h"

#define NET_W 26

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
	while (recv(fd, buf, sizeof(buf), 0) > 0) {
	}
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

static void net_icon(cairo_t *cr, double x, enum net st, bool open) {
	uint32_t on = open ? 0xFFFFFF : COL_TEXT;
	set_col(cr, on);
	cairo_set_line_width(cr, 1.5);
	if (st == NET_WIRED) { /* two linked computers */
		cairo_rectangle(cr, x + 1, 5.5, 8, 6);
		cairo_rectangle(cr, x + 8, 12.5, 8, 6);
		cairo_stroke(cr);
		cairo_move_to(cr, x + 5, 12);
		cairo_line_to(cr, x + 5, 16);
		cairo_line_to(cr, x + 8, 16);
		cairo_stroke(cr);
		return;
	}
	/* a Wi-Fi fan, dimmed and struck through when offline */
	set_col(cr, st == NET_WIFI ? on : COL_TEXT_DIM);
	for (int i = 1; i <= 3; i++) {
		cairo_new_path(cr);
		cairo_arc(cr, x + 8.5, 17, i * 3.8, 1.25 * M_PI, 1.75 * M_PI);
		cairo_stroke(cr);
	}
	cairo_arc(cr, x + 8.5, 17, 1.4, 0, 2 * M_PI);
	cairo_fill(cr);
	if (st == NET_OFF) {
		set_col(cr, open ? 0xFFFFFF : COL_ACCENT);
		cairo_move_to(cr, x + 3, 19);
		cairo_line_to(cr, x + 14, 5);
		cairo_stroke(cr);
	}
}

/* ---- top panel ---- */

void panel_draw_top(cairo_t *cr, int w, int menu_open, struct top *t) {
	cairo_rectangle(cr, 0, 0, w, PANEL_H);
	fill_bar(cr, w, PANEL_H);
	set_col(cr, COL_LINE);
	cairo_rectangle(cr, 0, PANEL_H - 1, w, 1);
	cairo_fill(cr);

	int x = 26;
	t->x[0] = 0;
	for (int i = 0; i < MENU_COUNT; i++) {
		int tw = text_width(names[i], false), end = x + tw + 8;
		if (menu_open == i) {
			set_col(cr, COL_ACCENT);
			cairo_rectangle(cr, t->x[i], 0, end - t->x[i], PANEL_H - 1);
			cairo_fill(cr);
		}
		text(cr, x, PANEL_H / 2.0, tw + 2,
			menu_open == i ? 0xFFFFFF : COL_TEXT, false, names[i]);
		t->x[i + 1] = end;
		x = end + 8;
	}
	logo(cr, 14, 12, menu_open == MENU_APPS);

	char buf[64];
	time_t now = time(NULL);
	struct tm tm;
	localtime_r(&now, &tm);
	strftime(buf, sizeof(buf), "%a %d %b, %H:%M", &tm);
	int tw = text_width(buf, false);
	text(cr, w - tw - 10, PANEL_H / 2.0, tw + 2, COL_TEXT, false, buf);

	t->net_x = w - tw - 18 - NET_W;
	if (menu_open == MENU_NET) {
		set_col(cr, COL_ACCENT);
		cairo_rectangle(cr, t->net_x, 0, NET_W, PANEL_H - 1);
		cairo_fill(cr);
	}
	net_icon(cr, t->net_x + 4, net_state(), menu_open == MENU_NET);
}

int panel_menu_at(const struct top *t, int x) {
	for (int i = 0; i < MENU_COUNT; i++) {
		if (x >= t->x[i] && x < t->x[i + 1]) {
			return i;
		}
	}
	return x >= t->net_x && x < t->net_x + NET_W ? MENU_NET : -1;
}

int panel_menu_x(const struct top *t, int which) {
	return which == MENU_NET ? t->net_x : t->x[which];
}
