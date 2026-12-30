/*
 * pinx: a small X11 window manager with a classic two-panel desktop.
 *
 * Made for very old PCs: there is no compositor, and pictures (panels, title
 * bars, wallpaper) live in the X server as window backgrounds, so uncovering
 * a window costs this program nothing.
 */
#define _GNU_SOURCE
#include <X11/XKBlib.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/cursorfont.h>
#include <X11/extensions/Xrandr.h>
#include <X11/extensions/shape.h>
#include <X11/keysym.h>
#include <errno.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "draw.h"
#include "menu.h"
#include "panel.h"
#include "paint-x11.h"

#define NWS 4
#define MAXC 256
#define WS_W 24
#define ALT Mod1Mask
#define SUPER Mod4Mask
#define MODS (ShiftMask | ControlMask | ALT | SUPER)

enum { LEFT = 1, RIGHT = 2, TOP = 4, BOTTOM = 8 };

struct box {
	int x, y, w, h;
};

struct client {
	Window win, frame, title, grip;
	Window parent; /* WM_TRANSIENT_FOR */
	struct box g; /* frame position, content size */
	struct box saved;
	int ws, minw, minh, incw, inch, basew, baseh;
	int skip_unmap; /* UnmapNotify events that we caused */
	bool minimized, maximized, fullscreen, bare, fixed;
	bool can_delete, take_focus, no_input;
	int drawn_w;
	bool drawn_active;
	char *name;
};

enum atom {
	WM_PROTOCOLS, WM_DELETE_WINDOW, WM_TAKE_FOCUS, WM_STATE, WM_CHANGE_STATE,
	UTF8_STRING, MOTIF_HINTS, ROOT_PIXMAP, NET_SUPPORTED, NET_CHECK, NET_WM_NAME,
	NET_ACTIVE, NET_CLIENTS, NET_STACKING, NET_NDESKTOPS, NET_DESKTOP,
	NET_WORKAREA, NET_CLOSE, NET_MOVERESIZE, NET_EXTENTS, NET_WM_DESKTOP,
	NET_STATE, NET_FULLSCREEN, NET_MAX_H, NET_MAX_V, NET_HIDDEN, NET_TYPE,
	NET_DOCK, NET_DESKTOP_TYPE, NET_SPLASH, ATOM_COUNT
};
static char *atom_names[ATOM_COUNT] = {
	"WM_PROTOCOLS", "WM_DELETE_WINDOW", "WM_TAKE_FOCUS", "WM_STATE",
	"WM_CHANGE_STATE", "UTF8_STRING", "_MOTIF_WM_HINTS", "_XROOTPMAP_ID",
	"_NET_SUPPORTED", "_NET_SUPPORTING_WM_CHECK", "_NET_WM_NAME",
	"_NET_ACTIVE_WINDOW", "_NET_CLIENT_LIST", "_NET_CLIENT_LIST_STACKING",
	"_NET_NUMBER_OF_DESKTOPS", "_NET_CURRENT_DESKTOP", "_NET_WORKAREA",
	"_NET_CLOSE_WINDOW", "_NET_WM_MOVERESIZE", "_NET_FRAME_EXTENTS",
	"_NET_WM_DESKTOP", "_NET_WM_STATE", "_NET_WM_STATE_FULLSCREEN",
	"_NET_WM_STATE_MAXIMIZED_HORZ", "_NET_WM_STATE_MAXIMIZED_VERT",
	"_NET_WM_STATE_HIDDEN", "_NET_WM_WINDOW_TYPE", "_NET_WM_WINDOW_TYPE_DOCK",
	"_NET_WM_WINDOW_TYPE_DESKTOP", "_NET_WM_WINDOW_TYPE_SPLASH"
};

enum mode { M_NONE, M_MOVE, M_RESIZE };

static struct {
	Display *dpy;
	Window root, check, top, bottom;
	Atom a[ATOM_COUNT];
	Cursor cur[11]; /* by edge bits */
	int randr;
	unsigned numlock;
	struct box screen;
	int rootw, rooth;
	Pixmap wall;

	struct client *mru[MAXC], *task[MAXC]; /* focus order; window list order */
	int n;
	struct client *focus, *cycling;
	int ws;
	bool dirty; /* panels need painting */
	bool no_power, quit;
	int code;
	Time now;

	enum mode mode;
	struct client *grab;
	int grab_x, grab_y, edges;
	struct box grab_box;
	Time click;
	struct client *click_c;

	struct top bar;
	int menu_open;
	struct menu *menus[2];
	struct client *shown_task[MAXC];
	int ntasks, task_x, task_w, ws_x;
} S;

static volatile sig_atomic_t stop;

/* ---- helpers ---- */

static int starting; /* set while claiming the screen */

static int on_xerror(Display *d, XErrorEvent *e) {
	(void)d;
	if (starting && e->error_code == BadAccess) {
		fprintf(stderr, "pinx: another window manager is running\n");
		exit(4);
	}
	/* Windows can vanish at any moment, so errors about them are normal. */
	if (e->error_code != BadWindow && e->error_code != BadDrawable &&
			e->error_code != BadMatch && e->error_code != BadAccess) {
		char msg[128];
		XGetErrorText(d, e->error_code, msg, sizeof(msg));
		fprintf(stderr, "pinx: X error: %s (request %d)\n", msg,
			e->request_code);
	}
	return 0;
}

static void on_signal(int sig) {
	(void)sig;
	stop = 1;
}

static void spawn(const char *cmd, bool in_term) {
	pid_t pid = fork();
	if (pid == 0) {
		close(ConnectionNumber(S.dpy));
		setsid();
		if (fork() == 0) { /* second fork: init reaps the program */
			if (!in_term) {
				execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
			} else {
				const char *own = getenv("PINX_TERMINAL");
				const char *try[] = { own ? own : "pinx-term",
					"x-terminal-emulator", "xterm" };
				for (int i = 0; i < 3; i++) {
					if (cmd) {
						execlp(try[i], try[i], "-e", "sh", "-c", cmd,
							(char *)NULL);
					} else {
						execlp(try[i], try[i], (char *)NULL);
					}
				}
			}
			_exit(127);
		}
		_exit(0);
	} else if (pid > 0) {
		waitpid(pid, NULL, 0);
	}
}

static unsigned long *get_prop(Window w, Atom prop, Atom type,
		unsigned long *n) {
	Atom got;
	int fmt;
	unsigned long left;
	unsigned char *data = NULL;
	*n = 0;
	if (XGetWindowProperty(S.dpy, w, prop, 0, 1024, False, type, &got, &fmt, n,
			&left, &data) != Success || fmt != 32 || !*n) {
		if (data) {
			XFree(data);
		}
		*n = 0;
		return NULL;
	}
	return (unsigned long *)data;
}

static void set_prop(Window w, enum atom prop, Atom type, const void *data,
		int n) {
	XChangeProperty(S.dpy, w, S.a[prop], type, 32, PropModeReplace, data, n);
}

static bool has_atom(Window w, enum atom prop, enum atom value) {
	unsigned long n, *v = get_prop(w, S.a[prop], XA_ATOM, &n);
	bool found = false;
	for (unsigned long i = 0; i < n; i++) {
		found |= v[i] == S.a[value];
	}
	if (v) {
		XFree(v);
	}
	return found;
}

static void send_protocol(struct client *c, enum atom what) {
	XEvent e = { .xclient = { .type = ClientMessage, .window = c->win,
		.message_type = S.a[WM_PROTOCOLS], .format = 32,
		.data.l = { (long)S.a[what], (long)S.now } } };
	XSendEvent(S.dpy, c->win, False, NoEventMask, &e);
}

/* ---- geometry ---- */

static int title_h(struct client *c) {
	return c->bare || c->fullscreen ? 0 : TITLE_H;
}
static int border(struct client *c) {
	return c->bare || c->fullscreen || c->maximized ? 0 : 1;
}

static struct box work_area(void) {
	struct box b = S.screen;
	b.y += PANEL_H;
	b.h -= 2 * PANEL_H;
	return b;
}

static bool shown(struct client *c) {
	return c->ws == S.ws && !c->minimized;
}

/* ---- panels ---- */

static void draw_top(void) {
	cairo_t *cr = paint_begin(S.screen.w, PANEL_H);
	panel_draw_top(cr, S.screen.w, S.menu_open, &S.bar);
	paint_end(cr, S.top);
}

