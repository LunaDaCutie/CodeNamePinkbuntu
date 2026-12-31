/*
 * pinx-install: puts the running system on another disk. The window lets
 * people pick the disk and confirm; pinkbuntu-install does the work, as root
 * through sudo. Nothing is written before the password is given.
 */
#define _GNU_SOURCE
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "look.h"
#include "paint-x11.h"

#define W 500
#define H 312
#define LIST_Y 74
#define ROW 26
#define ROWS 6
#define SMALL "too small"

struct disk {
	char *name, *size, *text;
	bool fits;
};

static struct {
	Display *d;
	Window win;
	Atom del;
	enum { PICK, CONFIRM, WORK, DONE, FAILED } page;
	struct disk *disks;
	int n, pick, scroll;
	char pass[128];
	char say[256]; /* what is wrong, or what goes on */
	int percent;
	pid_t pid;
	int fd; /* the worker's words */
	char in[1024];
	size_t nin;
	bool dirty, sent;
} S = { .fd = -1, .pick = -1 };

static const char *worker(void) {
	const char *own = getenv("PINX_INSTALL");
	return own ? own : "pinkbuntu-install";
}

/* ---- disks ---- */

static void look_for_disks(void) {
	for (int i = 0; i < S.n; i++) {
		free(S.disks[i].name);
		free(S.disks[i].size);
		free(S.disks[i].text);
	}
	S.n = S.scroll = 0;
	S.pick = -1;
	char cmd[4096], *line = NULL;
	size_t cap = 0;
	snprintf(cmd, sizeof(cmd), "%s list", worker());
	FILE *f = popen(cmd, "r");
	while (f && getline(&line, &cap, f) > 0) {
		char *save, *name = strtok_r(line, "\t", &save);
		char *size = strtok_r(NULL, "\t", &save);
		char *text = strtok_r(NULL, "\n", &save);
		struct disk *more = text ? realloc(S.disks,
			(size_t)(S.n + 1) * sizeof(*more)) : NULL;
		if (more) {
			S.disks = more;
			S.disks[S.n++] = (struct disk){ strdup(name), strdup(size),
				strdup(text), !strstr(text, SMALL) };
		}
	}
	free(line);
	if (f) {
		pclose(f);
	}
}

/* ---- drawing ---- */

struct button {
	const char *label;
	bool main, on;
};

/* Right to left from the corner; both pages and clicks use this. */
static int buttons(struct button *b) {
	switch (S.page) {
	case PICK:
		b[0] = (struct button){ "Next", true, S.pick >= 0 };
		b[1] = (struct button){ "Look Again", false, true };
		return 2;
	case CONFIRM:
		b[0] = (struct button){ "Erase and Install", true, *S.pass != 0 };
		b[1] = (struct button){ "Back", false, true };
		return 2;
	case DONE:
		b[0] = (struct button){ "Shut Down", true, true };
		b[1] = (struct button){ "Close", false, true };
		return 2;
	case FAILED:
		b[0] = (struct button){ "Back", true, true };
		return 1;
	default:
		return 0;
	}
}

static int button_w(const struct button *b) {
	return text_width(b->label, true) + 32;
}

