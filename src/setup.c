/*
 * pinx-setup: the first start. One small window asks for a user name, a
 * password and a city, and hands them to "pinkbuntu-newuser make". It is the
 * only program on the screen then, so it does without a window manager.
 */
#define _GNU_SOURCE
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#include <X11/extensions/Xrandr.h>
#include <X11/keysym.h>
#include <ctype.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "look.h"
#include "paint-x11.h"

#define W 460
#define H 372
#define FIELD_X 150
#define FIELD_W (W - FIELD_X - 24)
#define ROW_Y 72
#define ROW_H 36
#define LIST 4

enum { NAME, PASS, AGAIN, CITY, FIELDS };
static const char *labels[] = { "User name", "Password", "Password again",
	"Your city" };

struct city {
	char *name, *zone;
};

static struct {
	Display *d;
	Window win;
	char text[FIELDS][65];
	int at; /* field in use; FIELDS is the button */
	char *file;
	struct city *cities, hit[LIST];
	int n, nhits, pick;
	char say[200];
	bool bad;
} S;

/* ---- cities ---- */

static void load_cities(void) {
	const char *share = getenv("PINX_SHARE");
	char path[4096];
	snprintf(path, sizeof(path), "%s/cities.txt",
		share ? share : "/usr/share/pinx");
	FILE *f = fopen(path, "r");
	if (!f) {
		return;
	}
	size_t cap = 0;
	if (getdelim(&S.file, &cap, 0, f) > 0) {
		int room = 0;
		char *save, *l = strtok_r(S.file, "\n", &save);
		for (; l; l = strtok_r(NULL, "\n", &save)) {
			char *tab = strchr(l, '\t');
			if (!tab) {
				continue;
			}
			*tab = 0;
			if (S.n == room) {
				room = room ? 2 * room : 4096;
				S.cities = realloc(S.cities, room * sizeof(*S.cities));
				if (!S.cities) {
					abort();
				}
			}
			S.cities[S.n++] = (struct city){ l, tab + 1 };
		}
	}
	fclose(f);
}

/* Does name start with what was typed? "st johns" finds "St. John's". */
static bool fits(const char *name, const char *typed) {
	for (;; name++, typed++) {
		while (*name && !isalnum((unsigned char)*name)) {
			name++;
		}
		while (*typed && !isalnum((unsigned char)*typed)) {
			typed++;
		}
		if (!*typed) {
			return true;
		}
		if (tolower((unsigned char)*name) != tolower((unsigned char)*typed)) {
			return false;
		}
	}
}

/* The list is sorted by size, so the first ones are the likely ones. */
static void search(void) {
	const char *t = S.text[CITY];
	S.nhits = S.pick = 0;
	for (int i = 0; i < S.n && S.nhits < LIST &&
			strspn(t, " ,.-") < strlen(t); i++) {
		if (fits(S.cities[i].name, t)) {
			S.hit[S.nhits++] = S.cities[i];
		}
	}
}

/* ---- drawing ---- */