static void draw_bottom(void) {
	int w = S.screen.w, busy[NWS] = { 0 };
	cairo_t *cr = paint_begin(w, PANEL_H);
	cairo_rectangle(cr, 0, 0, w, PANEL_H);
	fill_bar(cr, w, PANEL_H);
	set_col(cr, COL_LINE);
	cairo_rectangle(cr, 0, 0, w, 1);
	cairo_fill(cr);

	/* show desktop */
	set_col(cr, COL_TEXT);
	cairo_set_line_width(cr, 1.5);
	cairo_rectangle(cr, 7, 6.5, 14, 10);
	cairo_stroke(cr);
	set_col(cr, COL_ACCENT);
	cairo_rectangle(cr, 10, 19, 8, 1.5);
	cairo_fill(cr);

	S.ws_x = w - NWS * WS_W - 8;
	S.task_x = 30;
	S.ntasks = 0;
	for (int i = 0; i < S.n; i++) {
		busy[S.task[i]->ws]++;
		if (S.task[i]->ws == S.ws) {
			S.shown_task[S.ntasks++] = S.task[i];
		}
	}
	S.task_w = S.ntasks ? (S.ws_x - S.task_x - 10) / S.ntasks : 0;
	S.task_w = S.task_w > 180 ? 180 : S.task_w;
	cairo_set_line_width(cr, 1);
	for (int i = 0; i < S.ntasks; i++) {
		struct client *c = S.shown_task[i];
		int x = S.task_x + i * S.task_w;
		bool act = c == S.focus;
		set_col(cr, act ? COL_BUTTON : COL_PANEL_TOP);
		cairo_rectangle(cr, x + .5, 3.5, S.task_w - 4, PANEL_H - 6);
		cairo_fill_preserve(cr);
		set_col(cr, act ? COL_ACCENT : COL_LINE);
		cairo_stroke(cr);
		char *label = NULL;
		if (asprintf(&label, c->minimized ? "[%s]" : "%s", c->name) >= 0) {
			text(cr, x + 8, PANEL_H / 2.0 + .5, S.task_w - 18,
				c->minimized ? COL_TEXT_DIM : COL_TEXT, false, label);
			free(label);
		}
	}
	for (int i = 0; i < NWS; i++) {
		int x = S.ws_x + i * WS_W;
		set_col(cr, i == S.ws ? COL_ACCENT : COL_PANEL_TOP);
		cairo_rectangle(cr, x + .5, 4.5, WS_W - 3, PANEL_H - 9);
		cairo_fill_preserve(cr);
		set_col(cr, COL_LINE);
		cairo_stroke(cr);
		if (busy[i]) {
			set_col(cr, COL_TEXT);
			cairo_rectangle(cr, x + 6.5, 9.5, 9, 6);
			cairo_stroke(cr);
		}
	}
	paint_end(cr, S.bottom);
}

static void redraw_panels(void) {
	S.dirty = true; /* done once per loop turn */
}

/* ---- frames ---- */

static unsigned long pixel(uint32_t rgb) {
	XColor c = { .red = (rgb >> 16 & 255) * 257, .green = (rgb >> 8 & 255) * 257,
		.blue = (rgb & 255) * 257, .flags = DoRed | DoGreen | DoBlue };
	XAllocColor(S.dpy, DefaultColormap(S.dpy, DefaultScreen(S.dpy)), &c);
	return c.pixel;
}

static void draw_title(struct client *c, int w) {
	bool act = c == S.focus;
	c->drawn_w = w;
	c->drawn_active = act;
	cairo_t *cr = paint_begin(w, TITLE_H);
	set_col(cr, act ? COL_ACCENT : COL_LINE);
	cairo_paint(cr);
	cairo_save(cr);
	cairo_translate(cr, 1, 1);
	double r = c->maximized ? 0 : 6;
	round_top(cr, w - 2, TITLE_H, r);
	fill_bar(cr, w - 2, TITLE_H - 1);
	cairo_restore(cr);
	for (int i = 0; i < 3; i++) { /* close, minimize, maximize */
		double cx = 14 + i * 19, cy = 13;
		cairo_new_path(cr);
		cairo_arc(cr, cx, cy, 7, 0, 2 * M_PI);
		set_col(cr, i == 0 && act ? COL_ACCENT : COL_BUTTON);
		cairo_fill(cr);
		set_col(cr, act && !(i == 2 && c->fixed) ? 0xFFFFFF : COL_TEXT_DIM);
		cairo_set_line_width(cr, 1.4);
		if (i == 0) {
			cairo_move_to(cr, cx - 2.6, cy - 2.6);
			cairo_line_to(cr, cx + 2.6, cy + 2.6);
			cairo_move_to(cr, cx + 2.6, cy - 2.6);
			cairo_line_to(cr, cx - 2.6, cy + 2.6);
		} else if (i == 1) {
			cairo_move_to(cr, cx - 3, cy);
			cairo_line_to(cr, cx + 3, cy);
		} else {
			cairo_rectangle(cr, cx - 2.7, cy - 2.7, 5.4, 5.4);
		}
		cairo_stroke(cr);
	}
	text(cr, 68, 13, w - 78, act ? 0xFFFFFF : COL_TEXT_DIM, true, c->name);
	paint_end(cr, c->title);
}

/* Rounded top corners, cut with the shape extension like in the old days. */
static void shape_frame(struct client *c, int fw, int fh) {
	if (c->maximized || c->fullscreen || c->bare) {
		XShapeCombineMask(S.dpy, c->frame, ShapeBounding, 0, 0, None, ShapeSet);
		return;
	}
	static const int cut[] = { 5, 3, 2, 1, 1 };
	XRectangle r[6];
	for (int i = 0; i < 5; i++) {
		r[i] = (XRectangle){ cut[i], i, fw - 2 * cut[i], 1 };
	}
	r[5] = (XRectangle){ 0, 5, fw, fh - 5 };
	XShapeCombineRectangles(S.dpy, c->frame, ShapeBounding, 0, 0, r, 6, ShapeSet,
		YXBanded);
}

static void tell_place(struct client *c) {
	XEvent e = { .xconfigure = { .type = ConfigureNotify, .event = c->win,
		.window = c->win, .x = c->g.x + border(c), .y = c->g.y + title_h(c),
		.width = c->g.w, .height = c->g.h } };
	XSendEvent(S.dpy, c->win, False, StructureNotifyMask, &e);
}

static void move_frame(struct client *c) {
	XMoveWindow(S.dpy, c->frame, c->g.x, c->g.y);
	if (!c->bare) {
		XMoveWindow(S.dpy, c->grip, c->g.x - GRIP, c->g.y - GRIP);
	}
}

/* Put frame, title and content where c->g says. */
static void layout(struct client *c) {
	int b = border(c), t = title_h(c);
	int fw = c->g.w + 2 * b, fh = c->g.h + t + b;
	XMoveResizeWindow(S.dpy, c->frame, c->g.x, c->g.y, fw, fh);
	XMoveResizeWindow(S.dpy, c->win, b, t, c->g.w, c->g.h);
	if (t) {
		XResizeWindow(S.dpy, c->title, fw, TITLE_H);
		XMapWindow(S.dpy, c->title);
		if (c->drawn_w != fw || c->drawn_active != (c == S.focus)) {
			draw_title(c, fw);
		}
	} else {
		XUnmapWindow(S.dpy, c->title);
	}
	if (!c->bare) {
		XMoveResizeWindow(S.dpy, c->grip, c->g.x - GRIP, c->g.y - GRIP,
			fw + 2 * GRIP, fh + 2 * GRIP);
	}
	shape_frame(c, fw, fh);
	tell_place(c);
	long ext[4] = { b, b, t, b };
	set_prop(c->win, NET_EXTENTS, XA_CARDINAL, ext, 4);
}

static void recolor(struct client *c) {
	bool act = c == S.focus;
	XSetWindowBackground(S.dpy, c->frame, pixel(act ? COL_ACCENT : COL_LINE));
	XClearWindow(S.dpy, c->frame);
	if (title_h(c)) {
		draw_title(c, c->g.w + 2 * border(c));
	}
}

static void view_show(struct client *c) {
	if (shown(c)) {
		if (!c->bare && !c->maximized && !c->fullscreen && !c->fixed) {
			XMapWindow(S.dpy, c->grip);
		} else {
			XUnmapWindow(S.dpy, c->grip);
		}
		XMapWindow(S.dpy, c->frame);
	} else {
		XUnmapWindow(S.dpy, c->grip);
		XUnmapWindow(S.dpy, c->frame);
	}
}

