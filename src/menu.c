#define _GNU_SOURCE
#include "menu.h"

#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

static struct item *add(struct menu *m, const char *label, enum action act,
		const char *cmd) {
	m->items = realloc(m->items, (m->n + 1) * sizeof(*m->items));
	if (!m->items) {
		abort();
	}
	struct item *it = &m->items[m->n++];
	*it = (struct item){ .label = strdup(label), .act = act,
		.cmd = cmd ? strdup(cmd) : NULL };
	return it;
}

static struct menu *new_menu(void) {
	struct menu *m = calloc(1, sizeof(*m));
	if (!m) {
		abort();
	}
	m->hover = -1;
	return m;
}

void menu_free(struct menu *m) {
	if (!m) {
		return;
	}
	for (int i = 0; i < m->n; i++) {
		free(m->items[i].label);
		free(m->items[i].cmd);
		menu_free(m->items[i].sub);
	}
	free(m->items);
	free(m);
}

/* First matching category wins, so specific ones come first. */
static const struct { const char *key, *label; } cats[] = {
	{ "Game", "Games" },
	{ "Development", "Programming" },
	{ "Education", "Education" },
	{ "Graphics", "Graphics" },
	{ "Network", "Internet" },
	{ "Office", "Office" },
	{ "AudioVideo", "Sound & Video" },
	{ "Settings", "Preferences" },
	{ "System", "System Tools" },
	{ "Utility", "Accessories" },
	{ NULL, "Other" },
};
#define NCATS (int)(sizeof(cats) / sizeof(cats[0]))

static bool has_word(const char *list, const char *word) {
	size_t n = strlen(word);
	for (const char *p = list; (p = strstr(p, word)); p += n) {
		if ((p == list || p[-1] == ';') && (p[n] == ';' || !p[n])) {
			return true;
		}
	}
	return false;
}

/* Drop the %f/%U style field codes that only make sense with a file. */
static void strip_codes(char *s) {
	char *o = s;
	for (; *s; s++) {
		if (*s == '%' && s[1]) {
			if (*++s == '%') {
				*o++ = '%';
			}
		} else {
			*o++ = *s;
		}
	}
	*o = 0;
}

static void load_desktop(const char *path, struct menu **sub) {
	FILE *f = fopen(path, "r");
	if (!f) {
		return;
	}
	char *line = NULL, *name = NULL, *exec = NULL, *cat = NULL;
	size_t cap = 0;
	bool in = false, hide = false, term = false, app = false;
	ssize_t len;
	while ((len = getline(&line, &cap, f)) > 0) {
		while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
			line[--len] = 0;
		}
		if (line[0] == '[') {
			in = !strcmp(line, "[Desktop Entry]");
		} else if (!in) {
			continue;
		} else if (!strncmp(line, "Name=", 5) && !name) {
			name = strdup(line + 5);
		} else if (!strncmp(line, "Exec=", 5) && !exec) {
			exec = strdup(line + 5);
		} else if (!strncmp(line, "Categories=", 11) && !cat) {
			cat = strdup(line + 11);
		} else if (!strcmp(line, "NoDisplay=true") ||
				!strcmp(line, "Hidden=true") ||
				!strncmp(line, "OnlyShowIn=", 11)) {
			hide = true;
		} else if (!strcmp(line, "Terminal=true")) {
			term = true;
		} else if (!strcmp(line, "Type=Application")) {
			app = true;
		}
	}
	fclose(f);
	if (app && !hide && name && exec) {
		strip_codes(exec);
		int c = 0;
		while (c < NCATS - 1 && !(cat && has_word(cat, cats[c].key))) {
			c++;
		}
		if (!sub[c]) {
			sub[c] = new_menu();
		}
		add(sub[c], name, term ? ACT_SPAWN_TERM : ACT_SPAWN, exec);
	}
	free(line);
	free(name);
	free(exec);
	free(cat);
}

static int by_label(const void *a, const void *b) {
	return strcasecmp(((const struct item *)a)->label,
		((const struct item *)b)->label);
}