static void draw(void) {
	struct pen *p = paint_begin(W, H);
	raised(p, 0, 0, W, H, COL_PANEL, false);
	fill(p, 1, 1, W - 2, TITLE_H, COL_TITLE);
	icon(p, &icon_ring, 6, 5, COL_ACCENT);
	icon(p, &icon_heart, 10, 10, 0xFFFFFF);
	text(p, 30, 13, W - 40, 0xFFFFFF, true, "Welcome to Pinkbuntu");
	text(p, 24, 50, W - 48, COL_TEXT, false,
		"Make your user. The city sets the clock.");
	for (int i = 0; i < FIELDS; i++) {
		int y = ROW_Y + i * ROW_H;
		text(p, 24, y + 13, FIELD_X - 28, COL_TEXT, false, labels[i]);
		raised(p, FIELD_X, y, FIELD_W, 26, 0x1C0C14, true);
		if (S.at == i) {
			fill(p, FIELD_X, y + 25, FIELD_W, 1, COL_ACCENT);
		}
		char shown[65];
		snprintf(shown, sizeof(shown), "%s", S.text[i]);
		if (i == PASS || i == AGAIN) {
			memset(shown, '*', strlen(shown));
		}
		/* a long text shows its end, where the typing happens */
		char *s = shown;
		while (text_width(s, false) > FIELD_W - 20) {
			s++;
		}
		text(p, FIELD_X + 8, y + 13, FIELD_W - 16, 0xFFFFFF, false, s);
		if (S.at == i) {
			fill(p, FIELD_X + 8 + (*s ? text_width(s, false) : 0), y + 5, 2, 16,
				COL_ACCENT);
		}
	}
	int y = ROW_Y + FIELDS * ROW_H - 9;
	for (int i = 0; i < S.nhits; i++, y += 22) {
		if (i == S.pick) {
			fill(p, FIELD_X, y, FIELD_W, 22, COL_ACCENT);
		}
		text(p, FIELD_X + 8, y + 11, FIELD_W - 16,
			i == S.pick ? 0xFFFFFF : COL_TEXT, false, S.hit[i].name);
	}
	char now[120], clock[16];
	const char *say = S.say;
	if (!*say && S.nhits) {
		time_t t = time(NULL);
		setenv("TZ", S.hit[S.pick].zone, 1);
		tzset();
		strftime(clock, sizeof(clock), "%H:%M", localtime(&t));
		snprintf(now, sizeof(now), "It is %s there now.", clock);
		say = now;
	}
	text(p, 24, H - 58, W - 48, S.bad ? 0xFF8FB4 : COL_TEXT_DIM, S.bad, say);
	raised(p, W - 124, H - 40, 100, 26,
		S.at == FIELDS ? COL_ACCENT : COL_BUTTON, false);
	text(p, W - 124 + (100 - text_width("Start", true)) / 2, H - 27, 90,
		0xFFFFFF, true, "Start");
	paint_end(p, S.win);
	XFlush(S.d);
}

static void complain(int field, const char *why) {
	S.at = field;
	S.bad = true;
	snprintf(S.say, sizeof(S.say), "%s", why);
}

/* ---- making the user ---- */

/* The password goes through a pipe: arguments are visible to everyone. */
static bool make_user(char *answer, size_t size) {
	int in[2], out[2];
	*answer = 0;
	if (pipe(in) || pipe(out)) {
		return false;
	}
	pid_t pid = fork();
	if (pid == 0) {
		dup2(in[0], 0);
		dup2(out[1], 1);
		close(in[0]);
		close(in[1]);
		close(out[0]);
		close(out[1]);
		const char *own = getenv("PINX_NEWUSER");
		own = own ? own : "pinkbuntu-newuser";
		execlp(own, own, "make", (char *)NULL);
		_exit(127);
	}
	close(in[0]);
	close(out[1]);
	dprintf(in[1], "%s\n%s\n%s\n", S.text[NAME], S.text[PASS],
		S.hit[S.pick].zone);
	close(in[1]);
	size_t n = 0;
	ssize_t got;
	while (n < size - 1 && (got = read(out[0], answer + n, size - 1 - n)) > 0) {
		n += got;
	}
	answer[n] = 0;
	answer[strcspn(answer, "\n")] = 0;
	close(out[0]);
	int code = 1;
	return pid > 0 && waitpid(pid, &code, 0) == pid && code == 0;
}

static bool submit(void) {
	const char *n = S.text[NAME];
	if (!islower((unsigned char)*n) ||
			n[strspn(n, "abcdefghijklmnopqrstuvwxyz0123456789_-")]) {
		complain(NAME, "Name: small letters, numbers, - and _ only.");
	} else if (strlen(n) > 32) {
		complain(NAME, "That name is too long.");
	} else if (strlen(S.text[PASS]) < 6) {
		complain(PASS, "Password: use at least 6 characters.");
	} else if (strcmp(S.text[PASS], S.text[AGAIN])) {
		S.text[AGAIN][0] = 0;
		complain(AGAIN, "The two passwords are not the same.");
	} else if (!S.nhits) {
		complain(CITY, S.text[CITY][0] ? "No city found. Try a bigger one nearby."
			: "Type your city.");
	} else {
		S.bad = false;
		snprintf(S.say, sizeof(S.say), "One moment...");
		draw();
		char answer[sizeof(S.say)];
		if (make_user(answer, sizeof(answer))) {
			return true;
		}
		complain(NAME, *answer ? answer : "That did not work. Try again.");
	}
	return false;
}

/* ---- input ---- */

static void go(int to) {
	S.at = (to + FIELDS + 1) % (FIELDS + 1);
}