/* Raise, but keep the panels above everything except fullscreen windows. */
static void raise_client(struct client *c) {
	if (c->fullscreen) {
		XRaiseWindow(S.dpy, c->frame);
	} else {
		XWindowChanges wc = { .sibling = S.bottom, .stack_mode = Below };
		XConfigureWindow(S.dpy, c->frame, CWSibling | CWStackMode, &wc);
	}
	XWindowChanges wc = { .sibling = c->frame, .stack_mode = Below };
	XConfigureWindow(S.dpy, c->grip, CWSibling | CWStackMode, &wc);
	for (int i = 0; i < S.n; i++) { /* dialogs stay above their window */
		if (S.mru[i]->parent == c->win && S.mru[i] != c) {
			raise_client(S.mru[i]);
		}
	}
}

/* ---- telling programs about state ---- */

static void publish_clients(void) {
	Window order[MAXC], stack[MAXC];
	for (int i = 0; i < S.n; i++) {
		order[i] = S.task[i]->win;
		stack[S.n - 1 - i] = S.mru[i]->win;
	}
	set_prop(S.root, NET_CLIENTS, XA_WINDOW, order, S.n);
	set_prop(S.root, NET_STACKING, XA_WINDOW, stack, S.n);
}

static void publish_state(struct client *c) {
	Atom st[4];
	int n = 0;
	if (c->fullscreen) {
		st[n++] = S.a[NET_FULLSCREEN];
	}
	if (c->maximized) {
		st[n++] = S.a[NET_MAX_H];
		st[n++] = S.a[NET_MAX_V];
	}
	if (c->minimized) {
		st[n++] = S.a[NET_HIDDEN];
	}
	set_prop(c->win, NET_STATE, XA_ATOM, st, n);
	long wm[2] = { c->minimized ? IconicState : NormalState, None };
	set_prop(c->win, WM_STATE, S.a[WM_STATE], wm, 2);
	long ws = c->ws;
	set_prop(c->win, NET_WM_DESKTOP, XA_CARDINAL, &ws, 1);
}

/* ---- focus and window actions ---- */

static struct client *find(Window w) {
	for (int i = 0; i < S.n; i++) {
		struct client *c = S.mru[i];
		if (c->win == w || c->frame == w || c->title == w || c->grip == w) {
			return c;
		}
	}
	return NULL;
}

/*
 * Every click comes to us first, then goes on to the program. That holds for
 * the active window too: if a program took the keyboard behind our back, a
 * click must still bring it to the window that was clicked. The active window
 * gets its scroll wheel directly.
 */
static void grab_buttons(struct client *c, bool focused) {
	XUngrabButton(S.dpy, AnyButton, AnyModifier, c->win);
	for (int b = focused ? Button1 : AnyButton;
			b <= (focused ? Button3 : AnyButton); b++) {
		XGrabButton(S.dpy, b, AnyModifier, c->win, False, ButtonPressMask,
			GrabModeSync, GrabModeAsync, None, None);
	}
}

static Bool is_time(Display *d, XEvent *e, XPointer arg) {
	(void)d;
	(void)arg;
	return e->type == PropertyNotify && e->xproperty.window == S.check;
}

static void give_keyboard(struct client *c) {
	if (!c->no_input) {
		XSetInputFocus(S.dpy, c->win, RevertToPointerRoot, CurrentTime);
	}
	if (c->take_focus) {
		if (!S.now) {
			/* Time 0 would mean "whenever you get to it": a slow program could
			 * then take the keyboard long after another window got it. */
			XEvent e;
			set_prop(S.check, NET_CHECK, XA_WINDOW, &S.check, 1);
			XIfEvent(S.dpy, &e, is_time, NULL);
			S.now = e.xproperty.time;
		}
		send_protocol(c, WM_TAKE_FOCUS);
	}
}

static void focus_client(struct client *c, bool reorder) {
	struct client *old = S.focus;
	if (c) {
		raise_client(c);
		if (reorder) {
			int i = 0;
			while (S.mru[i] != c) {
				i++;
			}
			memmove(S.mru + 1, S.mru, i * sizeof(c));
			S.mru[0] = c;
			publish_clients();
		}
	}
	if (old != c) {
		S.focus = c;
		if (old) {
			recolor(old);
			grab_buttons(old, false);
		}
		if (c) {
			recolor(c);
			grab_buttons(c, true);
		}
		redraw_panels();
	}
	Window w = c ? c->win : None;
	if (!c) {
		XSetInputFocus(S.dpy, S.check, RevertToPointerRoot, CurrentTime);
	} else {
		give_keyboard(c);
	}
	set_prop(S.root, NET_ACTIVE, XA_WINDOW, &w, 1);
}

static void focus_next_best(void) {
	for (int i = 0; i < S.n; i++) {
		if (shown(S.mru[i])) {
			focus_client(S.mru[i], true);
			return;
		}
	}
	focus_client(NULL, false);
}

static void set_minimized(struct client *c, bool on) {
	c->minimized = on;
	view_show(c);
	publish_state(c);
	if (!on) {
		focus_client(c, true);
	} else if (S.focus == c) {
		focus_next_best();
	}
	redraw_panels();
}

static void apply_state(struct client *c) {
	struct box a = work_area();
	if (c->fullscreen) {
		c->g = S.screen;
	} else if (c->maximized) {
		c->g = (struct box){ a.x, a.y, a.w, a.h - title_h(c) };
	} else {
		c->g = c->saved;
	}
	c->drawn_w = 0;
	layout(c);
	view_show(c);
	raise_client(c);
	publish_state(c);
}

static void set_maximized(struct client *c, bool on) {
	if (c->maximized == on || (on && c->fixed)) {
		return;
	}
	if (!c->maximized && !c->fullscreen) {
		c->saved = c->g;
	}
	c->maximized = on;
	apply_state(c);
}

static void set_fullscreen(struct client *c, bool on) {
	if (c->fullscreen == on) {
		return;
	}
	if (!c->maximized && !c->fullscreen) {
		c->saved = c->g;
	}
	c->fullscreen = on;
	apply_state(c);
}

static void close_client(struct client *c) {
	if (c->can_delete) {
		send_protocol(c, WM_DELETE_WINDOW);
	} else {
		XKillClient(S.dpy, c->win);
	}
}

static void set_workspace(int n) {
	if (n < 0 || n >= NWS || n == S.ws) {
		return;
	}
	S.ws = n;
	/* Show the new windows first, so the wallpaper does not flash. */
	for (int i = S.n - 1; i >= 0; i--) {
		if (shown(S.mru[i])) {
			view_show(S.mru[i]);
		}
	}
	for (int i = 0; i < S.n; i++) {
		if (!shown(S.mru[i])) {
			view_show(S.mru[i]);
		}
	}
	long v = n;
	set_prop(S.root, NET_DESKTOP, XA_CARDINAL, &v, 1);
	focus_next_best();
	redraw_panels();
}

static void send_to_workspace(struct client *c, int n) {
	if (c && n >= 0 && n < NWS) {
		c->ws = n;
		publish_state(c);
		set_workspace(n);
		focus_client(c, true);
	}
}

static void show_desktop(void) {
	bool any = false;
	for (int i = 0; i < S.n; i++) {
		any |= shown(S.mru[i]);
	}
	for (int i = 0; i < S.n; i++) {
		struct client *c = S.mru[i];
		if (c->ws == S.ws && c->minimized != any) {
			c->minimized = any;
			view_show(c);
			publish_state(c);
		}
	}
	focus_next_best();
	redraw_panels();
}

/* ---- moving and resizing with the mouse ---- */

static void begin_grab(struct client *c, enum mode mode, int edges, int x,
		int y) {
	if (c->fullscreen || (mode == M_RESIZE && (c->maximized || c->fixed))) {
		return;
	}
	if (XGrabPointer(S.dpy, S.root, False,
			ButtonReleaseMask | PointerMotionMask, GrabModeAsync, GrabModeAsync,
			None, mode == M_MOVE ? None : S.cur[edges], CurrentTime)
			!= GrabSuccess) {
		return;
	}
	/* A quick click may be over already; its release will not come again. */
	Window r, w;
	int rx, ry, wx, wy;
	unsigned held = 0;
	XQueryPointer(S.dpy, S.root, &r, &w, &rx, &ry, &wx, &wy, &held);
	if (!(held & (Button1Mask | Button2Mask | Button3Mask))) {
		XUngrabPointer(S.dpy, CurrentTime);
		return;
	}
	S.mode = mode;
	S.grab = c;
	S.edges = edges;
	S.grab_x = x;
	S.grab_y = y;
	S.grab_box = c->g;
}

static void end_grab(void) {
	XUngrabPointer(S.dpy, CurrentTime);
	if (S.grab) {
		tell_place(S.grab);
	}
	S.mode = M_NONE;
	S.grab = NULL;
}

