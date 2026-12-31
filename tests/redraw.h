/* Only what changed is drawn again. That has to look the same as drawing everything. */
#ifndef REDRAW_H
#define REDRAW_H

#include "item.h"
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
    for (int i = w->kind == TTI_MENU ? -1 : w->item; i >= 0; i = tti_item_after_open(i)) {
        const tti_item *it = &tti_items[i];
        int x = at % stride * 8 / w->picture.scale;
        int y = at / stride / w->picture.scale;
        if (tti_rect_contains(tti_rect_grown(it->rect, 6), x, y))
            fprintf(stderr, "item %d, kind %d, at %d,%d, %dx%d, disabled %d, focus %d, text %.20s\n",
                    i, it->kind, it->rect.x, it->rect.y, it->rect.width, it->rect.height,
                    it->disabled, w->focus == i, it->text);
    }
    fprintf(stderr, "window %d, kind %d: not drawn completely at %d,%d of %dx%d, scale %d\n",
            window, w->kind, at % stride * 8 / w->picture.scale, at / stride / w->picture.scale,
            w->width, w->height, w->picture.scale);
}

/* The server has named another size, and a picture still has the old one. */
static int is_size_waiting(void)
{
    for (int i = 0; i < TTI_WINDOWS_MOST; i++) {
        const tti_window *w = &tti_windows[i];
        if (w->kind != 0 && w->wanted_scale != 0 &&
            (w->wanted_width != w->picture.width || w->wanted_height != w->picture.height ||
             w->wanted_scale != w->picture.scale))
            return 1;
    }
    return 0;
}

/* For all windows that have nothing left to draw. */
static int is_drawn_completely(void)
{
    int is_complete = 1;

    /* The window would get another picture meanwhile, and so could its menus. */
    if (is_size_waiting())
        return 1;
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