static bool on_key(XKeyEvent *e) {
	char c[16];
	KeySym k;
	int n = XLookupString(e, c, sizeof(c), &k, NULL);
	S.say[0] = 0;
	S.bad = false;
	if (k == XK_Tab || k == XK_ISO_Left_Tab) {
		go(S.at + (e->state & ShiftMask ? -1 : 1));
	} else if (k == XK_Down || k == XK_Up) {
		int step = k == XK_Down ? 1 : -1;
		if (S.at == CITY && S.nhits) {
			S.pick = (S.pick + step + S.nhits) % S.nhits;
		} else {
			go(S.at + step);
		}
	} else if (k == XK_Return || k == XK_KP_Enter) {
		if (S.at >= CITY) {
			return submit();
		}
		go(S.at + 1);
	} else if (S.at < FIELDS) {
		char *t = S.text[S.at];
		size_t len = strlen(t);
		if (k == XK_BackSpace) {
			t[len ? len - 1 : 0] = 0;
		} else if (n == 1 && c[0] >= 32 && c[0] < 127 &&
				len < sizeof(S.text[0]) - 1 &&
				!(e->state & (ControlMask | Mod1Mask))) {
			t[len] = c[0];
			t[len + 1] = 0;
		} else {
			return false;
		}
		if (S.at == CITY) {
			search();
		}
	}
	return false;
}

static bool on_click(int x, int y) {
	int list = ROW_Y + FIELDS * ROW_H - 9;
	S.say[0] = 0;
	S.bad = false;
	if (y >= H - 40 && y < H - 14 && x >= W - 124 && x < W - 24) {
		return submit();
	}
	if (x >= FIELD_X && y >= list && y < list + 22 * S.nhits) {
		S.pick = (y - list) / 22;
		S.at = CITY;
	} else if (y >= ROW_Y && y < ROW_Y + FIELDS * ROW_H) {
		S.at = (y - ROW_Y) / ROW_H;
	}
	return false;
}

int main(void) {
	S.d = XOpenDisplay(NULL);
	if (!S.d) {
		fputs("pinx-setup: no X display\n", stderr);
		return 1;
	}
	signal(SIGPIPE, SIG_IGN);
	paint_init(S.d);
	load_cities();
	if (!S.n) {
		fputs("pinx-setup: no city list\n", stderr);
		return 1;
	}
	Window root = DefaultRootWindow(S.d);
	int scr = DefaultScreen(S.d), n = 0;
	int x = 0, y = 0, w = DisplayWidth(S.d, scr), h = DisplayHeight(S.d, scr);
	XRRMonitorInfo *m = XRRGetMonitors(S.d, root, True, &n);
	for (int i = 0; i < n; i++) {
		if (i == 0 || m[i].primary) {
			x = m[i].x;
			y = m[i].y;
			w = m[i].width;
			h = m[i].height;
		}
	}
	XSetWindowBackground(S.d, root, pixel(COL_DESKTOP));
	XClearWindow(S.d, root);
	XDefineCursor(S.d, root, XCreateFontCursor(S.d, XC_left_ptr));
	S.win = XCreateSimpleWindow(S.d, root, x + (w - W) / 2, y + (h - H) / 2, W,
		H, 0, 0, pixel(COL_PANEL));
	XStoreName(S.d, S.win, "Welcome to Pinkbuntu");
	XSelectInput(S.d, S.win, KeyPressMask | ButtonPressMask |
		StructureNotifyMask);
	draw();
	XMapRaised(S.d, S.win);
	for (;;) {
		XEvent e;
		bool done = false;
		XNextEvent(S.d, &e);
		if (e.type == MapNotify) {
			XSetInputFocus(S.d, S.win, RevertToPointerRoot, CurrentTime);
		} else if (e.type == KeyPress) {
			done = on_key(&e.xkey);
		} else if (e.type == ButtonPress && e.xbutton.button == Button1) {
			done = on_click(e.xbutton.x, e.xbutton.y);
		} else if (e.type == MappingNotify) {
			XRefreshKeyboardMapping(&e.xmapping);
		}
		if (done) {
			break;
		}
		if (!XPending(S.d)) {
			draw();
		}
	}
	explicit_bzero(S.text, sizeof(S.text));
	XCloseDisplay(S.d);
	return 0;
}