/* Smallest size and size steps the program asked for (terminals do). */
static void fit_size(struct client *c, int *w, int *h) {
	int minw = c->minw > 60 ? c->minw : 60, minh = c->minh > 20 ? c->minh : 20;
	*w = *w < minw ? minw : *w;
	*h = *h < minh ? minh : *h;
	if (c->incw > 1) {
		*w -= (*w - c->basew) % c->incw;
	}
	if (c->inch > 1) {
		*h -= (*h - c->baseh) % c->inch;
	}
}

static void grab_motion(int x, int y) {
	struct client *c = S.grab;
	int dx = x - S.grab_x, dy = y - S.grab_y;
	if (S.mode == M_MOVE) {
		struct box a = work_area();
		if (c->maximized) { /* a real drag pulls it loose, a click does not */
			if (abs(dx) + abs(dy) < 8) {
				return;
			}
			c->saved.x = S.grab_x - c->saved.w * (S.grab_x - c->g.x) / c->g.w;
			c->saved.y = c->g.y;
			c->maximized = false;
			apply_state(c);
			S.grab_box = c->g;
		}
		c->g.x = S.grab_box.x + dx;
		c->g.y = S.grab_box.y + dy;
		c->g.y = c->g.y < a.y ? a.y : c->g.y;
		if (c->g.y > a.y + a.h - TITLE_H) { /* keep the title reachable */
			c->g.y = a.y + a.h - TITLE_H;
		}
		move_frame(c);
		return;
	}
	struct box g = S.grab_box;
	int w = g.w + (S.edges & RIGHT ? dx : S.edges & LEFT ? -dx : 0);
	int h = g.h + (S.edges & BOTTOM ? dy : S.edges & TOP ? -dy : 0);
	fit_size(c, &w, &h);
	if (w == c->g.w && h == c->g.h) {
		return;
	}
	c->g.x = S.edges & LEFT ? g.x + g.w - w : g.x;
	c->g.y = S.edges & TOP ? g.y + g.h - h : g.y;
	c->g.w = w;
	c->g.h = h;
	layout(c);
}

static int edges_at(struct client *c, int x, int y) {
	int fw = c->g.w + 2 * border(c), fh = c->g.h + title_h(c) + border(c);
	int k = 14, e = 0;
	x -= c->g.x;
	y -= c->g.y;
	if (c->maximized || c->fullscreen || c->fixed || c->bare ||
			(x >= 1 && y >= 1 && x < fw - 1 && y < fh - 1)) {
		return 0;
	}
	e |= x < k ? LEFT : x >= fw - k ? RIGHT : 0;
	e |= y < k ? TOP : y >= fh - k ? BOTTOM : 0;
	return e;
}

/* ---- taking over windows ---- */

static void read_name(struct client *c) {
	Atom type;
	int fmt;
	unsigned long n, left;
	unsigned char *d = NULL;
	free(c->name);
	c->name = NULL;
	if (XGetWindowProperty(S.dpy, c->win, S.a[NET_WM_NAME], 0, 256, False,
			S.a[UTF8_STRING], &type, &fmt, &n, &left, &d) == Success && d && n) {
		c->name = strndup((char *)d, n);
	}
	if (d) {
		XFree(d);
	}
	XTextProperty tp;
	if (!c->name && XGetWMName(S.dpy, c->win, &tp) && tp.value) {
		char **list = NULL;
		int count = 0;
		if (Xutf8TextPropertyToTextList(S.dpy, &tp, &list, &count) >= 0 &&
				count > 0) {
			c->name = strdup(list[0]);
		}
		if (list) {
			XFreeStringList(list);
		}
		XFree(tp.value);
	}
	if (!c->name || !*c->name) {
		free(c->name);
		c->name = strdup("Window");
	}
}

static void read_hints(struct client *c) {
	XSizeHints h = { 0 };
	long got;
	c->minw = c->minh = c->basew = c->baseh = c->incw = c->inch = 0;
	c->fixed = false;
	if (XGetWMNormalHints(S.dpy, c->win, &h, &got)) {
		if (h.flags & PMinSize) {
			c->minw = h.min_width;
			c->minh = h.min_height;
		}
		if (h.flags & PBaseSize) {
			c->basew = h.base_width;
			c->baseh = h.base_height;
		}
		if (h.flags & PResizeInc) {
			c->incw = h.width_inc;
			c->inch = h.height_inc;
		}
		c->fixed = (h.flags & PMinSize) && (h.flags & PMaxSize) &&
			h.min_width > 0 && h.min_width == h.max_width &&
			h.min_height == h.max_height;
	}
	XWMHints *wh = XGetWMHints(S.dpy, c->win);
	c->no_input = wh && (wh->flags & InputHint) && !wh->input;
	if (wh) {
		XFree(wh);
	}
	c->can_delete = c->take_focus = false;
	Atom *p = NULL;
	int n = 0;
	if (XGetWMProtocols(S.dpy, c->win, &p, &n)) {
		for (int i = 0; i < n; i++) {
			c->can_delete |= p[i] == S.a[WM_DELETE_WINDOW];
			c->take_focus |= p[i] == S.a[WM_TAKE_FOCUS];
		}
		XFree(p);
	}
	/* Programs that draw their own title bar turn ours off this way. */
	unsigned long k, *m = get_prop(c->win, S.a[MOTIF_HINTS], S.a[MOTIF_HINTS],
		&k);
	c->bare = (m && k >= 3 && (m[0] & 2) && m[2] == 0) ||
		has_atom(c->win, NET_TYPE, NET_SPLASH);
	if (m) {
		XFree(m);
	}
}

/* Small screens: no window may grow past the room between the panels. */
static void limit_size(struct client *c) {
	struct box a = work_area();
	int b = border(c), t = title_h(c);
	int w = c->g.w > a.w - 2 * b ? a.w - 2 * b : c->g.w;
	int h = c->g.h > a.h - t - b ? a.h - t - b : c->g.h;
	if (!c->fixed && (w != c->g.w || h != c->g.h)) {
		fit_size(c, &w, &h);
		c->g.w = w;
		c->g.h = h;
	}
}

/* Moves a window so all of it shows; its title bar always does. */
static void into_view(struct client *c) {
	struct box a = work_area();
	int fw = c->g.w + 2 * border(c), fh = c->g.h + title_h(c) + border(c);
	if (c->g.x + fw > a.x + a.w) {
		c->g.x = a.x + a.w - fw;
	}
	if (c->g.y + fh > a.y + a.h) {
		c->g.y = a.y + a.h - fh;
	}
	c->g.x = c->g.x < a.x ? a.x : c->g.x;
	c->g.y = c->g.y < a.y ? a.y : c->g.y;
}

static void place(struct client *c, bool keep) {
	static int cascade;
	struct box a = work_area();
	int b = border(c), t = title_h(c);
	limit_size(c);
	int fw = c->g.w + 2 * b, fh = c->g.h + t + b;
	struct client *p = c->parent ? find(c->parent) : NULL;
	if (p) {
		c->g.x = p->g.x + (p->g.w - fw) / 2;
		c->g.y = p->g.y + (p->g.h - fh) / 2;
	} else if (!keep) {
		int off = c->bare ? 70 : (cascade++ % 6) * 28;
		c->g.x = a.x + (a.w - fw) / 2 + off - 70;
		c->g.y = a.y + (a.h - fh) / 2 + off - 70;
	}
	into_view(c);
}

