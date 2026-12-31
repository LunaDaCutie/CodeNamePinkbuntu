#define _GNU_SOURCE
#include "menu.h"

#include <dirent.h>
#include <limits.h>
#include <stdarg.h>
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
	struct menu *p = new_menu();
	if (access("/sys/devices/system/cpu/cpufreq/policy0", F_OK) &&
			access("/sys/firmware/acpi/platform_profile", F_OK)) {
		add(p, "Not supported on this PC", ACT_NONE, NULL);
	} else {
		static const char *modes[][3] = {
			{ "saver", "Power Saver", "pinx-power saver" },
			{ "balanced", "Balanced", "pinx-power balanced" },
			{ "performance", "Performance", "pinx-power performance" },
		};
		char now[32] = "balanced";
		FILE *f = fopen("/var/lib/pinx/power", "r");
		if (f) {
			if (fscanf(f, "%31s", now) != 1) {
				now[0] = 0;
			}
			fclose(f);
		}
		for (int i = 0; i < 3; i++) {
			char label[64];
			snprintf(label, sizeof(label), "%s%s", modes[i][1],
				strcmp(now, modes[i][0]) ? "" : "  \u2713");
			add(p, label, ACT_SPAWN, modes[i][2]);
		}
	}
	add(m, "Power Mode", ACT_NONE, NULL)->sub = p;
	if (getenv("PINX_OLDGMA")) { /* pinx-x: there is a choice of drivers */
		static const char *gpus[][2] = {
			{ "Automatic", "pinx-gpu auto" },
			{ "New Driver", "pinx-gpu new" },
			{ "Old Driver (OpenGL 1.4)", "pinx-gpu old" },
			{ "No Graphics Chip", "pinx-gpu cpu" },
		};
		char now[16] = "auto", path[PATH_MAX], label[64];
		const char *home = getenv("HOME");
		snprintf(path, sizeof(path), "%s/.config/pinx/gpu", home ? home : "");
		FILE *f = fopen(path, "r");
		if (f) {
			if (fscanf(f, "%15s", now) != 1) {
				strcpy(now, "auto");
			}
			fclose(f);
		}
		struct menu *g = new_menu();
		for (int i = 0; i < 4; i++) { /* it counts from the next login */
			snprintf(label, sizeof(label), "%s%s", gpus[i][0],
				strcmp(now, gpus[i][1] + 9) ? "" : "  \u2713");
			add(g, label, ACT_LOGOUT, gpus[i][1]);
		}
		add(m, "3D Driver (logs out)", ACT_NONE, NULL)->sub = g;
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

/* Splits off the next field of nmcli's terse output, undoing its "\\:". */
static char *field(char **s) {
	char *start = *s, *o = *s, *p = *s;
	while (*p && *p != ':') {
		if (*p == '\\' && p[1]) {
			p++;
		}
		*o++ = *p++;
	}
	*s = *p ? p + 1 : p;
	*o = 0;
	return start;
}

__attribute__((format(printf, 1, 2)))
static char *print(const char *fmt, ...) {
	char *s;
	va_list ap;
	va_start(ap, fmt);
	if (vasprintf(&s, fmt, ap) < 0) {
		abort();
	}
	va_end(ap);
	return s;
}

/* 'name', with each ' inside written as '\'' */
static char *shell_quote(const char *s) {
	char *out = malloc(4 * strlen(s) + 3), *o = out;
	if (!out) {
		abort();
	}
	*o++ = '\'';
	for (; *s; s++) {
		if (*s == '\'') {
			o = stpcpy(o, "'\\''");
		} else {
			*o++ = *s;
		}
	}
	strcpy(o, "'");
	return out;
}

static struct menu *build_network(void) {
	struct menu *m = new_menu();
	char *line = NULL;
	size_t cap = 0;
	bool wifi = false, radio = false, broadcom = false;
	FILE *f = popen("timeout 3 nmcli -t -f TYPE,STATE,CONNECTION device 2>/dev/null; "
		"echo radio:$(timeout 3 nmcli -t radio wifi 2>/dev/null); "
		"pinx-broadcom check 2>/dev/null && echo broadcom:", "r");
	while (f && getline(&line, &cap, f) > 0) {
		line[strcspn(line, "\n")] = 0;
		char *p = line, *type = field(&p), *state = field(&p);
		if (!strcmp(type, "ethernet")) {
			char label[128];
			snprintf(label, sizeof(label), "Wired: %s", state);
			add(m, label, ACT_NONE, NULL);
		} else if (!strcmp(type, "wifi")) {
			wifi = true;
		} else if (!strcmp(type, "radio")) {
			radio = !strcmp(state, "enabled");
		} else if (!strcmp(type, "broadcom")) {
			broadcom = true;
		}
	}
	if (f) {
		pclose(f);
	}
	f = wifi && radio ? popen("timeout 3 nmcli -t -f IN-USE,SIGNAL,SECURITY,SSID device "
		"wifi list --rescan no 2>/dev/null", "r") : NULL;
	int first = m->n;
	char *leave = NULL; /* disconnects from the network in use */
	while (f && getline(&line, &cap, f) > 0) {
		line[strcspn(line, "\n")] = 0;
		char *p = line, *used = field(&p), *signal = field(&p);
		char *security = field(&p), *ssid = field(&p);
		if (!*ssid || m->n - first >= 15) {
			continue; /* hidden network, or enough of them */
		}
		/*
		 * Anyone nearby picks these names, so nothing in them may reach
		 * the shell as it is. (Drawing copes with broken text.)
		 */
		bool dup = false, on = *used == '*';
		char *q = shell_quote(ssid);
		char *label = print("%.40s   %s%%%s%s", ssid, signal,
			*security && strcmp(security, "--") ? "  locked" : "",
			on ? "  \u2713" : "");
		char *cmd = print("pinx-net connect %s", q);
		for (int i = first; i < m->n && !dup; i++) {
			dup = !strcmp(m->items[i].cmd, cmd);
		}
		if (on && !leave) {
			leave = print("nmcli connection down id %s", q);
		}
		if (!dup) {
			add(m, label, on ? ACT_NONE : ACT_SPAWN_TERM, cmd);
		}
		free(cmd);
		free(label);
		free(q);
	}
	if (f) {
		pclose(f);
	}
	free(line);
	if (wifi && radio) {
		if (m->n == first) {
			add(m, "No Wi-Fi networks found", ACT_NONE, NULL);
		}
		if (leave) {
			add(m, "Disconnect Wi-Fi", ACT_SPAWN, leave);
		}
		add(m, "Search Again", ACT_SPAWN, "nmcli device wifi rescan");
	}
	if (wifi) {
		add(m, radio ? "Turn Wi-Fi Off" : "Turn Wi-Fi On", ACT_SPAWN,
			radio ? "nmcli radio wifi off" : "nmcli radio wifi on");
	}
	free(leave);
	if (broadcom) {
		add(m, "Install Broadcom Wi-Fi Driver", ACT_SPAWN_TERM,
			"pinx-broadcom install");
	}
	if (!m->n) {
		add(m, "No network device found", ACT_NONE, NULL);
	}
	add(m, "Network Settings", ACT_SPAWN_TERM, "pinx-net settings");
	return m;
}

int volume_now(bool *mute) {
	char path[PATH_MAX], word[16] = "", more[16] = "";
	const char *dir = getenv("XDG_RUNTIME_DIR");
	snprintf(path, sizeof(path), "%s/pinx-volume", dir ? dir : "/tmp");
	FILE *f = fopen(path, "r");
	*mute = false;
	if (!f) {
		return VOL_UNKNOWN;
	}
	int n = fscanf(f, "%15s %15s", word, more);
	fclose(f);
	*mute = n == 2 && !strcmp(more, "mute");
	return n < 1 ? VOL_UNKNOWN : !strcmp(word, "none") ? VOL_NONE : atoi(word);
}

static struct menu *build_volume(void) {
	struct menu *m = new_menu();
	bool mute;
	int now = volume_now(&mute);
	char label[64], cmd[32];
	if (now == VOL_NONE) {
		add(m, "No sound device found", ACT_NONE, NULL);
	} else if (now >= 0) {
		snprintf(label, sizeof(label), "Volume: %d%%%s", now,
			mute ? " (muted)" : "");
		add(m, label, ACT_NONE, NULL);
	}
	add(m, mute ? "Sound On" : "Mute", ACT_SPAWN, "pinx-volume mute");
	for (int v = 100; v > 0; v -= 20) {
		snprintf(label, sizeof(label), "%d%%", v);
		snprintf(cmd, sizeof(cmd), "pinx-volume %d", v);
		add(m, label, ACT_SPAWN, cmd);
	}
	add(m, "Mixer", ACT_SPAWN_TERM, "alsamixer");
	return m;
}

struct menu *menu_build(int which, bool no_power) {
	switch (which) {
	case MENU_APPS:
		return build_apps();
	case MENU_PLACES:
		return build_places();
	case MENU_NET:
		return build_network();
	case MENU_VOL:
		return build_volume();
	default:
		return build_system(no_power);
	}
}
