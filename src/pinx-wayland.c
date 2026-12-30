/* pinx: a small Wayland compositor with a classic two-panel desktop. */
#define _GNU_SOURCE
#include <linux/input-event-codes.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <wayland-server-core.h>
#include <wlr/backend.h>
#include <wlr/backend/session.h>
#include <wlr/render/allocator.h>
#include <wlr/render/wlr_renderer.h>
#include <wlr/types/wlr_compositor.h>
#include <wlr/types/wlr_cursor.h>
#include <wlr/types/wlr_data_device.h>
#include <wlr/types/wlr_fractional_scale_v1.h>
#include <wlr/types/wlr_input_device.h>
#include <wlr/types/wlr_keyboard.h>
#include <wlr/types/wlr_output.h>
#include <wlr/types/wlr_output_layout.h>
#include <wlr/types/wlr_pointer.h>
#include <wlr/types/wlr_primary_selection.h>
#include <wlr/types/wlr_primary_selection_v1.h>
#include <wlr/types/wlr_scene.h>
#include <wlr/types/wlr_screencopy_v1.h>
#include <wlr/types/wlr_seat.h>
#include <wlr/types/wlr_server_decoration.h>
#include <wlr/types/wlr_single_pixel_buffer_v1.h>
#include <wlr/types/wlr_subcompositor.h>
#include <wlr/types/wlr_viewporter.h>
#include <wlr/types/wlr_xcursor_manager.h>
#include <wlr/types/wlr_xdg_decoration_v1.h>
#include <wlr/types/wlr_xdg_output_v1.h>
#include <wlr/types/wlr_xdg_shell.h>
#include <wlr/xwayland.h>
#include <wlr/util/log.h>
#include <xkbcommon/xkbcommon.h>

#include "draw.h"
#include "menu.h"
#include "panel.h"
#include "paint-wayland.h"

#define NWS 4
#define MAX_TASKS 64
#define WS_W 24

/* What a scene node belongs to; stored in node.data. */
enum kind { K_VIEW, K_TOP, K_BOTTOM, K_MENU, K_XPOPUP };
struct owner {
	enum kind kind;
};

struct view {
	struct owner owner; /* first: node.data points here */
	struct wl_list link; /* focus order, most recent first */
	struct wl_list task; /* window list order */
	struct wlr_xdg_toplevel *top; /* exactly one of top and x is set */
	struct wlr_xwayland_surface *x;
	struct wlr_scene_tree *xtree;
	struct wlr_xdg_toplevel_decoration_v1 *deco;
	struct wlr_scene_tree *tree, *content;
	struct wlr_scene_rect *grip, *edge[3];
	struct wlr_scene_buffer *title;
	int px, y, ws, drawn_w;
	int seen_w, seen_h; /* content size at the last commit */
	struct wlr_box saved; /* frame position + content size */
	bool mapped, minimized, maximized, fullscreen, drawn_active;
	/* set while resizing from the left/top, to pin the other side */
	uint32_t pin;
	int pin_r, pin_b;
	struct wl_listener map, unmap, commit, destroy, move, resize, maximize,
		minimize, fs, set_title, deco_mode, deco_destroy;
	struct wl_listener x_assoc, x_dissoc, x_conf, x_act, x_geo, x_deco;
};

struct popup {
	struct wlr_xdg_popup *popup;
	struct wl_listener commit, destroy;
};

struct output {
	struct wl_list link;
	struct wlr_output *wlr;
	struct wl_listener frame, state, destroy;
};

struct keyboard {
	struct wl_list link;
	struct wlr_keyboard *wlr;
	struct wl_listener mods, key, destroy;
};

enum mode { M_PASS, M_MOVE, M_RESIZE };

static struct {
	struct wl_display *dpy;
	struct wl_event_loop *loop;
	struct wlr_session *session;
	struct wlr_backend *backend;
	struct wlr_renderer *renderer;
	struct wlr_allocator *alloc;
	struct wlr_scene *scene;
	struct wlr_scene_output_layout *scene_layout;
	struct wlr_scene_tree *l_bg, *l_win, *l_panel, *l_full, *l_xpop, *l_menu,
		*l_drag;
	struct wlr_scene_rect *bg;
	struct wlr_scene_buffer *wall;
	int wall_w, wall_h;
	struct wlr_output_layout *layout;
	struct wlr_xdg_shell *shell;
	struct wlr_server_decoration_manager *kde_deco;
	struct wlr_compositor *compositor;
	struct wlr_xwayland *xw;
	struct wl_listener xw_new, xw_ready;
	struct wlr_cursor *cursor;
	struct wlr_xcursor_manager *xcursor;
	struct wlr_seat *seat;
	struct wl_list outputs, views, tasks, keyboards;
	struct wl_event_source *clock, *idle;
	bool nested;
	int exit_code;

	struct view *focus, *cycling;
	int ws;

	enum mode mode;
	struct view *grab;
	double grab_x, grab_y;
	struct wlr_box grab_box;
	uint32_t edges;
	double hold_x, hold_y; /* surface origin while a button is held */
	uint32_t click_ms;
	struct view *click_view;

	struct wlr_box screen; /* main output */
	double scale;
	struct owner own_top, own_bottom, own_menu;
	struct wlr_scene_buffer *top, *bottom;
	struct top bar;
	struct view *task_view[MAX_TASKS];
	int ntasks, task_x, task_w, ws_x;

	int menu_open; /* -1 when closed */
	struct menu *menus[2];
} S;

/* Listeners on global objects; wlroots wants them gone before teardown. */
static struct wl_listener globals[24];
static int nglobals;

static void on(struct wl_signal *sig, wl_notify_func_t fn) {
	struct wl_listener *l = &globals[nglobals++];
	l->notify = fn;
	wl_signal_add(sig, l);
}

static void listen(struct wl_listener *l, struct wl_signal *sig,
		wl_notify_func_t fn) {
	l->notify = fn;
	wl_signal_add(sig, l);
}

/* ---- launching ---- */