static void manage(Window w, bool existing) {
	XWindowAttributes wa;
	if (find(w) || S.n >= MAXC || !XGetWindowAttributes(S.dpy, w, &wa) ||
			wa.override_redirect ||
			(existing && wa.map_state != IsViewable)) {
		return;
	}
	if (has_atom(w, NET_TYPE, NET_DOCK) ||
			has_atom(w, NET_TYPE, NET_DESKTOP_TYPE)) {
		XMapWindow(S.dpy, w); /* no frame, and it places itself */
		return;
	}
	struct client *c = calloc(1, sizeof(*c));
	if (!c) {
		return;
	}
	c->win = w;
	c->ws = S.ws;
	c->g = (struct box){ wa.x, wa.y, wa.width, wa.height };
	read_name(c);
	read_hints(c);
	if (!XGetTransientForHint(S.dpy, w, &c->parent) || c->parent == S.root) {
		c->parent = None;
	}
	struct client *p = c->parent ? find(c->parent) : NULL;
	if (p) {
		c->ws = p->ws;
	}
	XSizeHints h = { 0 };
	long got;
	bool user_place = XGetWMNormalHints(S.dpy, w, &h, &got) &&
		(h.flags & USPosition);
	place(c, existing || user_place);
	c->saved = c->g;

	XSetWindowAttributes at = { .override_redirect = True,
		.background_pixel = pixel(COL_LINE),
		.event_mask = SubstructureRedirectMask | SubstructureNotifyMask |
			ButtonPressMask };
	c->frame = XCreateWindow(S.dpy, S.root, c->g.x, c->g.y, 10, 10, 0,
		CopyFromParent, InputOutput, CopyFromParent,
		CWOverrideRedirect | CWBackPixel | CWEventMask, &at);
	c->title = XCreateSimpleWindow(S.dpy, c->frame, 0, 0, 10, TITLE_H, 0, 0,
		pixel(COL_PANEL_TOP));
	at.event_mask = ButtonPressMask | PointerMotionMask;
	c->grip = XCreateWindow(S.dpy, S.root, 0, 0, 10, 10, 0, 0, InputOnly,
		CopyFromParent, CWOverrideRedirect | CWEventMask, &at);

	memmove(S.mru + 1, S.mru, S.n * sizeof(c));
	S.mru[0] = c;
	S.task[S.n++] = c;

	XAddToSaveSet(S.dpy, w); /* the window survives if we do not */
	XSelectInput(S.dpy, w, PropertyChangeMask | FocusChangeMask);
	XSetWindowBorderWidth(S.dpy, w, 0);
	c->skip_unmap = wa.map_state != IsUnmapped;
	XReparentWindow(S.dpy, w, c->frame, border(c), title_h(c));
	c->fullscreen = has_atom(w, NET_STATE, NET_FULLSCREEN);
	c->maximized = !c->fixed && has_atom(w, NET_STATE, NET_MAX_H) &&
		has_atom(w, NET_STATE, NET_MAX_V);
	apply_state(c);
	XMapWindow(S.dpy, w);
	grab_buttons(c, false);
	if (shown(c)) {
		focus_client(c, true);
	}
	publish_clients();
	redraw_panels();
}

static void unmanage(struct client *c, bool alive) {
	int i = 0;
	while (S.mru[i] != c) {
		i++;
	}
	memmove(S.mru + i, S.mru + i + 1, (S.n - i - 1) * sizeof(c));
	i = 0;
	while (S.task[i] != c) {
		i++;
	}
	memmove(S.task + i, S.task + i + 1, (S.n - i - 1) * sizeof(c));
	S.n--;
	if (S.grab == c) {
		S.grab = NULL;
		end_grab();
	}
	S.click_c = S.click_c == c ? NULL : S.click_c;
	if (S.cycling == c) { /* closed during Alt+Tab: give the keyboard back */
		S.cycling = NULL;
		XUngrabKeyboard(S.dpy, CurrentTime);
	}
	S.ntasks = 0; /* the drawn window list may hold c */
	if (alive) {
		long wm[2] = { WithdrawnState, None };
		set_prop(c->win, WM_STATE, S.a[WM_STATE], wm, 2);
		XUngrabButton(S.dpy, AnyButton, AnyModifier, c->win);
		XSelectInput(S.dpy, c->win, NoEventMask);
		XReparentWindow(S.dpy, c->win, S.root, c->g.x, c->g.y);
		XRemoveFromSaveSet(S.dpy, c->win);
	}
	XDestroyWindow(S.dpy, c->frame);
	XDestroyWindow(S.dpy, c->grip);
	bool had = S.focus == c;
	free(c->name);
	free(c);
	if (had) {
		S.focus = NULL;
		focus_next_best();
	}
	publish_clients();
	redraw_panels();
}

/* ---- menus ---- */

static void draw_menu(struct menu *m) {
	int h = m->rows * MENU_ROW + 2;
	cairo_t *cr = paint_begin(m->w, h);
	set_col(cr, COL_LINE);
	cairo_paint(cr);
	set_col(cr, COL_MENU);
	cairo_rectangle(cr, 1, 1, m->w - 2, h - 2);
	cairo_fill(cr);
	for (int r = 0; r < m->rows; r++) {
		int i = r + m->scroll, y = 1 + r * MENU_ROW;
		struct item *it = &m->items[i];
		uint32_t col = COL_TEXT;
		if (i == m->hover) {
			set_col(cr, COL_ACCENT);
			cairo_rectangle(cr, 1, y, m->w - 2, MENU_ROW);
			cairo_fill(cr);
			col = 0xFFFFFF;
		}
		text(cr, 12, y + MENU_ROW / 2.0, m->w - 34, col, false, it->label);
		if (it->sub) {
			set_col(cr, col);
			cairo_move_to(cr, m->w - 14, y + 8);
			cairo_line_to(cr, m->w - 9, y + 12);
			cairo_line_to(cr, m->w - 14, y + 16);
			cairo_close_path(cr);
			cairo_fill(cr);
		}
	}
	paint_end(cr, m->win);
}

static Window plain_window(int x, int y, int w, int h, long events) {
	XSetWindowAttributes at = { .override_redirect = True,
		.background_pixel = pixel(COL_MENU), .event_mask = events };
	return XCreateWindow(S.dpy, S.root, x, y, w, h, 0, CopyFromParent,
		InputOutput, CopyFromParent,
		CWOverrideRedirect | CWBackPixel | CWEventMask, &at);
}

static void place_menu(struct menu *m, int x, int y) {
	struct box a = work_area();
	m->w = 150;
	for (int i = 0; i < m->n; i++) {
		int w = text_width(m->items[i].label, false) + 40;
		m->w = w > m->w ? w : m->w;
	}
	m->w = m->w > 340 ? 340 : m->w;
	int fit = (a.h - 2) / MENU_ROW;
	fit = fit < 1 ? 1 : fit;
	m->rows = m->n < fit ? m->n : fit;
	int h = m->rows * MENU_ROW + 2;
	y = y + h > a.y + a.h ? a.y + a.h - h : y;
	x = x + m->w > a.x + a.w ? a.x + a.w - m->w : x;
	m->x = x;
	m->y = y;
	m->scroll = 0;
	m->hover = -1;
	m->win = plain_window(x, y, m->w, h, 0);
	draw_menu(m);
	XMapRaised(S.dpy, m->win);
}

static void close_sub(void) {
	if (S.menus[1]) { /* owned by its parent item */
		XDestroyWindow(S.dpy, S.menus[1]->win);
		S.menus[1] = NULL;
	}
}

static void drop_menu(void) {
	if (S.menu_open >= 0) {
		close_sub();
		XDestroyWindow(S.dpy, S.menus[0]->win);
		menu_free(S.menus[0]);
		S.menus[0] = NULL;
		S.menu_open = -1;
		redraw_panels();
	}
}

static void close_menu(void) {
	if (S.menu_open >= 0) {
		drop_menu();
		XUngrabPointer(S.dpy, CurrentTime);
		XUngrabKeyboard(S.dpy, CurrentTime);
	}
}

static void open_menu(int which) {
	drop_menu();
	/* While a menu is open, every click and key comes here. */
	if (XGrabPointer(S.dpy, S.root, False, ButtonPressMask | PointerMotionMask,
			GrabModeAsync, GrabModeAsync, None, S.cur[0], CurrentTime)
			!= GrabSuccess ||
			XGrabKeyboard(S.dpy, S.root, False, GrabModeAsync, GrabModeAsync,
			CurrentTime) != GrabSuccess) {
		XUngrabPointer(S.dpy, CurrentTime);
		return;
	}
	S.menus[0] = menu_build(which, S.no_power);
	S.menu_open = which;
	place_menu(S.menus[0], S.screen.x + panel_menu_x(&S.bar, which), S.screen.y + PANEL_H);
	redraw_panels();
}

static void menu_hover(int level, int i) {
	struct menu *m = S.menus[level];
	if (m->hover == i) {
		return;
	}
	m->hover = i;
	if (i >= 0 && i < m->scroll) {
		m->scroll = i;
	} else if (i >= m->scroll + m->rows) {
		m->scroll = i - m->rows + 1;
	}
	draw_menu(m);
	if (level == 0) {
		close_sub();
		if (i >= 0 && m->items[i].sub) {
			S.menus[1] = m->items[i].sub;
			place_menu(S.menus[1], m->x + m->w - 1,
				m->y + (i - m->scroll) * MENU_ROW);
		}
	}
}

static void menu_activate(int level) {
	struct menu *m = S.menus[level];
	if (m->hover < 0 || m->items[m->hover].sub) {
		return;
	}
	struct item *it = &m->items[m->hover];
	enum action act = it->act;
	char *cmd = it->cmd ? strdup(it->cmd) : NULL;
	close_menu();
	if (act == ACT_LOGOUT) {
		if (cmd && system(cmd) != 0) { /* picks the mode to start next */
			fprintf(stderr, "pinx: could not switch mode\n");
		}
		S.quit = true;
	} else if (act == ACT_SPAWN || act == ACT_SPAWN_TERM) {
		spawn(cmd, act == ACT_SPAWN_TERM);
	}
	free(cmd);
}

