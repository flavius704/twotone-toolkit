/* Only what changed is drawn again. That has to look the same as drawing everything. */
#ifndef REDRAW_H
#define REDRAW_H

#include "window.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void report_difference(int window, const unsigned char *before)
{
    const tti_window *w = &tti_windows[window];
    int stride = w->picture.stride;
    int at = 0;

    while (before[at] == w->picture.bits[at])
        at++;
    fprintf(stderr, "window %d, kind %d: not drawn completely at %d,%d of %dx%d, scale %d\n",
            window, w->kind, at % stride * 8 / w->picture.scale, at / stride / w->picture.scale,
            w->width, w->height, w->picture.scale);
}

/* For all windows that have nothing left to draw. */
static int is_drawn_completely(void)
{
    int is_complete = 1;

    for (int i = 0; i < TTI_WINDOWS_MOST; i++) {
        tti_window *w = &tti_windows[i];
        size_t size = (size_t)w->picture.stride * (size_t)w->picture.height;
        int blocked = w->blocked;
        tti_rect unsent = w->unsent;
        unsigned char *before;
        if (w->kind == 0 || !w->open || w->picture.bits == NULL || w->arrange ||
            w->changed.width > 0 || size > 2000000 || (before = malloc(size)) == NULL)
            continue;
        memcpy(before, w->picture.bits, size);
        tti_window_changed_all(i);
        w->blocked = 1; /* the server need not hear of it */
        tti_windows_update();
        w->blocked = blocked;
        w->unsent = unsent;
        if (memcmp(before, w->picture.bits, size) != 0) {
            report_difference(i, before);
            is_complete = 0;
        }
        free(before);
    }
    return is_complete;
}

#endif