static void draw(void) {
	struct pen *p = paint_begin(W, H);
	fill(p, 0, 0, W, H, COL_PANEL);
	const struct disk *d = S.pick >= 0 ? &S.disks[S.pick] : NULL;
	int y = 24;
	switch (S.page) {
	case PICK:
		text(p, 20, y, W - 40, 0xFFFFFF, true, "Install Pinkbuntu to a disk in this PC");
		text(p, 20, y + 24, W - 40, COL_TEXT, false,
			"Pick the disk. Your stick stays as it is and keeps working.");
		raised(p, 20, LIST_Y, W - 40, ROWS * ROW + 2, 0x1C0C14, true);
		for (int r = 0; r < ROWS && r + S.scroll < S.n; r++) {
			int i = r + S.scroll, ry = LIST_Y + 1 + r * ROW;
			if (i == S.pick) {
				fill(p, 21, ry, W - 42, ROW, COL_ACCENT);
			}
			text(p, 30, ry + ROW / 2, W - 60, i == S.pick ? 0xFFFFFF :
				S.disks[i].fits ? COL_TEXT : COL_TEXT_DIM, false,
				S.disks[i].text);
		}
		if (!S.n) {
			text(p, 30, LIST_Y + 1 + ROW / 2, W - 60, COL_TEXT_DIM, false,
				"No other disk found.");
		}
		break;
	case CONFIRM:
		text(p, 20, y, W - 40, 0xFFFFFF, true, "Erase this disk?");
		raised(p, 20, y + 20, W - 40, 30, 0x1C0C14, true);
		text(p, 30, y + 35, W - 60, 0xFFFFFF, false, d->text);
		text(p, 20, y + 74, W - 40, 0xFF8FB4, true,
			"Everything on it is lost for good, Windows too.");
		text(p, 20, y + 98, W - 40, COL_TEXT, false,
			"It gets this system with your user, files and programs.");
		text(p, 20, y + 142, 150, COL_TEXT, false, "Your password");
		raised(p, 170, y + 129, W - 190, 26, 0x1C0C14, true);
		fill(p, 170, y + 154, W - 190, 1, COL_ACCENT);
		{
			char dots[41];
			size_t n = strlen(S.pass);
			n = n > 40 ? 40 : n;
			memset(dots, '*', n);
			dots[n] = 0;
			text(p, 178, y + 142, W - 206, 0xFFFFFF, false, dots);
			fill(p, 178 + (n ? text_width(dots, false) : 0), y + 134, 2, 16,
				COL_ACCENT);
		}
		break;
	case WORK:
		text(p, 20, y, W - 40, 0xFFFFFF, true, "Installing");
		text(p, 20, y + 24, W - 40, COL_TEXT, false, d->text);
		raised(p, 20, y + 60, W - 40, 26, 0x1C0C14, true);
		fill(p, 22, y + 62, (W - 44) * S.percent / 100, 22, COL_ACCENT);
		text(p, 20, y + 110, W - 40, COL_TEXT, false, S.say);
		text(p, 20, y + 150, W - 40, COL_TEXT_DIM, false,
			"Leave the stick in and the PC on. An old PC needs a while.");
		break;
	case DONE:
		text(p, 20, y, W - 40, 0xFFFFFF, true, "Pinkbuntu is installed");
		text(p, 20, y + 34, W - 40, COL_TEXT, false,
			"Shut down, take the stick out, and start the PC again.");
		text(p, 20, y + 68, W - 40, COL_TEXT, false,
			"The stick still works by itself. Files you save from now on");
		text(p, 20, y + 90, W - 40, COL_TEXT, false,
			"stay on the one you started from.");
		break;
	case FAILED:
		text(p, 20, y, W - 40, 0xFF8FB4, true, "It did not work");
		text(p, 20, y + 34, W - 40, COL_TEXT, false, S.say);
		text(p, 20, y + 68, W - 40, COL_TEXT_DIM, false,
			"Details: /var/log/pinkbuntu-install.log");
		break;
	}
	if ((S.page == PICK || S.page == CONFIRM) && *S.say) {
		text(p, 20, H - 60, W - 40, 0xFF8FB4, true, S.say);
	}
	struct button b[2];
	int n = buttons(b), x = W - 20;
	for (int i = 0; i < n; i++) {
		int w = button_w(&b[i]);
		x -= w;
		raised(p, x, H - 42, w, 26, b[i].main && b[i].on ? COL_ACCENT :
			COL_BUTTON, false);
		text(p, x + 16, H - 29, w, b[i].on ? 0xFFFFFF : COL_TEXT_DIM, true,
			b[i].label);
		x -= 10;
	}
	paint_end(p, S.win);
	XFlush(S.d);
	S.dirty = false;
}

/* ---- the work ---- */