/* Returns the menu level at a place, or -1; sets the row. */
static int menu_at(int x, int y, int *row) {
	for (int k = 1; k >= 0; k--) {
		struct menu *m = S.menus[k];
		if (m && x >= m->x && x < m->x + m->w && y > m->y &&
				y <= m->y + m->rows * MENU_ROW) {
			*row = (y - m->y - 1) / MENU_ROW + m->scroll;
			return k;
		}
	}
	return -1;
}

static int top_menu_at(int x, int y) {
	x -= S.screen.x;
	y -= S.screen.y;
	return y < 0 || y >= PANEL_H ? -1 : panel_menu_at(&S.bar, x);
}

static void menu_motion(int x, int y) {
	int row, level = menu_at(x, y, &row), t = top_menu_at(x, y);
	if (level >= 0) {
		menu_hover(level, row);
	} else if (t >= 0 && t != S.menu_open) {
		open_menu(t);
	}
}

static void menu_button(int button, int x, int y) {
	int row, level = menu_at(x, y, &row);
	if (button == Button4 || button == Button5) {
		if (level >= 0) {
			struct menu *m = S.menus[level];
			int s = m->scroll + (button == Button5 ? 1 : -1);
			if (s >= 0 && s + m->rows <= m->n) {
				m->scroll = s;
				draw_menu(m);
			}
		}
	} else if (level >= 0) {
		menu_hover(level, row);
		menu_activate(level);
	} else {
		close_menu();
	}
}

static void menu_key(KeySym sym) {
	int level = S.menus[1] && S.menus[1]->hover >= 0;
	struct menu *m = S.menus[level];
	switch (sym) {
	case XK_Escape:
		close_menu();
		break;
	case XK_Down:
		menu_hover(level, m->hover + 1 < m->n ? m->hover + 1 : 0);
		break;
	case XK_Up:
		menu_hover(level, m->hover > 0 ? m->hover - 1 : m->n - 1);
		break;
	case XK_Right:
		if (!level && S.menus[1]) {
			menu_hover(1, 0);
		} else {
			open_menu((S.menu_open + 1) % (MENU_NET + 1));
		}
		break;
	case XK_Left:
		if (level) {
			menu_hover(1, -1);
		} else {
			open_menu((S.menu_open + MENU_NET) % (MENU_NET + 1));
		}
		break;
	case XK_Return:
	case XK_KP_Enter:
		if (!level && S.menus[1]) {
			menu_hover(1, 0);
		} else {
			menu_activate(level);
		}
		break;
	default:
		break;
	}
}

/* ---- keyboard ---- */

static const struct { unsigned mod; KeySym sym; } keys[] = {
	{ ControlMask | ALT, XK_t }, { ControlMask | ALT, XK_Left },
	{ ControlMask | ALT, XK_Right }, { ControlMask | ALT | ShiftMask, XK_Left },
	{ ControlMask | ALT | ShiftMask, XK_Right }, { SUPER, XK_d },
	{ ALT, XK_Tab }, { ALT | ShiftMask, XK_Tab }, { ALT, XK_F1 },
	{ ALT, XK_F4 }, { ALT, XK_F10 },
};

static void grab_keys(void) {
	XModifierKeymap *mm = XGetModifierMapping(S.dpy);
	KeyCode nl = XKeysymToKeycode(S.dpy, XK_Num_Lock);
	S.numlock = 0;
	for (int i = 0; nl && i < 8 * mm->max_keypermod; i++) {
		if (mm->modifiermap[i] == nl) {
			S.numlock = 1u << (i / mm->max_keypermod);
		}
	}
	XFreeModifiermap(mm);
	unsigned locks[] = { 0, LockMask, S.numlock, S.numlock | LockMask };
	XUngrabKey(S.dpy, AnyKey, AnyModifier, S.root);
	for (size_t i = 0; i < sizeof(keys) / sizeof(*keys); i++) {
		KeyCode kc = XKeysymToKeycode(S.dpy, keys[i].sym);
		for (int k = 0; kc && k < 4; k++) {
			XGrabKey(S.dpy, kc, keys[i].mod | locks[k], S.root, False,
				GrabModeAsync, GrabModeAsync);
		}
	}
}

/* Ends Alt+Tab: the chosen window becomes the most recent one. */
static void end_cycle(void) {
	struct client *c = S.cycling;
	S.cycling = NULL;
	XUngrabKeyboard(S.dpy, CurrentTime);
	if (c) {
		focus_client(c, true);
	}
}

static void cycle_windows(bool back) {
	struct client *c = S.cycling ? S.cycling : S.focus;
	int i = -1;
	for (int k = 0; k < S.n; k++) {
		i = S.mru[k] == c ? k : i;
	}
	if (!S.cycling) { /* hold the keyboard to see Alt being let go */
		XGrabKeyboard(S.dpy, S.root, False, GrabModeAsync, GrabModeAsync,
			CurrentTime);
	}
	for (int k = 0; k < S.n; k++) {
		i = back ? (i <= 0 ? S.n - 1 : i - 1) : (i + 1) % S.n;
		if (shown(S.mru[i])) {
			S.cycling = S.mru[i];
			focus_client(S.cycling, false);
			/* On a busy PC Alt may be up already; we would never hear of it. */
			Window r, w;
			int rx, ry, wx, wy;
			unsigned held = 0;
			XQueryPointer(S.dpy, S.root, &r, &w, &rx, &ry, &wx, &wy, &held);
			if (!(held & ALT)) {
				end_cycle();
			}
			return;
		}
	}
	if (!S.cycling) {
		XUngrabKeyboard(S.dpy, CurrentTime);
	}
}

static void on_key(XKeyEvent *e) {
	KeySym sym = XkbKeycodeToKeysym(S.dpy, e->keycode, 0, 0);
	unsigned mod = e->state & MODS;
	S.now = e->time;
	if (S.menu_open >= 0) {
		menu_key(sym);
		return;
	}
	if (mod == (ControlMask | ALT) || mod == (ControlMask | ALT | ShiftMask)) {
		int n = S.ws + (sym == XK_Right ? 1 : -1);
		if (sym == XK_t) {
			spawn(NULL, true);
		} else if (sym == XK_Left || sym == XK_Right) {
			if (mod & ShiftMask) {
				send_to_workspace(S.focus, n);
			} else {
				set_workspace(n);
			}
		}
	} else if (mod == SUPER && sym == XK_d) {
		show_desktop();
	} else if (mod & ALT) {
		if (sym == XK_Tab) {
			cycle_windows(mod & ShiftMask);
		} else if (sym == XK_F1) {
			open_menu(MENU_APPS);
		} else if (sym == XK_F4 && S.focus) {
			close_client(S.focus);
		} else if (sym == XK_F10 && S.focus) {
			set_maximized(S.focus, !S.focus->maximized);
		}
	}
}

static void on_key_release(XKeyEvent *e) {
	KeySym sym = XkbKeycodeToKeysym(S.dpy, e->keycode, 0, 0);
	if (S.cycling && (sym == XK_Alt_L || sym == XK_Alt_R || sym == XK_Meta_L)) {
		end_cycle();
	}
}

/* ---- mouse ---- */

static void title_press(struct client *c, XButtonEvent *e) {
	int x = e->x_root - c->g.x;
	int edges = edges_at(c, e->x_root, e->y_root);
	if (e->button != Button1) {
		return;
	}
	if (edges) {
		begin_grab(c, M_RESIZE, edges, e->x_root, e->y_root);
	} else if (x >= 5 && x < 5 + 3 * 19) {
		int b = (x - 5) / 19;
		if (b == 0) {
			close_client(c);
		} else if (b == 1) {
			set_minimized(c, true);
		} else {
			set_maximized(c, !c->maximized);
		}
	} else if (S.click_c == c && e->time - S.click < 400) {
		S.click_c = NULL;
		set_maximized(c, !c->maximized);
	} else {
		S.click_c = c;
		S.click = e->time;
		begin_grab(c, M_MOVE, 0, e->x_root, e->y_root);
	}
}

static void bottom_press(int x) {
	if (x < S.task_x) {
		show_desktop();
	} else if (x >= S.ws_x) {
		set_workspace((x - S.ws_x) / WS_W);
	} else if (S.task_w && (x - S.task_x) / S.task_w < S.ntasks) {
		struct client *c = S.shown_task[(x - S.task_x) / S.task_w];
		set_minimized(c, c == S.focus && !c->minimized);
	}
}

