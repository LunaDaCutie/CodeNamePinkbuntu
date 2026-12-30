/* A font with its bold form, and others for characters it does not have. */
#ifndef PINX_FONTS_H
#define PINX_FONTS_H

#include <X11/Xft/Xft.h>
#include <stdbool.h>

struct fonts {
	Display *dpy;
	XftFont *main[2], *spare[8];
	int nspare, px;
	bool mono; /* the others must have letters of one width, too */
	FcChar32 missing[64]; /* no font has these; saves asking again */
	int nmissing;
};

/* name may end in options such as ":size=11"; px 0 leaves the size to it. */
void fonts_open(struct fonts *f, Display *dpy, const char *name, int px,
	bool mono);
XftFont *fonts_for(struct fonts *f, FcChar32 u, bool bold);

#endif