/* The password goes through a pipe: arguments are visible to everyone. */
static void begin(void) {
	int in[2], out[2];
	S.say[0] = 0;
	S.percent = 0;
	S.nin = 0;
	S.sent = false;
	if (pipe2(in, O_CLOEXEC) || pipe2(out, O_CLOEXEC)) {
		return;
	}
	S.pid = fork();
	if (S.pid == 0) {
		dup2(in[0], 0);
		dup2(out[1], 1);
		setsid(); /* sudo must not find a terminal to ask on */
		if (getenv("PINX_INSTALL")) { /* a test */
			execlp(worker(), worker(), S.disks[S.pick].name,
				S.disks[S.pick].size, (char *)NULL);
		}
		execlp("sudo", "sudo", "-S", "-k", "-p", "", "/usr/local/bin/pinkbuntu-install",
			S.disks[S.pick].name, S.disks[S.pick].size, (char *)NULL);
		_exit(127);
	}
	close(in[0]);
	close(out[1]);
	dprintf(in[1], "%s\n", S.pass);
	close(in[1]);
	explicit_bzero(S.pass, sizeof(S.pass));
	S.fd = out[0];
	S.page = WORK;
	snprintf(S.say, sizeof(S.say), "Starting");
}

static void on_line(char *l) {
	if (*l == 'P') {
		char *text;
		S.percent = (int)strtol(l + 1, &text, 10);
		S.percent = S.percent < 0 ? 0 : S.percent > 100 ? 100 : S.percent;
		snprintf(S.say, sizeof(S.say), "%s", text + (*text == ' '));
	} else if (*l == 'E') {
		snprintf(S.say, sizeof(S.say), "%s", l + 1 + (l[1] == ' '));
		S.page = FAILED;
	} else if (!strcmp(l, "OK")) {
		S.page = DONE;
	}
	S.sent = true;
	S.dirty = true;
}

static void on_words(void) {
	char buf[512];
	ssize_t got = read(S.fd, buf, sizeof(buf));
	for (ssize_t i = 0; i < got; i++) {
		if (buf[i] == '\n') {
			S.in[S.nin] = 0;
			S.nin = 0;
			on_line(S.in);
		} else if (S.nin < sizeof(S.in) - 1) {
			S.in[S.nin++] = buf[i];
		}
	}
	if (got > 0) {
		return;
	}
	close(S.fd);
	S.fd = -1;
	waitpid(S.pid, NULL, 0);
	if (S.page == WORK) {
		/* not one word: sudo did not let it start */
		S.page = S.sent ? FAILED : CONFIRM;
		snprintf(S.say, sizeof(S.say), "%s", S.sent ?
			"It stopped halfway. That disk is not usable now." :
			"That password is not right, or you may not install.");
	}
	S.dirty = true;
}

/* ---- input ---- */

static void press(int button) { /* 0 is the main one */
	S.say[0] = 0;
	S.dirty = true;
	if (S.page == PICK) {
		if (button == 0) {
			S.page = CONFIRM;
		} else {
			look_for_disks();
		}
	} else if (S.page == CONFIRM) {
		if (button == 0) {
			begin();
		} else {
			explicit_bzero(S.pass, sizeof(S.pass));
			S.page = PICK;
		}
	} else if (S.page == DONE) {
		if (button == 0 && system("systemctl poweroff") != 0) {
			snprintf(S.say, sizeof(S.say), "Could not shut down.");
		}
		exit(0);
	} else if (S.page == FAILED) {
		look_for_disks();
		S.page = PICK;
	}
}

static void choose(int i) {
	if (i >= 0 && i < S.n) {
		S.say[0] = 0;
		if (S.disks[i].fits) {
			S.pick = i;
		} else {
			snprintf(S.say, sizeof(S.say), "That disk is too small.");
		}
		S.scroll = i < S.scroll ? i : i >= S.scroll + ROWS ? i - ROWS + 1 :
			S.scroll;
		S.dirty = true;
	}
}