static void on_button(XButtonEvent *e) {
	S.now = e->time;
	if (S.cycling && !(e->state & ALT)) {
		end_cycle();
	}
	if (S.menu_open >= 0) {
		menu_button(e->button, e->x_root, e->y_root);
		return;
	}
	if (e->window == S.top) {
		int t = top_menu_at(e->x_root, e->y_root);
		if (t >= 0 && e->button == Button1) {
			/* the button press holds the mouse; let go so the menu can */
			XUngrabPointer(S.dpy, CurrentTime);
			open_menu(t);
		}
		return;
	}
	if (e->window == S.bottom) {
		if (e->button == Button1) {
			bottom_press(e->x);
		}
		return;
	}
	struct client *c = find(e->window);
	if (!c) {
		return;
	}
	if (c != S.focus || S.mru[0] != c) {
		focus_client(c, true);
	} else {
		give_keyboard(c);
	}
	if (e->window != c->win) {
		title_press(c, e);
		return;
	}
	if ((e->state & (ALT | SUPER)) &&
			(e->button == Button1 || e->button == Button3)) {
		XAllowEvents(S.dpy, AsyncPointer, e->time);
		int edges = (e->x_root < c->g.x + c->g.w / 2 ? LEFT : RIGHT) |
			(e->y_root < c->g.y + c->g.h / 2 ? TOP : BOTTOM);
		begin_grab(c, e->button == Button1 ? M_MOVE : M_RESIZE, edges,
			e->x_root, e->y_root);
	} else { /* focus was all we wanted; the program gets the click too */
		XAllowEvents(S.dpy, ReplayPointer, e->time);
	}
}

static void on_motion(XMotionEvent *e) {
	XEvent next; /* only the newest position matters */
	while (XCheckTypedEvent(S.dpy, MotionNotify, &next)) {
		*e = next.xmotion;
	}
	if (S.mode != M_NONE && S.grab) {
		grab_motion(e->x_root, e->y_root);
	} else if (S.menu_open >= 0) {
		menu_motion(e->x_root, e->y_root);
	} else {
		struct client *c = find(e->window);
		if (c && e->window == c->grip) {
			XDefineCursor(S.dpy, c->grip,
				S.cur[edges_at(c, e->x_root, e->y_root)]);
		}
	}
}

/* ---- requests from programs ---- */

static void on_configure_request(XConfigureRequestEvent *e) {
	struct client *c = find(e->window);
	if (!c) {
		XWindowChanges wc = { e->x, e->y, e->width, e->height, e->border_width,
			e->above, e->detail };
		XConfigureWindow(S.dpy, e->window, e->value_mask, &wc);
		return;
	}
	if (c->maximized || c->fullscreen || !(e->value_mask & (CWWidth | CWHeight))) {
		tell_place(c); /* we keep its place */
		return;
	}
	int oldw = c->g.w, oldh = c->g.h;
	c->g.w = e->value_mask & CWWidth && e->width > 0 ? e->width : c->g.w;
	c->g.h = e->value_mask & CWHeight && e->height > 0 ? e->height : c->g.h;
	read_hints(c); /* they often change together with the size */
	limit_size(c);
	if (c->g.w > oldw || c->g.h > oldh) {
		into_view(c);
	}
	layout(c);
}

static void on_message(XClientMessageEvent *e) {
	struct client *c = find(e->window);
	Atom t = e->message_type;
	long *l = e->data.l;
	if (t == S.a[NET_DESKTOP]) {
		set_workspace((int)l[0]);
	} else if (!c) {
		return;
	} else if (t == S.a[NET_ACTIVE]) {
		set_workspace(c->ws);
		set_minimized(c, false);
	} else if (t == S.a[NET_CLOSE]) {
		close_client(c);
	} else if (t == S.a[WM_CHANGE_STATE] && l[0] == IconicState) {
		set_minimized(c, true);
	} else if (t == S.a[NET_WM_DESKTOP] && l[0] >= 0 && l[0] < NWS) {
		c->ws = (int)l[0];
		view_show(c);
		publish_state(c);
		focus_next_best();
		redraw_panels();
	} else if (t == S.a[NET_STATE]) { /* l[0]: 0 off, 1 on, 2 toggle */
		for (int i = 1; i <= 2; i++) {
			if ((Atom)l[i] == S.a[NET_FULLSCREEN]) {
				set_fullscreen(c, l[0] == 2 ? !c->fullscreen : l[0] == 1);
			} else if ((Atom)l[i] == S.a[NET_MAX_H]) {
				set_maximized(c, l[0] == 2 ? !c->maximized : l[0] == 1);
			}
		}
	} else if (t == S.a[NET_MOVERESIZE]) {
		static const int dir[] = { TOP | LEFT, TOP, TOP | RIGHT, RIGHT,
			BOTTOM | RIGHT, BOTTOM, BOTTOM | LEFT, LEFT };
		XUngrabPointer(S.dpy, CurrentTime);
		if (l[2] >= 0 && l[2] < 8) {
			begin_grab(c, M_RESIZE, dir[l[2]], (int)l[0], (int)l[1]);
		} else if (l[2] == 8) {
			begin_grab(c, M_MOVE, 0, (int)l[0], (int)l[1]);
		}
	}
}

static void on_property(XPropertyEvent *e) {
	struct client *c = find(e->window);
	if (!c || e->window != c->win) {
		return;
	}
	if (e->atom == XA_WM_NAME || e->atom == S.a[NET_WM_NAME]) {
		char *old = strdup(c->name);
		read_name(c);
		if (!old || strcmp(old, c->name)) {
			if (title_h(c)) {
				draw_title(c, c->g.w + 2 * border(c));
			}
			redraw_panels();
		}
		free(old);
	} else if (e->atom == XA_WM_NORMAL_HINTS || e->atom == XA_WM_HINTS ||
			e->atom == S.a[WM_PROTOCOLS] || e->atom == S.a[MOTIF_HINTS]) {
		bool bare = c->bare, fixed = c->fixed;
		read_hints(c);
		if (c->bare != bare || c->fixed != fixed) {
			c->drawn_w = 0;
			layout(c);
			view_show(c);
		}
	}
}

/* ---- screen ---- */

/* PNG only: cairo reads it already, so no image library is needed. */
static cairo_surface_t *load_wallpaper(void) {
	const char *env = getenv("PINX_WALLPAPER"), *home = getenv("HOME");
	const char *share = getenv("PINX_SHARE");
	char path[3][4096];
	snprintf(path[0], sizeof(path[0]), "%s", env ? env : "");
	snprintf(path[1], sizeof(path[1]), "%s/.config/pinx/wallpaper.png",
		home ? home : "");
	snprintf(path[2], sizeof(path[2]), "%s/wallpaper.png",
		share ? share : "/usr/share/pinx");
	for (int i = 0; i < 3; i++) {
		cairo_surface_t *s = path[i][0]
			? cairo_image_surface_create_from_png(path[i]) : NULL;
		if (s && cairo_surface_status(s) == CAIRO_STATUS_SUCCESS) {
			return s;
		}
		if (s) {
			cairo_surface_destroy(s);
		}
	}
	return NULL;
}

/* Scaled once to cover the screen, then it belongs to the X server. */
static void draw_wallpaper(void) {
	cairo_t *cr = paint_begin(S.rootw, S.rooth);
	set_col(cr, COL_DESKTOP);
	cairo_paint(cr);
	cairo_surface_t *img = load_wallpaper();
	if (img) {
		double iw = cairo_image_surface_get_width(img);
		double ih = cairo_image_surface_get_height(img);
		double k = fmax(S.rootw / iw, S.rooth / ih);
		cairo_translate(cr, (S.rootw - iw * k) / 2, (S.rooth - ih * k) / 2);
		cairo_scale(cr, k, k);
		cairo_set_source_surface(cr, img, 0, 0);
		cairo_paint(cr);
		cairo_surface_destroy(img);
	}
	Pixmap old = S.wall;
	S.wall = paint_keep(cr, S.root);
	set_prop(S.root, ROOT_PIXMAP, XA_PIXMAP, &S.wall, 1);
	if (old) {
		XFreePixmap(S.dpy, old);
	}
}