static void spawn(const char *cmd, bool in_term) {
	const char *term = getenv("PINX_TERMINAL");
	pid_t pid = fork();
	if (pid == 0) {
		sigset_t none;
		sigemptyset(&none);
		sigprocmask(SIG_SETMASK, &none, NULL);
		setsid();
		if (fork() == 0) { /* second fork: init reaps the program */
			if (!in_term) {
				execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
			} else {
				const char *try[] = { term ? term : "pinx-term",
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

/* ---- panels ---- */

static const char *v_title(struct view *v) {
	const char *t = v->x ? v->x->title : v->top->title;
	return t && *t ? t : "Window";
}

static bool shown(struct view *v) {
	return v->mapped && v->ws == S.ws && !v->minimized;
}

static void draw_top(void) {
	cairo_t *cr = paint_begin(S.screen.width, PANEL_H, S.scale);
	panel_draw_top(cr, S.screen.width, S.menu_open, &S.bar);
	paint_end(cr, S.top, S.screen.width, PANEL_H);
}

static void draw_bottom(void) {
	int w = S.screen.width;
	cairo_t *cr = paint_begin(w, PANEL_H, S.scale);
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
	struct view *v;
	wl_list_for_each(v, &S.tasks, task) {
		if (v->mapped && v->ws == S.ws && S.ntasks < MAX_TASKS) {
			S.task_view[S.ntasks++] = v;
		}
	}
	int room = S.ws_x - S.task_x - 10;
	S.task_w = S.ntasks ? room / S.ntasks : 0;
	if (S.task_w > 180) {
		S.task_w = 180;
	}
	for (int i = 0; i < S.ntasks; i++) {
		v = S.task_view[i];
		int x = S.task_x + i * S.task_w;
		bool act = v == S.focus;
		set_col(cr, act ? COL_BUTTON : COL_PANEL_TOP);
		cairo_rectangle(cr, x + .5, 3.5, S.task_w - 4, PANEL_H - 6);
		cairo_fill_preserve(cr);
		set_col(cr, act ? COL_ACCENT : COL_LINE);
		cairo_set_line_width(cr, 1);
		cairo_stroke(cr);
		char label[256];
		const char *t = v_title(v);
		snprintf(label, sizeof(label), v->minimized ? "[%s]" : "%s", t);
		/* snprintf may cut a character in half, which pango dislikes */
		size_t n = strlen(label);
		if (n == sizeof(label) - 1) {
			while (n && ((unsigned char)label[n - 1] & 0xC0) == 0x80) {
				n--;
			}
			label[n ? n - 1 : 0] = 0;
		}
		text(cr, x + 8, PANEL_H / 2.0 + .5, S.task_w - 18,
			v->minimized ? COL_TEXT_DIM : COL_TEXT, false, label);
	}

	int busy[NWS] = { 0 };
	wl_list_for_each(v, &S.tasks, task) {
		busy[v->ws] += v->mapped;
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
			cairo_rectangle(cr, x + 6, 9, 9, 6);
			cairo_stroke(cr);
		}
	}
	paint_end(cr, S.bottom, w, PANEL_H);
}

static void redraw_idle(void *data) {
	(void)data;
	S.idle = NULL;
	if (S.screen.width > 0) {
		draw_top();
		draw_bottom();
	}
}

/* Many events can ask for a redraw; do it once per loop turn. */
static void redraw_panels(void) {
	if (!S.idle) {
		S.idle = wl_event_loop_add_idle(S.loop, redraw_idle, NULL);
	}
}

static int on_clock(void *data) {
	(void)data;
	redraw_panels();
	wl_event_source_timer_update(S.clock, (60 - time(NULL) % 60) * 1000 + 50);
	return 0;
}

/* ---- windows: Wayland and X11 behind one set of calls ---- */

static struct wlr_surface *v_surface(struct view *v) {
	return v->x ? v->x->surface : v->top->base->surface;
}
static struct wlr_box v_geo(struct view *v) {
	if (v->x) {
		return (struct wlr_box){ 0, 0, v->x->width, v->x->height };
	}
	return v->top->base->geometry;
}
static void v_activate(struct view *v, bool on_) {
	if (v->x) {
		wlr_xwayland_surface_activate(v->x, on_);
		if (on_) {
			wlr_xwayland_surface_restack(v->x, NULL, XCB_STACK_MODE_ABOVE);
		}
	} else {
		wlr_xdg_toplevel_set_activated(v->top, on_);
	}
}
static void v_close(struct view *v) {
	if (v->x) {
		wlr_xwayland_surface_close(v->x);
	} else {
		wlr_xdg_toplevel_send_close(v->top);
	}
}
static void v_tell_maximized(struct view *v, bool on_) {
	if (v->x) {
		wlr_xwayland_surface_set_maximized(v->x, on_, on_);
	} else {
		wlr_xdg_toplevel_set_maximized(v->top, on_);
	}
}
static void v_tell_fullscreen(struct view *v, bool on_) {
	if (v->x) {
		wlr_xwayland_surface_set_fullscreen(v->x, on_);
	} else {
		wlr_xdg_toplevel_set_fullscreen(v->top, on_);
	}
}
/* The Wayland protocol wants an answer even when nothing changes. */
static void v_ack(struct view *v) {
	if (v->top && v->top->base->initialized) {
		wlr_xdg_surface_schedule_configure(v->top->base);
	}
}

static bool framed(struct view *v) {
	/* Programs that never ask for server frames draw their own. */
	if (v->fullscreen) {
		return false;
	}
	if (v->x) {
		return !(v->x->decorations & (WLR_XWAYLAND_SURFACE_DECORATIONS_NO_BORDER
			| WLR_XWAYLAND_SURFACE_DECORATIONS_NO_TITLE));
	}
	if (v->deco) {
		return true;
	}
	/* GTK 3 asks through the older KDE protocol instead. */
	struct wlr_server_decoration *d;
	wl_list_for_each(d, &S.kde_deco->decorations, link) {
		if (d->surface == v->top->base->surface) {
			return d->mode == WLR_SERVER_DECORATION_MANAGER_MODE_SERVER;
		}
	}
	return false;
}
static int title_h(struct view *v) {
	return framed(v) ? TITLE_H : 0;
}
static int border(struct view *v) {
	return framed(v) && !v->maximized ? 1 : 0;
}

/* Sizes are for the program's content. X11 also needs its position. */
static void v_resize(struct view *v, int w, int h) {
	if (v->x) {
		wlr_xwayland_surface_configure(v->x, v->px + border(v),
			v->y + title_h(v), w, h);
	} else {
		wlr_xdg_toplevel_set_size(v->top, w, h);
	}
}

static struct wlr_box work_area(void) {
	struct wlr_box b = S.screen;
	b.y += PANEL_H;
	b.height -= 2 * PANEL_H;
	return b;
}

static void draw_title(struct view *v, int w) {
	bool act = v == S.focus;
	v->drawn_w = w;
	v->drawn_active = act;
	cairo_t *cr = paint_begin(w, TITLE_H, S.scale);
	uint32_t line = act ? COL_ACCENT : COL_LINE;
	double r = v->maximized ? 0.01 : 7;
	round_top(cr, w, TITLE_H, r);
	set_col(cr, line);
	cairo_fill(cr);
	cairo_save(cr);
	cairo_translate(cr, 1, 1);
	round_top(cr, w - 2, TITLE_H - 1, r > 1 ? r - 1 : r);
	fill_bar(cr, w - 2, TITLE_H - 1);
	cairo_restore(cr);

	for (int i = 0; i < 3; i++) { /* close, minimize, maximize */
		double cx = 14 + i * 19, cy = 13;
		cairo_new_path(cr);
		cairo_arc(cr, cx, cy, 7, 0, 2 * M_PI);
		set_col(cr, i == 0 && act ? COL_ACCENT : COL_BUTTON);
		cairo_fill(cr);
		set_col(cr, act ? 0xFFFFFF : COL_TEXT_DIM);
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
	text(cr, 68, 13, w - 78, act ? 0xFFFFFF : COL_TEXT_DIM, true,
		v_title(v));
	paint_end(cr, v->title, w, TITLE_H);
}

/* Fit the frame around whatever size the program actually has. */
static void view_frame(struct view *v, bool force) {
	struct wlr_box g = v_geo(v);
	int w = g.width, h = g.height;
	int t = title_h(v), b = border(v), fw = w + 2 * b;
	if (v->x && v->mapped && (v->x->x != v->px + b || v->x->y != v->y + t)) {
		v_resize(v, w, h);
	}
	bool f = framed(v), act = v == S.focus;
	wlr_scene_node_set_position(&v->tree->node, v->px, v->y);
	wlr_scene_node_set_position(&v->content->node, b, t);
	wlr_scene_node_set_enabled(&v->title->node, f);
	wlr_scene_node_set_enabled(&v->grip->node, f && !v->maximized);
	float c[4];
	rgba(act ? COL_ACCENT : COL_LINE, c);
	for (int i = 0; i < 3; i++) {
		wlr_scene_node_set_enabled(&v->edge[i]->node, b > 0);
		wlr_scene_rect_set_color(v->edge[i], c);
	}
	if (!f || w <= 0 || h <= 0) {
		return;
	}
	wlr_scene_rect_set_size(v->grip, fw + 2 * GRIP, t + h + b + 2 * GRIP);
	wlr_scene_rect_set_size(v->edge[0], 1, h);
	wlr_scene_rect_set_size(v->edge[1], 1, h);
	wlr_scene_rect_set_size(v->edge[2], fw, 1);
	wlr_scene_node_set_position(&v->edge[0]->node, 0, t);
	wlr_scene_node_set_position(&v->edge[1]->node, fw - 1, t);
	wlr_scene_node_set_position(&v->edge[2]->node, 0, t + h);
	if (force || v->drawn_w != fw || v->drawn_active != act) {
		draw_title(v, fw);
	}
}

static void view_show(struct view *v) {
	wlr_scene_node_set_enabled(&v->tree->node, shown(v));
}

static struct view *view_from_top(struct wlr_xdg_toplevel *top) {
	struct view *v;
	wl_list_for_each(v, &S.views, link) {
		if (v->top == top) {
			return v;
		}
	}
	return NULL;
}

static void keyboard_to(struct wlr_surface *surface) {
	struct wlr_keyboard *kb = wlr_seat_get_keyboard(S.seat);
	if (kb && surface) {
		wlr_seat_keyboard_notify_enter(S.seat, surface, kb->keycodes,
			kb->num_keycodes, &kb->modifiers);
	}
}

static void focus_view(struct view *v, bool reorder) {
	struct view *old = S.focus;
	if (v) {
		wlr_scene_node_raise_to_top(&v->tree->node);
		if (reorder) {
			wl_list_remove(&v->link);
			wl_list_insert(&S.views, &v->link);
		}
	}
	if (old == v) {
		return;
	}
	S.focus = v;
	if (old && old->mapped) {
		v_activate(old, false);
		view_frame(old, false);
	}
	if (v) {
		v_activate(v, true);
		view_frame(v, false);
		keyboard_to(v_surface(v));
	} else {
		wlr_seat_keyboard_notify_clear_focus(S.seat);
	}
	redraw_panels();
}

static void focus_next_best(void) {
	struct view *v;
	wl_list_for_each(v, &S.views, link) {
		if (shown(v)) {
			focus_view(v, true);
			return;
		}
	}
	focus_view(NULL, false);
}

static void set_minimized(struct view *v, bool on_) {
	v->minimized = on_;
	if (v->x) {
		wlr_xwayland_surface_set_minimized(v->x, on_);
	}
	view_show(v);
	if (on_) {
		if (S.focus == v) {
			focus_next_best();
		}
	} else {
		focus_view(v, true);
	}
	redraw_panels();
}

static void view_save(struct view *v) {
	if (!v->maximized && !v->fullscreen) {
		struct wlr_box g = v_geo(v);
		v->saved = (struct wlr_box){ v->px, v->y, g.width, g.height };
	}
}

/* Position and size a view according to its maximized/fullscreen state. */
static void view_apply_state(struct view *v) {
	struct wlr_box a = work_area();
	if (v->fullscreen) {
		v->px = S.screen.x;
		v->y = S.screen.y;
		v_resize(v, S.screen.width, S.screen.height);
	} else if (v->maximized) {
		v->px = a.x;
		v->y = a.y;
		v_resize(v, a.width, a.height - title_h(v));
	} else {
		v->px = v->saved.x;
		v->y = v->saved.y;
		v_resize(v, v->saved.width, v->saved.height);
	}
	wlr_scene_node_reparent(&v->tree->node,
		v->fullscreen ? S.l_full : S.l_win);
	view_frame(v, true);
}

static void set_maximized(struct view *v, bool on_) {
	if (v->maximized != on_) {
		view_save(v);
		v->maximized = on_;
		v_tell_maximized(v, on_);
		if (v->mapped) {
			view_apply_state(v);
			return;
		}
	}
	v_ack(v);
}

static void set_fullscreen(struct view *v, bool on_) {
	if (v->fullscreen != on_) {
		view_save(v);
		v->fullscreen = on_;
		v_tell_fullscreen(v, on_);
		if (v->mapped) {
			view_apply_state(v);
			return;
		}
	}
	v_ack(v);
}

static void set_workspace(int n) {
	if (n < 0 || n >= NWS || n == S.ws) {
		return;
	}
	S.ws = n;
	struct view *v;
	wl_list_for_each(v, &S.views, link) {
		view_show(v);
	}
	focus_next_best();
	redraw_panels();
}

static void send_to_workspace(struct view *v, int n) {
	if (v && n >= 0 && n < NWS) {
		v->ws = n;
		set_workspace(n);
		focus_view(v, true);
	}
}

static void show_desktop(void) {
	struct view *v;
	bool any = false;
	wl_list_for_each(v, &S.views, link) {
		any |= shown(v);
	}
	wl_list_for_each(v, &S.views, link) {
		if (v->mapped && v->ws == S.ws) {
			v->minimized = any;
			view_show(v);
		}
	}
	focus_next_best();
	redraw_panels();
}

static void end_grab(void) {
	if (S.mode == M_RESIZE && S.grab && S.grab->top) {
		wlr_xdg_toplevel_set_resizing(S.grab->top, false);
	}
	S.mode = M_PASS;
	S.grab = NULL;
}

static void begin_grab(struct view *v, enum mode mode, uint32_t edges) {
	if (v->fullscreen || (v->maximized && mode == M_RESIZE)) {
		return;
	}
	struct wlr_box geo = v_geo(v), *g = &geo;
	S.mode = mode;
	S.grab = v;
	S.edges = edges;
	S.grab_x = S.cursor->x;
	S.grab_y = S.cursor->y;
	S.grab_box = (struct wlr_box){ v->px, v->y, g->width, g->height };
	if (mode == M_RESIZE) {
		v->pin = edges;
		v->pin_r = v->px + g->width;
		v->pin_b = v->y + g->height;
		if (v->top) {
			wlr_xdg_toplevel_set_resizing(v->top, true);
		}
	}
	wlr_seat_pointer_clear_focus(S.seat);
}

static void grab_motion(void) {
	struct view *v = S.grab;
	int dx = (int)(S.cursor->x - S.grab_x), dy = (int)(S.cursor->y - S.grab_y);
	if (S.mode == M_MOVE) {
		struct wlr_box a = work_area();
		if (v->maximized) { /* a real drag pulls it loose, a click does not */
			if (abs(dx) + abs(dy) < 8) {
				return;
			}
			double frac = (S.grab_x - v->px) / S.grab_box.width;
			v->saved.x = (int)(S.grab_x - v->saved.width * frac);
			v->saved.y = v->y;
			v->maximized = false;
			v_tell_maximized(v, false);
			view_apply_state(v);
			S.grab_box.x = v->px;
			S.grab_box.y = v->y;
		}
		v->px = S.grab_box.x + dx;
		v->y = S.grab_box.y + dy;
		if (v->y < a.y) { /* keep the title bar reachable */
			v->y = a.y;
		}
		if (v->y > a.y + a.height - TITLE_H) {
			v->y = a.y + a.height - TITLE_H;
		}
		view_frame(v, false);
		return;
	}
	int w = S.grab_box.width, h = S.grab_box.height;
	w += S.edges & WLR_EDGE_RIGHT ? dx : S.edges & WLR_EDGE_LEFT ? -dx : 0;
	h += S.edges & WLR_EDGE_BOTTOM ? dy : S.edges & WLR_EDGE_TOP ? -dy : 0;
	int minw = 0, minh = 0;
	if (v->top) {
		minw = v->top->current.min_width;
		minh = v->top->current.min_height;
	} else if (v->x->size_hints) {
		minw = v->x->size_hints->min_width;
		minh = v->x->size_hints->min_height;
	}
	w = w < minw ? minw : w;
	h = h < minh ? minh : h;
	w = w < 100 ? 100 : w;
	h = h < 40 ? 40 : h;
	if (v->x) { /* X11 windows take the new place and size at once */
		v->px = S.edges & WLR_EDGE_LEFT ? v->pin_r - w : v->px;
		v->y = S.edges & WLR_EDGE_TOP ? v->pin_b - h : v->y;
	}
	v_resize(v, w, h);
}

/* ---- xdg-shell ---- */

static void view_mapped(struct view *v) {
	static int cascade;
	struct wlr_box a = work_area(), geo = v_geo(v), *g = &geo;
	v->mapped = true;
	v->ws = S.ws;
	/* Small screens: never open larger than the space between the panels. */
	int maxw = a.width - 2 * border(v), maxh = a.height - title_h(v) - border(v);
	bool shrink = g->width > maxw || g->height > maxh;
	g->width = g->width > maxw ? maxw : g->width;
	g->height = g->height > maxh ? maxh : g->height;
	int off = (cascade++ % 6) * 28;
	v->px = a.x + (a.width - g->width) / 2 + off - 70;
	v->y = a.y + (a.height - g->height - title_h(v)) / 2 + off - 70;
	int right = a.x + a.width - g->width - 2 * border(v);
	int low = a.y + a.height - g->height - title_h(v) - border(v);
	v->px = v->px > right ? right : v->px;
	v->y = v->y > low ? low : v->y;
	v->px = v->px < a.x ? a.x : v->px;
	v->y = v->y < a.y ? a.y : v->y;
	v->saved = (struct wlr_box){ v->px, v->y, g->width, g->height };
	if (v->maximized || v->fullscreen) {
		v->saved.width = a.width * 2 / 3;
		v->saved.height = a.height * 2 / 3;
		view_apply_state(v);
	} else if (shrink) {
		v_resize(v, g->width, g->height);
	}
	wl_list_insert(S.tasks.prev, &v->task);
	view_show(v);
	view_frame(v, true);
	focus_view(v, true);
	redraw_panels();
}

static void on_map(struct wl_listener *l, void *data) {
	(void)data;
	struct view *v = wl_container_of(l, v, map);
	view_mapped(v);
}

static void view_unmapped(struct view *v) {
	v->mapped = false;
	v->minimized = false;
	if (S.grab == v) {
		S.mode = M_PASS;
		S.grab = NULL;
	}
	if (S.click_view == v) {
		S.click_view = NULL;
	}
	if (S.cycling == v) {
		S.cycling = NULL;
	}
	wl_list_remove(&v->task);
	wl_list_init(&v->task);
	view_show(v);
	if (S.focus == v) {
		S.focus = NULL;
		focus_next_best();
	}
	redraw_panels();
}

static void on_unmap(struct wl_listener *l, void *data) {
	(void)data;
	struct view *v = wl_container_of(l, v, unmap);
	view_unmapped(v);
}

/*
 * A program made its window w x h. Small screens: it may not grow past the room
 * between the panels, and a window that grew moves so all of it shows.
 * Returns whether the size had to be cut.
 */
static bool keep_on_screen(struct view *v, int *w, int *h, bool grew) {
	struct wlr_box a = work_area();
	int b = border(v), t = title_h(v);
	int maxw = a.width - 2 * b, maxh = a.height - t - b;
	bool cut = *w > maxw || *h > maxh;
	*w = *w > maxw ? maxw : *w;
	*h = *h > maxh ? maxh : *h;
	if (grew) {
		int right = a.x + maxw - *w, low = a.y + maxh - *h;
		v->px = v->px > right ? right : v->px;
		v->y = v->y > low ? low : v->y;
		v->px = v->px < a.x ? a.x : v->px;
		v->y = v->y < a.y ? a.y : v->y;
	}
	return cut;
}

static void on_commit(struct wl_listener *l, void *data) {
	(void)data;
	struct view *v = wl_container_of(l, v, commit);
	if (v->top->base->initial_commit) {
		if (v->deco) {
			wlr_xdg_toplevel_decoration_v1_set_mode(v->deco,
				WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
		}
		struct wlr_box a = work_area();
		if (v->fullscreen) {
			wlr_xdg_toplevel_set_size(v->top, S.screen.width,
				S.screen.height);
		} else if (v->maximized) {
			wlr_xdg_toplevel_set_size(v->top, a.width,
				a.height - title_h(v));
		} else {
			wlr_xdg_toplevel_set_size(v->top, 0, 0);
		}
		return;
	}
	if (!v->mapped) {
		return;
	}
	if (v->pin) {
		if (v->pin & WLR_EDGE_LEFT) {
			v->px = v->pin_r - v->top->base->geometry.width;
		}
		if (v->pin & WLR_EDGE_TOP) {
			v->y = v->pin_b - v->top->base->geometry.height;
		}
		if (S.grab != v && !v->top->current.resizing) {
			v->pin = 0; /* the program has caught up with the last size */
		}
	}
	int w = v->top->base->geometry.width, h = v->top->base->geometry.height;
	if (w != v->seen_w || h != v->seen_h) {
		bool grew = w > v->seen_w || h > v->seen_h;
		v->seen_w = w;
		v->seen_h = h;
		if (!v->pin && S.grab != v && !v->maximized && !v->fullscreen &&
				keep_on_screen(v, &w, &h, grew)) {
			v_resize(v, w, h); /* asked once per size, it may refuse */
		}
	}
	view_frame(v, false);
}

static void on_view_destroy(struct wl_listener *l, void *data) {
	(void)data;
	struct view *v = wl_container_of(l, v, destroy);
	struct wl_listener *all[] = { &v->map, &v->unmap, &v->commit, &v->destroy,
		&v->move, &v->resize, &v->maximize, &v->minimize, &v->fs,
		&v->set_title };
	for (size_t i = 0; i < sizeof(all) / sizeof(*all); i++) {
		wl_list_remove(&all[i]->link);
	}
	if (v->deco) {
		wl_list_remove(&v->deco_mode.link);
		wl_list_remove(&v->deco_destroy.link);
	}
	wl_list_remove(&v->link);
	wlr_scene_node_destroy(&v->tree->node);
	free(v);
}

static void on_req_move(struct wl_listener *l, void *data) {
	(void)data;
	struct view *v = wl_container_of(l, v, move);
	if (v->mapped && S.seat->pointer_state.button_count > 0) {
		begin_grab(v, M_MOVE, 0);
	}
}
static void on_req_resize(struct wl_listener *l, void *data) {
	struct wlr_xdg_toplevel_resize_event *e = data;
	struct view *v = wl_container_of(l, v, resize);
	if (v->mapped && S.seat->pointer_state.button_count > 0) {
		begin_grab(v, M_RESIZE, e->edges);
	}
}
static void on_req_maximize(struct wl_listener *l, void *data) {
	(void)data;
	struct view *v = wl_container_of(l, v, maximize);
	set_maximized(v, v->top->requested.maximized);
}
static void on_req_minimize(struct wl_listener *l, void *data) {
	(void)data;
	struct view *v = wl_container_of(l, v, minimize);
	if (v->mapped && v->top->requested.minimized) {
		set_minimized(v, true);
	}
}
static void on_req_fullscreen(struct wl_listener *l, void *data) {
	(void)data;
	struct view *v = wl_container_of(l, v, fs);
	set_fullscreen(v, v->top->requested.fullscreen);
}
static void on_set_title(struct wl_listener *l, void *data) {
	(void)data;
	struct view *v = wl_container_of(l, v, set_title);
	if (v->mapped) {
		view_frame(v, true);
		redraw_panels();
	}
}

static struct view *new_view(void) {
	struct view *v = calloc(1, sizeof(*v));
	if (!v) {
		return NULL;
	}
	const float clear[4] = { 0 };
	v->owner.kind = K_VIEW;
	v->ws = S.ws;
	v->tree = wlr_scene_tree_create(S.l_win);
	v->tree->node.data = &v->owner;
	v->grip = wlr_scene_rect_create(v->tree, 0, 0, clear);
	wlr_scene_node_set_position(&v->grip->node, -GRIP, -GRIP);
	for (int i = 0; i < 3; i++) {
		v->edge[i] = wlr_scene_rect_create(v->tree, 0, 0, clear);
	}
	v->title = wlr_scene_buffer_create(v->tree, NULL);
	wlr_scene_node_set_enabled(&v->tree->node, false);
	wl_list_insert(&S.views, &v->link);
	wl_list_init(&v->task);
	return v;
}

static void on_new_toplevel(struct wl_listener *l, void *data) {
	(void)l;
	struct wlr_xdg_toplevel *top = data;
	struct view *v = new_view();
	if (!v) {
		wl_client_post_no_memory(wl_resource_get_client(top->resource));
		return;
	}
	v->top = top;
	v->content = wlr_scene_xdg_surface_create(v->tree, top->base);
	top->base->data = v->content;

	listen(&v->map, &top->base->surface->events.map, on_map);
	listen(&v->unmap, &top->base->surface->events.unmap, on_unmap);
	listen(&v->commit, &top->base->surface->events.commit, on_commit);
	listen(&v->destroy, &top->events.destroy, on_view_destroy);
	listen(&v->move, &top->events.request_move, on_req_move);
	listen(&v->resize, &top->events.request_resize, on_req_resize);
	listen(&v->maximize, &top->events.request_maximize, on_req_maximize);
	listen(&v->minimize, &top->events.request_minimize, on_req_minimize);
	listen(&v->fs, &top->events.request_fullscreen, on_req_fullscreen);
	listen(&v->set_title, &top->events.set_title, on_set_title);
}

static void on_popup_commit(struct wl_listener *l, void *data) {
	(void)data;
	struct popup *p = wl_container_of(l, p, commit);
	if (!p->popup->base->initial_commit) {
		return;
	}
	/* Keep the popup on screen: hand over the screen in window coordinates. */
	struct wlr_scene_tree *t = p->popup->base->data;
	struct wlr_scene_node *n = &t->node;
	while (n && !n->data) {
		n = n->parent ? &n->parent->node : NULL;
	}
	if (n) {
		struct view *v = wl_container_of((struct owner *)n->data, v, owner);
		struct wlr_box b = { S.screen.x - v->px - border(v),
			S.screen.y - v->y - title_h(v), S.screen.width, S.screen.height };
		wlr_xdg_popup_unconstrain_from_box(p->popup, &b);
	}
	wlr_xdg_surface_schedule_configure(p->popup->base);
}

static void on_popup_destroy(struct wl_listener *l, void *data) {
	(void)data;
	struct popup *p = wl_container_of(l, p, destroy);
	wl_list_remove(&p->commit.link);
	wl_list_remove(&p->destroy.link);
	free(p);
}

static void on_new_popup(struct wl_listener *l, void *data) {
	(void)l;
	struct wlr_xdg_popup *popup = data;
	struct wlr_xdg_surface *parent = popup->parent
		? wlr_xdg_surface_try_from_wlr_surface(popup->parent) : NULL;
	if (!parent || !parent->data) {
		return;
	}
	struct popup *p = calloc(1, sizeof(*p));
	if (!p) {
		return;
	}
	p->popup = popup;
	popup->base->data = wlr_scene_xdg_surface_create(parent->data,
		popup->base);
	listen(&p->commit, &popup->base->surface->events.commit, on_popup_commit);
	listen(&p->destroy, &popup->events.destroy, on_popup_destroy);
}

static void on_deco_mode(struct wl_listener *l, void *data) {
	(void)data;
	struct view *v = wl_container_of(l, v, deco_mode);
	if (v->top->base->initialized) {
		wlr_xdg_toplevel_decoration_v1_set_mode(v->deco,
			WLR_XDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
	}
}

static void on_deco_destroy(struct wl_listener *l, void *data) {
	(void)data;
	struct view *v = wl_container_of(l, v, deco_destroy);
	wl_list_remove(&v->deco_mode.link);
	wl_list_remove(&v->deco_destroy.link);
	v->deco = NULL;
	if (v->mapped) {
		view_frame(v, true);
	}
}

static void on_new_deco(struct wl_listener *l, void *data) {
	(void)l;
	struct wlr_xdg_toplevel_decoration_v1 *d = data;
	struct view *v = view_from_top(d->toplevel);
	if (!v || v->deco) {
		return;
	}
	v->deco = d;
	listen(&v->deco_mode, &d->events.request_mode, on_deco_mode);
	listen(&v->deco_destroy, &d->events.destroy, on_deco_destroy);
	on_deco_mode(&v->deco_mode, NULL);
	if (v->mapped) {
		view_frame(v, true);
	}
}

/* ---- X11 programs, through Xwayland ---- */

/* X11 menus and tooltips place themselves and get no frame. */
static void on_x_map(struct wl_listener *l, void *data) {
	(void)data;
	struct view *v = wl_container_of(l, v, map);
	if (!v->x->override_redirect) {
		v->owner.kind = K_VIEW;
		v->maximized = v->x->maximized_horz && v->x->maximized_vert;
		v->fullscreen = v->x->fullscreen;
		v->xtree = wlr_scene_subsurface_tree_create(v->content, v->x->surface);
		view_mapped(v);
		return;
	}
	v->owner.kind = K_XPOPUP;
	v->xtree = wlr_scene_subsurface_tree_create(S.l_xpop, v->x->surface);
	if (v->xtree) {
		v->xtree->node.data = &v->owner;
		wlr_scene_node_set_position(&v->xtree->node, v->x->x, v->x->y);
	}
	if (wlr_xwayland_surface_override_redirect_wants_focus(v->x) &&
			S.focus && S.focus->x) {
		keyboard_to(v->x->surface);
	}
}

static void on_x_unmap(struct wl_listener *l, void *data) {
	(void)data;
	struct view *v = wl_container_of(l, v, unmap);
	bool had_keys = S.seat->keyboard_state.focused_surface == v->x->surface;
	if (v->xtree) {
		wlr_scene_node_destroy(&v->xtree->node);
		v->xtree = NULL;
	}
	if (v->owner.kind == K_VIEW) {
		view_unmapped(v);
	} else if (had_keys && S.focus) {
		keyboard_to(v_surface(S.focus));
	}
}

static void on_x_commit(struct wl_listener *l, void *data) {
	(void)data;
	struct view *v = wl_container_of(l, v, commit);
	if (v->mapped) {
		view_frame(v, false);
	}
}

static void on_x_assoc(struct wl_listener *l, void *data) {
	(void)data;
	struct view *v = wl_container_of(l, v, x_assoc);
	listen(&v->map, &v->x->surface->events.map, on_x_map);
	listen(&v->unmap, &v->x->surface->events.unmap, on_x_unmap);
	listen(&v->commit, &v->x->surface->events.commit, on_x_commit);
}

static void on_x_dissoc(struct wl_listener *l, void *data) {
	(void)data;
	struct view *v = wl_container_of(l, v, x_dissoc);
	wl_list_remove(&v->map.link);
	wl_list_remove(&v->unmap.link);
	wl_list_remove(&v->commit.link);
}

static void on_x_configure(struct wl_listener *l, void *data) {
	struct view *v = wl_container_of(l, v, x_conf);
	struct wlr_xwayland_surface_configure_event *e = data;
	if (!v->mapped) {
		wlr_xwayland_surface_configure(v->x, e->x, e->y, e->width, e->height);
	} else if (v->maximized || v->fullscreen) {
		v_resize(v, v->x->width, v->x->height); /* repeat what it has */
	} else { /* it may pick its size, we keep its place */
		int w = e->width, h = e->height;
		keep_on_screen(v, &w, &h, w > v->x->width || h > v->x->height);
		v_resize(v, w, h);
		view_frame(v, false);
	}
}

static void on_x_geometry(struct wl_listener *l, void *data) {
	(void)data;
	struct view *v = wl_container_of(l, v, x_geo);
	if (v->owner.kind == K_XPOPUP && v->xtree) {
		wlr_scene_node_set_position(&v->xtree->node, v->x->x, v->x->y);
	}
}

static void on_x_activate(struct wl_listener *l, void *data) {
	(void)data;
	struct view *v = wl_container_of(l, v, x_act);
	if (shown(v)) {
		focus_view(v, true);
	}
}

static void on_x_decorations(struct wl_listener *l, void *data) {
	(void)data;
	struct view *v = wl_container_of(l, v, x_deco);
	if (v->mapped) {
		view_frame(v, true);
	}
}

static void on_x_maximize(struct wl_listener *l, void *data) {
	(void)data;
	struct view *v = wl_container_of(l, v, maximize);
	set_maximized(v, v->x->maximized_horz && v->x->maximized_vert);
}

static void on_x_fullscreen(struct wl_listener *l, void *data) {
	(void)data;
	struct view *v = wl_container_of(l, v, fs);
	set_fullscreen(v, v->x->fullscreen);
}

static void on_x_minimize(struct wl_listener *l, void *data) {
	struct view *v = wl_container_of(l, v, minimize);
	struct wlr_xwayland_minimize_event *e = data;
	if (v->mapped && v->minimized != e->minimize) {
		set_minimized(v, e->minimize);
	}
}

static void on_x_resize(struct wl_listener *l, void *data) {
	struct view *v = wl_container_of(l, v, resize);
	struct wlr_xwayland_resize_event *e = data;
	if (v->mapped && S.seat->pointer_state.button_count > 0) {
		begin_grab(v, M_RESIZE, e->edges);
	}
}

static void on_x_destroy(struct wl_listener *l, void *data) {
	(void)data;
	struct view *v = wl_container_of(l, v, destroy);
	struct wl_listener *all[] = { &v->destroy, &v->move, &v->resize,
		&v->maximize, &v->minimize, &v->fs, &v->set_title, &v->x_assoc,
		&v->x_dissoc, &v->x_conf, &v->x_act, &v->x_geo, &v->x_deco };
	for (size_t i = 0; i < sizeof(all) / sizeof(*all); i++) {
		wl_list_remove(&all[i]->link);
	}
	wl_list_remove(&v->link);
	wlr_scene_node_destroy(&v->tree->node);
	free(v);
}

static void on_x_new(struct wl_listener *l, void *data) {
	(void)l;
	struct wlr_xwayland_surface *x = data;
	struct view *v = new_view();
	if (!v) {
		return;
	}
	v->x = x;
	v->content = wlr_scene_tree_create(v->tree);
	listen(&v->x_assoc, &x->events.associate, on_x_assoc);
	listen(&v->x_dissoc, &x->events.dissociate, on_x_dissoc);
	listen(&v->x_conf, &x->events.request_configure, on_x_configure);
	listen(&v->x_act, &x->events.request_activate, on_x_activate);
	listen(&v->x_geo, &x->events.set_geometry, on_x_geometry);
	listen(&v->x_deco, &x->events.set_decorations, on_x_decorations);
	listen(&v->destroy, &x->events.destroy, on_x_destroy);
	listen(&v->move, &x->events.request_move, on_req_move);
	listen(&v->resize, &x->events.request_resize, on_x_resize);
	listen(&v->maximize, &x->events.request_maximize, on_x_maximize);
	listen(&v->minimize, &x->events.request_minimize, on_x_minimize);
	listen(&v->fs, &x->events.request_fullscreen, on_x_fullscreen);
	listen(&v->set_title, &x->events.set_title, on_set_title);
}

static void on_x_ready(struct wl_listener *l, void *data) {
	(void)l;
	(void)data;
	wlr_xwayland_set_seat(S.xw, S.seat);
	struct wlr_xcursor *c =
		wlr_xcursor_manager_get_xcursor(S.xcursor, "default", 1);
	if (c) {
		struct wlr_xcursor_image *i = c->images[0];
		wlr_xwayland_set_cursor(S.xw, i->buffer, i->width * 4, i->width,
			i->height, i->hotspot_x, i->hotspot_y);
	}
	struct wlr_box a = work_area();
	wlr_xwayland_set_workareas(S.xw, &a, 1);
}

/* ---- menus ---- */

static void draw_menu(struct menu *m) {
	int h = m->rows * MENU_ROW + 2;
	cairo_t *cr = paint_begin(m->w, h, S.scale);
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
	paint_end(cr, m->node, m->w, h);
}

static void place_menu(struct menu *m, int x, int y) {
	struct wlr_box a = work_area();
	m->w = 150;
	for (int i = 0; i < m->n; i++) {
		int w = text_width(m->items[i].label, false) + 40;
		m->w = w > m->w ? w : m->w;
	}
	m->w = m->w > 340 ? 340 : m->w;
	int fit = (a.height - 2) / MENU_ROW;
	fit = fit < 1 ? 1 : fit;
	m->rows = m->n < fit ? m->n : fit;
	int h = m->rows * MENU_ROW + 2;
	if (y + h > a.y + a.height) {
		y = a.y + a.height - h;
	}
	if (x + m->w > a.x + a.width) {
		x = a.x + a.width - m->w;
	}
	m->x = x;
	m->y = y;
	m->scroll = 0;
	m->hover = -1;
	m->node = wlr_scene_buffer_create(S.l_menu, NULL);
	m->node->node.data = &S.own_menu;
	wlr_scene_node_set_position(&m->node->node, x, y);
	draw_menu(m);
}

static void close_sub(void) {
	if (S.menus[1]) { /* owned by its parent item */
		wlr_scene_node_destroy(&S.menus[1]->node->node);
		S.menus[1]->node = NULL;
		S.menus[1] = NULL;
	}
}

static void close_menu(void) {
	if (S.menu_open < 0) {
		return;
	}
	close_sub();
	wlr_scene_node_destroy(&S.menus[0]->node->node);
	menu_free(S.menus[0]);
	S.menus[0] = NULL;
	S.menu_open = -1;
	redraw_panels();
}

static void open_menu(int which) {
	close_menu();
	S.menus[0] = menu_build(which, S.nested);
	S.menu_open = which;
	place_menu(S.menus[0], S.screen.x + panel_menu_x(&S.bar, which),
		S.screen.y + PANEL_H);
	wlr_seat_pointer_clear_focus(S.seat);
	redraw_panels();
}

static void menu_hover(int level, int i) {
	struct menu *m = S.menus[level];
	if (m->hover == i) {
		return;
	}
	m->hover = i;
	/* keep keyboard selection visible */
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
		wl_display_terminate(S.dpy);
	} else if (act == ACT_SPAWN || act == ACT_SPAWN_TERM) {
		spawn(cmd, act == ACT_SPAWN_TERM);
	}
	free(cmd);
}

/* Returns the menu level under the pointer, or -1; sets the row. */
static int menu_at(int *row) {
	for (int k = 1; k >= 0; k--) {
		struct menu *m = S.menus[k];
		if (!m) {
			continue;
		}
		int dx = (int)S.cursor->x - m->x, dy = (int)S.cursor->y - m->y - 1;
		if (dx >= 0 && dx < m->w && dy >= 0 && dy < m->rows * MENU_ROW) {
			*row = dy / MENU_ROW + m->scroll;
			return k;
		}
	}
	return -1;
}

static int top_menu_at(void) {
	double x = S.cursor->x - S.screen.x, y = S.cursor->y - S.screen.y;
	return y < 0 || y >= PANEL_H ? -1 : panel_menu_at(&S.bar, (int)x);
}

static void menu_motion(void) {
	int row, level = menu_at(&row), t = top_menu_at();
	if (level >= 0) {
		menu_hover(level, row);
	} else if (t >= 0 && t != S.menu_open) {
		open_menu(t);
	}
}

static void menu_key(xkb_keysym_t sym) {
	int level = S.menus[1] && S.menus[1]->hover >= 0;
	struct menu *m = S.menus[level];
	switch (sym) {
	case XKB_KEY_Escape:
		close_menu();
		break;
	case XKB_KEY_Down:
		menu_hover(level, m->hover + 1 < m->n ? m->hover + 1 : 0);
		break;
	case XKB_KEY_Up:
		menu_hover(level, m->hover > 0 ? m->hover - 1 : m->n - 1);
		break;
	case XKB_KEY_Right:
		if (!level && S.menus[1]) {
			menu_hover(1, 0);
		} else {
			open_menu((S.menu_open + 1) % (MENU_NET + 1));
		}
		break;
	case XKB_KEY_Left:
		if (level) {
			menu_hover(1, -1);
		} else {
			open_menu((S.menu_open + MENU_NET) % (MENU_NET + 1));
		}
		break;
	case XKB_KEY_Return:
	case XKB_KEY_KP_Enter:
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

/* ---- pointer ---- */

static struct owner *owner_at(struct wlr_surface **surface, double *sx,
		double *sy) {
	*surface = NULL;
	struct wlr_scene_node *n = wlr_scene_node_at(&S.scene->tree.node,
		S.cursor->x, S.cursor->y, sx, sy);
	if (!n) {
		return NULL;
	}
	if (n->type == WLR_SCENE_NODE_BUFFER) {
		struct wlr_scene_surface *ss = wlr_scene_surface_try_from_buffer(
			wlr_scene_buffer_from_node(n));
		*surface = ss ? ss->surface : NULL;
	}
	while (n && !n->data) {
		n = n->parent ? &n->parent->node : NULL;
	}
	return n ? n->data : NULL;
}

static uint32_t edges_at(struct view *v) {
	struct wlr_box geo = v_geo(v), *g = &geo;
	double x = S.cursor->x - v->px, y = S.cursor->y - v->y;
	int w = g->width + 2, h = g->height + TITLE_H + 1, c = 14;
	bool on_edge = x < 1 || y < 1 || x >= w - 1 || y >= h - 1;
	if (!on_edge || v->maximized) {
		return 0;
	}
	uint32_t e = 0;
	e |= x < c ? WLR_EDGE_LEFT : x >= w - c ? WLR_EDGE_RIGHT : 0;
	e |= y < c ? WLR_EDGE_TOP : y >= h - c ? WLR_EDGE_BOTTOM : 0;
	return e;
}

static const char *edge_cursor(uint32_t e) {
	switch (e) {
	case WLR_EDGE_TOP: return "n-resize";
	case WLR_EDGE_BOTTOM: return "s-resize";
	case WLR_EDGE_LEFT: return "w-resize";
	case WLR_EDGE_RIGHT: return "e-resize";
	case WLR_EDGE_TOP | WLR_EDGE_LEFT: return "nw-resize";
	case WLR_EDGE_TOP | WLR_EDGE_RIGHT: return "ne-resize";
	case WLR_EDGE_BOTTOM | WLR_EDGE_LEFT: return "sw-resize";
	case WLR_EDGE_BOTTOM | WLR_EDGE_RIGHT: return "se-resize";
	default: return "default";
	}
}

static void process_motion(uint32_t time) {
	wlr_scene_node_set_position(&S.l_drag->node, (int)S.cursor->x,
		(int)S.cursor->y);
	if (S.mode != M_PASS) {
		grab_motion();
		return;
	}
	if (S.menu_open >= 0) {
		wlr_cursor_set_xcursor(S.cursor, S.xcursor, "default");
		menu_motion();
		return;
	}
	/* A held button keeps talking to the surface it was pressed on. */
	if (S.seat->pointer_state.button_count > 0 && !S.seat->drag &&
			S.seat->pointer_state.focused_surface) {
		wlr_seat_pointer_notify_motion(S.seat, time, S.cursor->x - S.hold_x,
			S.cursor->y - S.hold_y);
		return;
	}
	double sx, sy;
	struct wlr_surface *surface;
	struct owner *o = owner_at(&surface, &sx, &sy);
	if (surface) {
		wlr_seat_pointer_notify_enter(S.seat, surface, sx, sy);
		wlr_seat_pointer_notify_motion(S.seat, time, sx, sy);
		return;
	}
	const char *name = "default";
	if (o && o->kind == K_VIEW) {
		struct view *v = wl_container_of(o, v, owner);
		name = edge_cursor(edges_at(v));
	}
	wlr_cursor_set_xcursor(S.cursor, S.xcursor, name);
	wlr_seat_pointer_clear_focus(S.seat);
}

static void frame_press(struct view *v, struct wlr_pointer_button_event *e) {
	uint32_t edges = edges_at(v);
	int x = (int)S.cursor->x - v->px;
	if (e->button != BTN_LEFT) {
		return;
	}
	if (edges) {
		begin_grab(v, M_RESIZE, edges);
	} else if (x >= 5 && x < 5 + 3 * 19) {
		int b = (x - 5) / 19;
		if (b == 0) {
			v_close(v);
		} else if (b == 1) {
			set_minimized(v, true);
		} else {
			set_maximized(v, !v->maximized);
		}
	} else if (S.click_view == v && e->time_msec - S.click_ms < 400) {
		S.click_view = NULL;
		set_maximized(v, !v->maximized);
	} else {
		S.click_view = v;
		S.click_ms = e->time_msec;
		begin_grab(v, M_MOVE, 0);
	}
}

static void bottom_press(void) {
	int x = (int)S.cursor->x - S.screen.x;
	if (x < S.task_x) {
		show_desktop();
	} else if (x >= S.ws_x) {
		set_workspace((x - S.ws_x) / WS_W);
	} else if (S.task_w && (x - S.task_x) / S.task_w < S.ntasks) {
		struct view *v = S.task_view[(x - S.task_x) / S.task_w];
		/* The list can be one loop turn old; make sure it still exists. */
		struct view *it;
		wl_list_for_each(it, &S.tasks, task) {
			if (it == v) {
				set_minimized(v, v == S.focus && !v->minimized);
				return;
			}
		}
	}
}

static uint32_t kb_mods(void) {
	struct wlr_keyboard *kb = wlr_seat_get_keyboard(S.seat);
	return kb ? wlr_keyboard_get_modifiers(kb) : 0;
}

static void on_button(struct wl_listener *l, void *data) {
	(void)l;
	struct wlr_pointer_button_event *e = data;
	if (e->state == WL_POINTER_BUTTON_STATE_RELEASED) {
		if (S.mode != M_PASS) {
			end_grab();
		}
		/* The seat ignores releases of buttons it never saw pressed. */
		wlr_seat_pointer_notify_button(S.seat, e->time_msec, e->button,
			e->state);
		process_motion(e->time_msec);
		return;
	}
	if (S.menu_open >= 0) {
		int row, level = menu_at(&row);
		if (level >= 0) {
			menu_hover(level, row);
			menu_activate(level);
		} else {
			close_menu();
		}
		return;
	}
	double sx, sy;
	struct wlr_surface *surface;
	struct owner *o = owner_at(&surface, &sx, &sy);
	if (!o) {
		return;
	}
	if (o->kind == K_TOP) {
		int t = top_menu_at();
		if (t >= 0) {
			open_menu(t);
		}
	} else if (o->kind == K_BOTTOM) {
		bottom_press();
	} else if (o->kind == K_XPOPUP) {
		S.hold_x = S.cursor->x - sx;
		S.hold_y = S.cursor->y - sy;
		wlr_seat_pointer_notify_button(S.seat, e->time_msec, e->button,
			e->state);
	} else if (o->kind == K_VIEW) {
		struct view *v = wl_container_of(o, v, owner);
		focus_view(v, true);
		if ((kb_mods() & (WLR_MODIFIER_ALT | WLR_MODIFIER_LOGO)) &&
				(e->button == BTN_LEFT || e->button == BTN_RIGHT)) {
			struct wlr_box geo = v_geo(v), *g = &geo;
			uint32_t edges =
				(S.cursor->x < v->px + g->width / 2 ? WLR_EDGE_LEFT
					: WLR_EDGE_RIGHT) |
				(S.cursor->y < v->y + g->height / 2 ? WLR_EDGE_TOP
					: WLR_EDGE_BOTTOM);
			begin_grab(v, e->button == BTN_LEFT ? M_MOVE : M_RESIZE, edges);
		} else if (surface) {
			S.hold_x = S.cursor->x - sx;
			S.hold_y = S.cursor->y - sy;
			wlr_seat_pointer_notify_button(S.seat, e->time_msec, e->button,
				e->state);
		} else {
			frame_press(v, e);
		}
	}
}

static void on_motion(struct wl_listener *l, void *data) {
	(void)l;
	struct wlr_pointer_motion_event *e = data;
	wlr_cursor_move(S.cursor, &e->pointer->base, e->delta_x, e->delta_y);
	process_motion(e->time_msec);
}
static void on_motion_abs(struct wl_listener *l, void *data) {
	(void)l;
	struct wlr_pointer_motion_absolute_event *e = data;
	wlr_cursor_warp_absolute(S.cursor, &e->pointer->base, e->x, e->y);
	process_motion(e->time_msec);
}
static void on_axis(struct wl_listener *l, void *data) {
	(void)l;
	struct wlr_pointer_axis_event *e = data;
	if (S.menu_open >= 0) {
		int row, level = menu_at(&row);
		if (level >= 0 && e->delta != 0) {
			struct menu *m = S.menus[level];
			int s = m->scroll + (e->delta > 0 ? 1 : -1);
			if (s >= 0 && s + m->rows <= m->n) {
				m->scroll = s;
				draw_menu(m);
				menu_motion();
			}
		}
		return;
	}
	wlr_seat_pointer_notify_axis(S.seat, e->time_msec, e->orientation,
		e->delta, e->delta_discrete, e->source, e->relative_direction);
}
static void on_cursor_frame(struct wl_listener *l, void *data) {
	(void)l;
	(void)data;
	wlr_seat_pointer_notify_frame(S.seat);
}

/* ---- keyboard ---- */

static void cycle_windows(bool back) {
	struct view *v = S.cycling ? S.cycling : S.focus;
	struct wl_list *p = v ? &v->link : &S.views;
	int n = wl_list_length(&S.views) + 1;
	while (n--) {
		p = back ? p->prev : p->next;
		if (p == &S.views) {
			continue;
		}
		struct view *c = wl_container_of(p, c, link);
		if (shown(c)) {
			S.cycling = c;
			focus_view(c, false);
			return;
		}
	}
}

static bool binding(uint32_t mods, xkb_keysym_t sym) {
	bool alt = mods & WLR_MODIFIER_ALT, ctrl = mods & WLR_MODIFIER_CTRL;
	bool logo = mods & WLR_MODIFIER_LOGO, shift = mods & WLR_MODIFIER_SHIFT;

	if (sym >= XKB_KEY_XF86Switch_VT_1 && sym <= XKB_KEY_XF86Switch_VT_12) {
		if (S.session) {
			wlr_session_change_vt(S.session,
				sym - XKB_KEY_XF86Switch_VT_1 + 1);
		}
		return true;
	}
	if (ctrl && alt) {
		switch (sym) {
		case XKB_KEY_t:
		case XKB_KEY_T:
			spawn(NULL, true);
			return true;
		case XKB_KEY_Left:
		case XKB_KEY_Right: {
			int n = S.ws + (sym == XKB_KEY_Right ? 1 : -1);
			if (shift) {
				send_to_workspace(S.focus, n);
			} else {
				set_workspace(n);
			}
			return true;
		}
		default:
			return false;
		}
	}
	if (logo && (sym == XKB_KEY_d || sym == XKB_KEY_D)) {
		show_desktop();
		return true;
	}
	if (!alt) {
		return false;
	}
	switch (sym) {
	case XKB_KEY_Tab:
	case XKB_KEY_ISO_Left_Tab:
		cycle_windows(shift);
		return true;
	case XKB_KEY_F1:
		open_menu(MENU_APPS);
		return true;
	case XKB_KEY_F4:
		if (S.focus) {
			v_close(S.focus);
		}
		return true;
	case XKB_KEY_F10:
		if (S.focus) {
			set_maximized(S.focus, !S.focus->maximized);
		}
		return true;
	default:
		return false;
	}
}

static void on_key(struct wl_listener *l, void *data) {
	struct keyboard *k = wl_container_of(l, k, key);
	struct wlr_keyboard_key_event *e = data;
	bool handled = false;
	if (e->state == WL_KEYBOARD_KEY_STATE_PRESSED) {
		const xkb_keysym_t *syms;
		int n = xkb_state_key_get_syms(k->wlr->xkb_state, e->keycode + 8,
			&syms);
		uint32_t mods = wlr_keyboard_get_modifiers(k->wlr);
		for (int i = 0; i < n; i++) {
			if (S.menu_open >= 0) {
				menu_key(syms[i]);
				handled = true;
			} else {
				handled |= binding(mods, syms[i]);
			}
		}
	}
	if (!handled) {
		wlr_seat_set_keyboard(S.seat, k->wlr);
		wlr_seat_keyboard_notify_key(S.seat, e->time_msec, e->keycode,
			e->state);
	}
}

static void on_mods(struct wl_listener *l, void *data) {
	(void)data;
	struct keyboard *k = wl_container_of(l, k, mods);
	wlr_seat_set_keyboard(S.seat, k->wlr);
	wlr_seat_keyboard_notify_modifiers(S.seat, &k->wlr->modifiers);
	if (S.cycling &&
			!(wlr_keyboard_get_modifiers(k->wlr) & WLR_MODIFIER_ALT)) {
		struct view *v = S.cycling;
		S.cycling = NULL;
		focus_view(v, true);
	}
}

static void on_kb_destroy(struct wl_listener *l, void *data) {
	(void)data;
	struct keyboard *k = wl_container_of(l, k, destroy);
	wl_list_remove(&k->mods.link);
	wl_list_remove(&k->key.link);
	wl_list_remove(&k->destroy.link);
	wl_list_remove(&k->link);
	free(k);
}

static void on_new_input(struct wl_listener *l, void *data) {
	(void)l;
	struct wlr_input_device *dev = data;
	if (dev->type == WLR_INPUT_DEVICE_POINTER) {
		wlr_cursor_attach_input_device(S.cursor, dev);
	} else if (dev->type == WLR_INPUT_DEVICE_KEYBOARD) {
		struct keyboard *k = calloc(1, sizeof(*k));
		if (!k) {
			return;
		}
		k->wlr = wlr_keyboard_from_input_device(dev);
		/* Layout comes from XKB_DEFAULT_LAYOUT and friends. */
		struct xkb_context *ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
		struct xkb_keymap *map = ctx ? xkb_keymap_new_from_names(ctx, NULL,
			XKB_KEYMAP_COMPILE_NO_FLAGS) : NULL;
		if (map) {
			wlr_keyboard_set_keymap(k->wlr, map);
			xkb_keymap_unref(map);
		} else {
			wlr_log(WLR_ERROR, "could not load the keyboard layout");
		}
		if (ctx) {
			xkb_context_unref(ctx);
		}
		wlr_keyboard_set_repeat_info(k->wlr, 25, 500);
		listen(&k->mods, &k->wlr->events.modifiers, on_mods);
		listen(&k->key, &k->wlr->events.key, on_key);
		listen(&k->destroy, &dev->events.destroy, on_kb_destroy);
		wlr_seat_set_keyboard(S.seat, k->wlr);
		wl_list_insert(&S.keyboards, &k->link);
	}
	uint32_t caps = WL_SEAT_CAPABILITY_POINTER;
	if (!wl_list_empty(&S.keyboards)) {
		caps |= WL_SEAT_CAPABILITY_KEYBOARD;
	}
	wlr_seat_set_capabilities(S.seat, caps);
}

/* ---- seat requests ---- */

static void on_set_cursor(struct wl_listener *l, void *data) {
	(void)l;
	struct wlr_seat_pointer_request_set_cursor_event *e = data;
	if (S.seat->pointer_state.focused_client == e->seat_client &&
			S.mode == M_PASS) {
		wlr_cursor_set_surface(S.cursor, e->surface, e->hotspot_x,
			e->hotspot_y);
	}
}
static void on_set_selection(struct wl_listener *l, void *data) {
	(void)l;
	struct wlr_seat_request_set_selection_event *e = data;
	wlr_seat_set_selection(S.seat, e->source, e->serial);
}
static void on_set_primary(struct wl_listener *l, void *data) {
	(void)l;
	struct wlr_seat_request_set_primary_selection_event *e = data;
	wlr_seat_set_primary_selection(S.seat, e->source, e->serial);
}
static void on_request_drag(struct wl_listener *l, void *data) {
	(void)l;
	struct wlr_seat_request_start_drag_event *e = data;
	if (wlr_seat_validate_pointer_grab_serial(S.seat, e->origin, e->serial)) {
		wlr_seat_start_pointer_drag(S.seat, e->drag, e->serial);
	} else {
		wlr_data_source_destroy(e->drag->source);
	}
}
static void on_start_drag(struct wl_listener *l, void *data) {
	(void)l;
	struct wlr_drag *drag = data;
	if (drag->icon) {
		wlr_scene_drag_icon_create(S.l_drag, drag->icon);
	}
}

/* ---- wallpaper ---- */

/* PNG only: cairo reads it already, so no image library is needed. */
static cairo_surface_t *load_wallpaper(void) {
	const char *env = getenv("PINX_WALLPAPER"), *home = getenv("HOME");
	const char *share = getenv("PINX_SHARE");
	char path[3][4096] = { "", "", "" };
	snprintf(path[0], sizeof(path[0]), "%s", env ? env : "");
	snprintf(path[1], sizeof(path[1]), "%s/.config/pinx/wallpaper.png",
		home ? home : "");
	snprintf(path[2], sizeof(path[2]), "%s/wallpaper.png",
		share ? share : "/usr/share/pinx");
	for (int i = 0; i < 3; i++) {
		if (!path[i][0]) {
			continue;
		}
		cairo_surface_t *s = cairo_image_surface_create_from_png(path[i]);
		if (cairo_surface_status(s) == CAIRO_STATUS_SUCCESS) {
			return s;
		}
		cairo_surface_destroy(s);
	}
	return NULL;
}

/* Scale to cover the main screen, cropping what sticks out. */
static void draw_wallpaper(void) {
	int w = S.screen.width, h = S.screen.height;
	int pw = (int)(w * S.scale), ph = (int)(h * S.scale);
	wlr_scene_node_set_position(&S.wall->node, S.screen.x, S.screen.y);
	if (pw == S.wall_w && ph == S.wall_h) {
		return;
	}
	S.wall_w = pw;
	S.wall_h = ph;
	cairo_surface_t *img = load_wallpaper();
	if (!img) {
		return; /* the plain colour behind it stays visible */
	}
	double iw = cairo_image_surface_get_width(img);
	double ih = cairo_image_surface_get_height(img);
	double k = fmax(w / iw, h / ih);
	cairo_t *cr = paint_begin(w, h, S.scale);
	cairo_translate(cr, (w - iw * k) / 2, (h - ih * k) / 2);
	cairo_scale(cr, k, k);
	cairo_set_source_surface(cr, img, 0, 0);
	cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_GOOD);
	cairo_paint(cr);
	cairo_surface_destroy(img);
	paint_end(cr, S.wall, w, h);
}

/* ---- outputs ---- */

static void on_layout_change(struct wl_listener *l, void *data) {
	(void)l;
	(void)data;
	struct wlr_box all;
	wlr_output_layout_get_box(S.layout, NULL, &all);
	if (wl_list_empty(&S.outputs) || wlr_box_empty(&all)) {
		return;
	}
	/* The panels live on the output that was connected first. */
	struct output *o = wl_container_of(S.outputs.prev, o, link);
	struct wlr_box box;
	wlr_output_layout_get_box(S.layout, o->wlr, &box);
	if (wlr_box_empty(&box)) {
		return;
	}
	S.screen = box;
	S.scale = o->wlr->scale;
	wlr_scene_rect_set_size(S.bg, all.width, all.height);
	wlr_scene_node_set_position(&S.bg->node, all.x, all.y);
	wlr_scene_node_set_position(&S.top->node, box.x, box.y);
	wlr_scene_node_set_position(&S.bottom->node, box.x,
		box.y + box.height - PANEL_H);
	draw_wallpaper();
	close_menu();
	struct view *v;
	wl_list_for_each(v, &S.views, link) {
		if (v->mapped && (v->maximized || v->fullscreen)) {
			view_apply_state(v);
		}
	}
	redraw_panels();
}

static void on_frame(struct wl_listener *l, void *data) {
	(void)data;
	struct output *o = wl_container_of(l, o, frame);
	struct wlr_scene_output *so = wlr_scene_get_scene_output(S.scene, o->wlr);
	if (!so) {
		return;
	}
	wlr_scene_output_commit(so, NULL);
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	wlr_scene_output_send_frame_done(so, &now);
}

static void on_output_state(struct wl_listener *l, void *data) {
	struct output *o = wl_container_of(l, o, state);
	const struct wlr_output_event_request_state *e = data;
	wlr_output_commit_state(o->wlr, e->state);
}

static void on_output_destroy(struct wl_listener *l, void *data) {
	(void)data;
	struct output *o = wl_container_of(l, o, destroy);
	wl_list_remove(&o->frame.link);
	wl_list_remove(&o->state.link);
	wl_list_remove(&o->destroy.link);
	wl_list_remove(&o->link);
	free(o);
	if (S.nested && wl_list_empty(&S.outputs)) {
		wl_display_terminate(S.dpy); /* the host window was closed */
	}
}

static void on_new_output(struct wl_listener *l, void *data) {
	(void)l;
	struct wlr_output *wo = data;
	struct output *o = calloc(1, sizeof(*o));
	if (!o) {
		return;
	}
	wlr_output_init_render(wo, S.alloc, S.renderer);
	struct wlr_output_state st;
	wlr_output_state_init(&st);
	wlr_output_state_set_enabled(&st, true);
	struct wlr_output_mode *mode = wlr_output_preferred_mode(wo);
	if (mode) {
		wlr_output_state_set_mode(&st, mode);
	}
	bool ok = wlr_output_commit_state(wo, &st);
	wlr_output_state_finish(&st);
	if (!ok && wl_list_empty(&S.outputs)) {
		/* pinx-session tries again with CPU drawing on this code. */
		S.exit_code = 3;
		wl_display_terminate(S.dpy);
	}

	o->wlr = wo;
	wl_list_insert(&S.outputs, &o->link);
	listen(&o->frame, &wo->events.frame, on_frame);
	listen(&o->state, &wo->events.request_state, on_output_state);
	listen(&o->destroy, &wo->events.destroy, on_output_destroy);
	struct wlr_output_layout_output *lo =
		wlr_output_layout_add_auto(S.layout, wo);
	struct wlr_scene_output *so = wlr_scene_output_create(S.scene, wo);
	wlr_scene_output_layout_add_output(S.scene_layout, lo, so);
}

/* ---- start-up ---- */

static int on_signal(int sig, void *data) {
	(void)sig;
	(void)data;
	wl_display_terminate(S.dpy);
	return 0;
}

/*
 * A real GPU driver if there is one, else plain CPU drawing (pixman).
 * wlroots turns down llvmpipe, Mesa's software 3D, which would crawl on the
 * old machines this is for.
 */
static struct wlr_renderer *pick_renderer(void) {
	if (getenv("WLR_RENDERER")) {
		return wlr_renderer_autocreate(S.backend);
	}
	unsetenv("WLR_RENDERER_ALLOW_SOFTWARE");
	setenv("WLR_RENDERER", "gles2", 1);
	struct wlr_renderer *r = wlr_renderer_autocreate(S.backend);
	const char *kind = "GPU";
	if (!r) {
		setenv("WLR_RENDERER", "pixman", 1);
		r = wlr_renderer_autocreate(S.backend);
		kind = "CPU (pixman)";
	}
	unsetenv("WLR_RENDERER");
	fprintf(stderr, "pinx: drawing with the %s\n", kind);
	return r;
}

static int on_net(int fd, uint32_t mask, void *data) {
	(void)mask;
	(void)data;
	net_drain(fd);
	redraw_panels();
	return 0;
}

int main(int argc, char **argv) {
	const char *startup = NULL;
	int c;
	while ((c = getopt(argc, argv, "s:dh")) != -1) {
		if (c == 's') {
			startup = optarg;
		} else if (c == 'd') {
			wlr_log_init(WLR_DEBUG, NULL);
		} else {
			printf("usage: %s [-d] [-s startup-command]\n", argv[0]);
			return c == 'h' ? 0 : 1;
		}
	}
	wl_list_init(&S.outputs);
	wl_list_init(&S.views);
	wl_list_init(&S.tasks);
	wl_list_init(&S.keyboards);
	S.menu_open = -1;
	S.scale = 1;
	S.nested = getenv("WAYLAND_DISPLAY") || getenv("DISPLAY");
	setenv("PINX_SESSION", "Wayland", 1);
	S.own_top.kind = K_TOP;
	S.own_bottom.kind = K_BOTTOM;
	S.own_menu.kind = K_MENU;

	S.dpy = wl_display_create();
	S.loop = wl_display_get_event_loop(S.dpy);
	S.backend = wlr_backend_autocreate(S.loop, &S.session);
	if (!S.backend) {
		wlr_log(WLR_ERROR, "no usable display backend");
		return 1;
	}
	S.renderer = pick_renderer();
	if (!S.renderer) {
		wlr_log(WLR_ERROR, "no usable renderer");
		return 1;
	}
	wlr_renderer_init_wl_display(S.renderer, S.dpy);
	S.alloc = wlr_allocator_autocreate(S.backend, S.renderer);
	if (!S.alloc) {
		wlr_log(WLR_ERROR, "no usable buffer allocator");
		return 1;
	}

	S.compositor = wlr_compositor_create(S.dpy, 5, S.renderer);
	wlr_subcompositor_create(S.dpy);
	wlr_data_device_manager_create(S.dpy);
	wlr_primary_selection_v1_device_manager_create(S.dpy);
	wlr_viewporter_create(S.dpy);
	wlr_single_pixel_buffer_manager_v1_create(S.dpy);
	wlr_fractional_scale_manager_v1_create(S.dpy, 1);
	wlr_screencopy_manager_v1_create(S.dpy);
	S.kde_deco = wlr_server_decoration_manager_create(S.dpy);
	wlr_server_decoration_manager_set_default_mode(S.kde_deco,
		WLR_SERVER_DECORATION_MANAGER_MODE_SERVER);

	S.layout = wlr_output_layout_create(S.dpy);
	wlr_xdg_output_manager_v1_create(S.dpy, S.layout);
	S.scene = wlr_scene_create();
	S.scene_layout = wlr_scene_attach_output_layout(S.scene, S.layout);
	struct wlr_scene_tree **layers[] = { &S.l_bg, &S.l_win, &S.l_panel,
		&S.l_full, &S.l_xpop, &S.l_menu, &S.l_drag };
	for (size_t i = 0; i < sizeof(layers) / sizeof(*layers); i++) {
		*layers[i] = wlr_scene_tree_create(&S.scene->tree);
	}
	float col[4];
	rgba(COL_DESKTOP, col);
	S.bg = wlr_scene_rect_create(S.l_bg, 0, 0, col);
	S.wall = wlr_scene_buffer_create(S.l_bg, NULL);
	S.top = wlr_scene_buffer_create(S.l_panel, NULL);
	S.top->node.data = &S.own_top;
	S.bottom = wlr_scene_buffer_create(S.l_panel, NULL);
	S.bottom->node.data = &S.own_bottom;

	S.cursor = wlr_cursor_create();
	wlr_cursor_attach_output_layout(S.cursor, S.layout);
	S.xcursor = wlr_xcursor_manager_create(NULL, 24);
	wlr_xcursor_manager_load(S.xcursor, 1);
	S.seat = wlr_seat_create(S.dpy, "seat0");
	S.shell = wlr_xdg_shell_create(S.dpy, 3);
	struct wlr_xdg_decoration_manager_v1 *deco =
		wlr_xdg_decoration_manager_v1_create(S.dpy);

	on(&S.backend->events.new_output, on_new_output);
	on(&S.backend->events.new_input, on_new_input);
	on(&S.layout->events.change, on_layout_change);
	on(&S.shell->events.new_toplevel, on_new_toplevel);
	on(&S.shell->events.new_popup, on_new_popup);
	on(&deco->events.new_toplevel_decoration, on_new_deco);
	on(&S.cursor->events.motion, on_motion);
	on(&S.cursor->events.motion_absolute, on_motion_abs);
	on(&S.cursor->events.button, on_button);
	on(&S.cursor->events.axis, on_axis);
	on(&S.cursor->events.frame, on_cursor_frame);
	on(&S.seat->events.request_set_cursor, on_set_cursor);
	on(&S.seat->events.request_set_selection, on_set_selection);
	on(&S.seat->events.request_set_primary_selection, on_set_primary);
	on(&S.seat->events.request_start_drag, on_request_drag);
	on(&S.seat->events.start_drag, on_start_drag);

	wl_event_loop_add_signal(S.loop, SIGINT, on_signal, NULL);
	wl_event_loop_add_signal(S.loop, SIGTERM, on_signal, NULL);
	S.clock = wl_event_loop_add_timer(S.loop, on_clock, NULL);
	on_clock(NULL);
	int net = net_watch();
	if (net >= 0) {
		wl_event_loop_add_fd(S.loop, net, WL_EVENT_READABLE, on_net, NULL);
	}

	const char *socket = wl_display_add_socket_auto(S.dpy);
	int ret = 0;
	if (!socket || !wlr_backend_start(S.backend)) {
		wlr_log(WLR_ERROR, "could not start");
		ret = 1;
	} else {
		setenv("WAYLAND_DISPLAY", socket, 1);
		setenv("XDG_CURRENT_DESKTOP", "pinx", 1);
		setenv("XDG_SESSION_TYPE", "wayland", 1);
		/* Lazy: the X11 server only starts once a program connects to it. */
		S.xw = wlr_xwayland_create(S.dpy, S.compositor, true);
		if (S.xw) {
			listen(&S.xw_new, &S.xw->events.new_surface, on_x_new);
			listen(&S.xw_ready, &S.xw->events.ready, on_x_ready);
			setenv("DISPLAY", S.xw->display_name, 1);
		} else {
			unsetenv("DISPLAY");
		}
		wlr_log(WLR_INFO, "running on %s", socket);
		if (startup) {
			spawn(startup, false);
		}
		if (!S.exit_code) {
			wl_display_run(S.dpy);
		}
		ret = S.exit_code;
	}

	close_menu();
	if (S.xw) {
		wl_list_remove(&S.xw_new.link);
		wl_list_remove(&S.xw_ready.link);
		wlr_xwayland_destroy(S.xw);
	}
	wl_display_destroy_clients(S.dpy);
	for (int i = 0; i < nglobals; i++) {
		wl_list_remove(&globals[i].link);
	}
	if (S.idle) {
		wl_event_source_remove(S.idle);
	}
	S.idle = NULL;
	wlr_xcursor_manager_destroy(S.xcursor);
	wlr_cursor_destroy(S.cursor);
	wlr_backend_destroy(S.backend);
	wlr_allocator_destroy(S.alloc);
	wlr_renderer_destroy(S.renderer);
	if (S.idle) {
		wl_event_source_remove(S.idle);
	}
	wlr_scene_node_destroy(&S.scene->tree.node);
	wl_display_destroy(S.dpy);
	return ret;
}