static struct menu *build_apps(void) {
	struct menu *m = new_menu(), *sub[NCATS] = { 0 };
	const char *dirs = getenv("XDG_DATA_DIRS"), *home = getenv("HOME");
	char *all;
	/* User entries first: an id seen earlier hides later ones. */
	if (asprintf(&all, "%s/.local/share:%s", home ? home : "",
			dirs && *dirs ? dirs : "/usr/local/share:/usr/share:"
			"/var/lib/snapd/desktop") < 0) {
		abort();
	}
	char **seen = NULL, *save = NULL;
	int nseen = 0;
	for (char *d = strtok_r(all, ":", &save); d;
			d = strtok_r(NULL, ":", &save)) {
		char dir[PATH_MAX], path[PATH_MAX + 256];
		snprintf(dir, sizeof(dir), "%s/applications", d);
		DIR *dp = opendir(dir);
		if (!dp) {
			continue;
		}
		for (struct dirent *e; (e = readdir(dp));) {
			const char *ext = strrchr(e->d_name, '.');
			if (!ext || strcmp(ext, ".desktop")) {
				continue;
			}
			bool dup = false;
			for (int i = 0; i < nseen && !dup; i++) {
				dup = !strcmp(seen[i], e->d_name);
			}
			if (dup) {
				continue;
			}
			seen = realloc(seen, (nseen + 1) * sizeof(*seen));
			if (!seen) {
				abort();
			}
			seen[nseen++] = strdup(e->d_name);
			snprintf(path, sizeof(path), "%s/%s", dir, e->d_name);
			load_desktop(path, sub);
		}
		closedir(dp);
	}
	for (int i = 0; i < nseen; i++) {
		free(seen[i]);
	}
	free(seen);
	free(all);
	for (int c = 0; c < NCATS; c++) {
		if (sub[c]) {
			qsort(sub[c]->items, sub[c]->n, sizeof(struct item), by_label);
			add(m, cats[c].label, ACT_NONE, NULL)->sub = sub[c];
		}
	}
	add(m, "Terminal", ACT_SPAWN_TERM, NULL);
	return m;
}

static struct menu *build_places(void) {
	static const char *names[] = { "Desktop", "Documents", "Downloads",
		"Music", "Pictures", "Videos" };
	struct menu *m = new_menu();
	add(m, "Home Folder", ACT_SPAWN, "pinx-open \"$HOME\"");
	const char *home = getenv("HOME");
	for (size_t i = 0; home && i < sizeof(names) / sizeof(*names); i++) {
		char path[PATH_MAX], cmd[128];
		struct stat st;
		snprintf(path, sizeof(path), "%s/%s", home, names[i]);
		if (!stat(path, &st) && S_ISDIR(st.st_mode)) {
			snprintf(cmd, sizeof(cmd), "pinx-open \"$HOME/%s\"", names[i]);
			add(m, names[i], ACT_SPAWN, cmd);
		}
	}
	add(m, "File System", ACT_SPAWN, "pinx-open /");
	return m;
}

static struct menu *build_system(bool no_power) {
	struct menu *m = new_menu();
	add(m, "Log Out", ACT_LOGOUT, NULL);
	/* Logging out starts the other mode, as login is automatic. */
	const char *mode = getenv("PINX_SESSION");
	if (!no_power && mode && !strcmp(mode, "Wayland")) {
		add(m, "Switch to X11", ACT_LOGOUT, "pinx-mode x11");
	} else if (!no_power && access("/usr/local/bin/pinx-wayland", X_OK) == 0) {
		add(m, "Switch to Wayland", ACT_LOGOUT, "pinx-mode wayland");
	}
	/* Under WSL, these would stop the machine we are developing on. */
	if (!no_power) {
		struct menu *s = new_menu();
		add(s, "Suspend", ACT_SPAWN, "systemctl suspend");
		add(s, "Restart", ACT_SPAWN, "systemctl reboot");
		add(s, "Shut Down", ACT_SPAWN, "systemctl poweroff");
		add(m, "Shut Down", ACT_NONE, NULL)->sub = s;
	}
	return m;
}

struct menu *menu_build(int which, bool no_power) {
	switch (which) {
	case MENU_APPS:
		return build_apps();
	case MENU_PLACES:
		return build_places();
	default:
		return build_system(no_power);
	}
}