static void setup_screen(void) {
	int scr = DefaultScreen(S.dpy), n = 0;
	int w = DisplayWidth(S.dpy, scr), h = DisplayHeight(S.dpy, scr);
	struct box s = { 0, 0, w, h };
	XRRMonitorInfo *m = S.randr >= 0 ? XRRGetMonitors(S.dpy, S.root, True, &n)
		: NULL;
	for (int i = 0; i < n; i++) {
		if (i == 0 || m[i].primary) {
			s = (struct box){ m[i].x, m[i].y, m[i].width, m[i].height };
		}
	}
	if (m) {
		XRRFreeMonitors(m);
	}
	if (w != S.rootw || h != S.rooth) {
		S.rootw = w;
		S.rooth = h;
		draw_wallpaper();
	}
	close_menu();
	S.screen = s;
	XMoveResizeWindow(S.dpy, S.top, s.x, s.y, s.w, PANEL_H);
	XMoveResizeWindow(S.dpy, S.bottom, s.x, s.y + s.h - PANEL_H, s.w, PANEL_H);
	struct box a = work_area();
	long area[4 * NWS];
	for (int i = 0; i < NWS; i++) {
		memcpy(area + 4 * i, (long[]){ a.x, a.y, a.w, a.h }, 4 * sizeof(long));
	}
	set_prop(S.root, NET_WORKAREA, XA_CARDINAL, area, 4 * NWS);
	for (int i = S.n - 1; i >= 0; i--) {
		struct client *c = S.mru[i];
		if (c->maximized || c->fullscreen) {
			apply_state(c);
		} else { /* bring back windows that are now off the screen */
			place(c, true);
			layout(c);
		}
	}
	redraw_panels();
}

static void init(void) {
	S.root = DefaultRootWindow(S.dpy);
	XSetErrorHandler(on_xerror);
	starting = 1;
	XSelectInput(S.dpy, S.root, SubstructureRedirectMask |
		SubstructureNotifyMask | StructureNotifyMask);
	XSync(S.dpy, False);
	starting = 0;
	paint_init(S.dpy);
	XInternAtoms(S.dpy, atom_names, ATOM_COUNT, False, S.a);
	int err;
	if (!XRRQueryExtension(S.dpy, &S.randr, &err)) {
		S.randr = -1;
	} else {
		XRRSelectInput(S.dpy, S.root, RRScreenChangeNotifyMask);
	}
	static const struct { int edge; unsigned shape; } cur[] = {
		{ 0, XC_left_ptr }, { LEFT, XC_left_side }, { RIGHT, XC_right_side },
		{ TOP, XC_top_side }, { BOTTOM, XC_bottom_side },
		{ TOP | LEFT, XC_top_left_corner }, { TOP | RIGHT, XC_top_right_corner },
		{ BOTTOM | LEFT, XC_bottom_left_corner },
		{ BOTTOM | RIGHT, XC_bottom_right_corner } };
	for (size_t i = 0; i < sizeof(cur) / sizeof(*cur); i++) {
		S.cur[cur[i].edge] = XCreateFontCursor(S.dpy, cur[i].shape);
	}
	XDefineCursor(S.dpy, S.root, S.cur[0]);

	S.top = plain_window(0, 0, 10, PANEL_H, ButtonPressMask);
	S.bottom = plain_window(0, 0, 10, PANEL_H, ButtonPressMask);
	/* Proves to programs that a window manager runs; also a focus parking spot. */
	S.check = plain_window(-10, -10, 1, 1,
		KeyPressMask | PropertyChangeMask);
	XMapWindow(S.dpy, S.check);
	set_prop(S.root, NET_CHECK, XA_WINDOW, &S.check, 1);
	set_prop(S.check, NET_CHECK, XA_WINDOW, &S.check, 1);
	XChangeProperty(S.dpy, S.check, S.a[NET_WM_NAME], S.a[UTF8_STRING], 8,
		PropModeReplace, (unsigned char *)"Pinx", 5);
	set_prop(S.root, NET_SUPPORTED, XA_ATOM, S.a + NET_SUPPORTED,
		ATOM_COUNT - NET_SUPPORTED);
	long v = NWS, zero = 0;
	set_prop(S.root, NET_NDESKTOPS, XA_CARDINAL, &v, 1);
	set_prop(S.root, NET_DESKTOP, XA_CARDINAL, &zero, 1);

	grab_keys();
	setup_screen();
	XMapRaised(S.dpy, S.bottom);
	XMapRaised(S.dpy, S.top);
	focus_client(NULL, false);

	/* Adopt windows that are already open, e.g. after a restart. */
	Window r, p, *kids = NULL;
	unsigned n = 0;
	if (XQueryTree(S.dpy, S.root, &r, &p, &kids, &n)) {
		for (unsigned i = 0; i < n; i++) {
			manage(kids[i], true);
		}
		if (kids) {
			XFree(kids);
		}
	}
}

static void handle(XEvent *e) {
	struct client *c;
	if (S.randr >= 0 && e->type == S.randr + RRScreenChangeNotify) {
		XRRUpdateConfiguration(e);
		setup_screen();
		return;
	}
	switch (e->type) {
	case KeyPress:
		on_key(&e->xkey);
		break;
	case KeyRelease:
		on_key_release(&e->xkey);
		break;
	case ButtonPress:
		on_button(&e->xbutton);
		break;
	case ButtonRelease:
		if (S.mode != M_NONE) {
			end_grab();
		}
		break;
	case MotionNotify:
		on_motion(&e->xmotion);
		break;
	case FocusIn:
		/* A program helped itself to the keyboard: give it back. */
		c = find(e->xfocus.window);
		if (c && S.focus && c != S.focus && e->xfocus.window == c->win &&
				e->xfocus.mode == NotifyNormal &&
				e->xfocus.detail != NotifyPointer) {
			give_keyboard(S.focus);
		}
		break;
	case MapRequest:
		c = find(e->xmaprequest.window);
		if (c) {
			set_minimized(c, false);
		} else {
			manage(e->xmaprequest.window, false);
		}
		break;
	case ConfigureRequest:
		on_configure_request(&e->xconfigurerequest);
		break;
	case UnmapNotify:
		c = find(e->xunmap.window);
		if (c && e->xunmap.window == c->win) {
			if (c->skip_unmap > 0 && !e->xunmap.send_event) {
				c->skip_unmap--;
			} else {
				unmanage(c, true);
			}
		}
		break;
	case DestroyNotify:
		c = find(e->xdestroywindow.window);
		if (c && e->xdestroywindow.window == c->win) {
			unmanage(c, false);
		}
		break;
	case PropertyNotify:
		on_property(&e->xproperty);
		break;
	case ClientMessage:
		on_message(&e->xclient);
		break;
	case MappingNotify:
		XRefreshKeyboardMapping(&e->xmapping);
		if (e->xmapping.request != MappingPointer) {
			grab_keys();
		}
		break;
	default:
		break;
	}
}

static bool under_wsl(void) {
	char buf[256] = "";
	FILE *f = fopen("/proc/sys/kernel/osrelease", "r");
	if (f) {
		if (!fgets(buf, sizeof(buf), f)) {
			buf[0] = 0;
		}
		fclose(f);
	}
	return strcasestr(buf, "microsoft") != NULL;
}

int main(void) {
	struct sigaction sa = { .sa_handler = on_signal };
	sigaction(SIGINT, &sa, NULL);
	sigaction(SIGTERM, &sa, NULL);
	S.menu_open = -1;
	S.no_power = under_wsl();
	S.dpy = XOpenDisplay(NULL);
	if (!S.dpy) {
		fprintf(stderr, "pinx: no X display\n");
		return 1;
	}
	setenv("XDG_CURRENT_DESKTOP", "Pinx", 1);
	setenv("PINX_SESSION", "X11", 1);
	init();

	int net = net_watch();
	while (!stop && !S.quit) {
		while (!S.quit && XPending(S.dpy)) {
			XEvent e;
			XNextEvent(S.dpy, &e);
			handle(&e);
		}
		if (S.dirty) {
			S.dirty = false;
			draw_top();
			draw_bottom();
		}
		XFlush(S.dpy);
		if (S.quit || XEventsQueued(S.dpy, QueuedAlready)) {
			continue;
		}
		/* Sleep until something happens, the network or the clock changes. */
		struct pollfd p[] = { { ConnectionNumber(S.dpy), POLLIN, 0 },
			{ net, POLLIN, 0 } }; /* poll skips net if it is -1 */
		int got = poll(p, 2, (int)(60 - time(NULL) % 60) * 1000 + 50);
		if (got > 0 && p[1].revents) {
			net_drain(net);
		}
		if (got == 0 || (got > 0 && p[1].revents)) {
			redraw_panels();
		}
	}
	close_menu();
	while (S.n) { /* hand the windows back */
		unmanage(S.mru[0], true);
	}
	XSetInputFocus(S.dpy, PointerRoot, RevertToPointerRoot, CurrentTime);
	XCloseDisplay(S.dpy);
	return 0;
}
