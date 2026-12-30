#include "fonts.h"

#include <stdio.h>
#include <stdlib.h>

static XftFont *load(struct fonts *f, const char *name, const char *style) {
	char full[300], size[32] = "";
	if (f->px) {
		snprintf(size, sizeof(size), ":pixelsize=%d", f->px);
	}
	snprintf(full, sizeof(full), "%s%s%s", name, size, style);
	return XftFontOpenName(f->dpy, DefaultScreen(f->dpy), full);
}

void fonts_open(struct fonts *f, Display *dpy, const char *name, int px,
		bool mono) {
	*f = (struct fonts){ .dpy = dpy, .px = px, .mono = mono };
	f->main[0] = load(f, name, "");
	f->main[1] = load(f, name, ":bold");
	if (!f->main[0] || !f->main[1]) {
		fputs("no font found\n", stderr);
		exit(1);
	}
	f->px = f->px ? f->px : f->main[0]->height * 4 / 5;
}

XftFont *fonts_for(struct fonts *f, FcChar32 u, bool bold) {
	XftFont *own = f->main[bold];
	if (u < 0x80 || XftCharExists(f->dpy, own, u)) {
		return own;
	}
	for (int i = 0; i < f->nspare; i++) {
		if (XftCharExists(f->dpy, f->spare[i], u)) {
			return f->spare[i];
		}
	}
	for (int i = 0; i < f->nmissing && i < 64; i++) {
		if (f->missing[i] == u) {
			return own;
		}
	}
	if (f->nspare < 8) {
		FcPattern *p = FcPatternCreate();
		FcCharSet *s = FcCharSetCreate();
		FcCharSetAddChar(s, u);
		FcPatternAddCharSet(p, FC_CHARSET, s);
		if (f->mono) {
			FcPatternAddInteger(p, FC_SPACING, FC_MONO);
		}
		FcPatternAddDouble(p, FC_PIXEL_SIZE, f->px);
		FcPatternAddBool(p, FC_COLOR, FcFalse);
		FcResult r;
		FcPattern *m = XftFontMatch(f->dpy, DefaultScreen(f->dpy), p, &r);
		XftFont *n = m ? XftFontOpenPattern(f->dpy, m) : NULL;
		if (m && !n) {
			FcPatternDestroy(m);
		}
		FcCharSetDestroy(s);
		FcPatternDestroy(p);
		if (n && XftCharExists(f->dpy, n, u)) {
			return f->spare[f->nspare++] = n;
		}
		if (n) {
			XftFontClose(f->dpy, n);
		}
	}
	f->missing[f->nmissing++ % 64] = u;
	return own;
}