static void on_key(XKeyEvent *e) {
	char c[16];
	KeySym k;
	int n = XLookupString(e, c, sizeof(c), &k, NULL);
	struct button b[2];
	if (k == XK_Return || k == XK_KP_Enter) {
		if (buttons(b) && b[0].on) {
			press(0);
		}
	} else if (k == XK_Escape) {
		if (S.page == CONFIRM) {
			press(1);
		}
	} else if (S.page == PICK && (k == XK_Down || k == XK_Up)) {
		int step = k == XK_Down ? 1 : -1, i = S.pick < 0 && step < 0 ? S.n :
			S.pick;
		do {
			i += step;
		} while (i >= 0 && i < S.n && !S.disks[i].fits);
		choose(i);
	} else if (S.page == CONFIRM) {
		size_t len = strlen(S.pass);
		if (k == XK_BackSpace) {
			S.pass[len ? len - 1 : 0] = 0;
		} else if (n == 1 && c[0] >= 32 && c[0] < 127 &&
				len < sizeof(S.pass) - 1 &&
				!(e->state & (ControlMask | Mod1Mask))) {
			S.pass[len] = c[0];
			S.pass[len + 1] = 0;
		}
		S.dirty = true;
	}
}

static void on_click(XButtonEvent *e) {
	if (S.page == PICK && (e->button == Button4 || e->button == Button5)) {
		int s = S.scroll + (e->button == Button5 ? 1 : -1);
		if (s >= 0 && s + ROWS <= S.n) {
			S.scroll = s;
			S.dirty = true;
		}
		return;
	}
	if (e->button != Button1) {
		return;
	}
	struct button b[2];
	int n = buttons(b), x = W - 20;
	for (int i = 0; i < n; i++) {
		int w = button_w(&b[i]);
		x -= w;
		if (e->x >= x && e->x < x + w && e->y >= H - 42 && e->y < H - 16) {
			if (b[i].on) {
				press(i);
			}
			return;
		}
		x -= 10;
	}
	if (S.page == PICK && e->x >= 20 && e->x < W - 20 && e->y > LIST_Y &&
			e->y <= LIST_Y + ROWS * ROW) {
		choose((e->y - LIST_Y - 1) / ROW + S.scroll);
	}
}

int main(void) {
	S.d = XOpenDisplay(NULL);
	if (!S.d) {
		fputs("pinx-install: no X display\n", stderr);
		return 1;
	}
	signal(SIGPIPE, SIG_IGN);
	paint_init(S.d);
	S.win = XCreateSimpleWindow(S.d, DefaultRootWindow(S.d), 0, 0, W, H, 0, 0,
		pixel(COL_PANEL));
	XStoreName(S.d, S.win, "Install to Disk");
	XSizeHints h = { .flags = PMinSize | PMaxSize, .min_width = W,
		.max_width = W, .min_height = H, .max_height = H };
	XSetWMNormalHints(S.d, S.win, &h);
	S.del = XInternAtom(S.d, "WM_DELETE_WINDOW", False);
	XSetWMProtocols(S.d, S.win, &S.del, 1);
	XSelectInput(S.d, S.win, KeyPressMask | ButtonPressMask | ExposureMask);
	look_for_disks();
	draw();
	XMapRaised(S.d, S.win);
	for (;;) {
		while (XPending(S.d)) {
			XEvent e;
			XNextEvent(S.d, &e);
			if (e.type == KeyPress) {
				on_key(&e.xkey);
			} else if (e.type == ButtonPress) {
				on_click(&e.xbutton);
			} else if (e.type == Expose) {
				S.dirty = true;
			} else if (e.type == MappingNotify) {
				XRefreshKeyboardMapping(&e.xmapping);
			} else if (e.type == ClientMessage &&
					(Atom)e.xclient.data.l[0] == S.del && S.page != WORK) {
				return 0; /* while it works, closing would only hide it */
			}
		}
		if (S.dirty) {
			draw();
		}
		struct pollfd p[] = { { ConnectionNumber(S.d), POLLIN, 0 },
			{ S.fd, POLLIN, 0 } };
		poll(p, 2, -1);
		if (S.fd >= 0 && p[1].revents) {
			on_words();
		}
	}
}
