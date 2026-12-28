/* Plays the user by telling the library directly what pointer and keyboard do. */
#ifndef USER_H
#define USER_H

#include "check.h"
#include "input.h"
#include "item.h"
#include "layout.h"
#include "look.h"
#include "paint.h"
#include "twotone.h"
#include "window.h"

#include <stdlib.h>
#include <string.h>

static tt_event event;

static void settle(void)
{
    while (tt_wait(&event, 60) > 0)
        ;
}

/* The item that was pressed since the last call, or 0. */
static int pressed(void)
{
    int item = 0;

    while (tt_wait(&event, 0) > 0)
        if (event.type == TT_EVENT_PRESS)
            item = event.item;
    return item;
}

static int place_of(int window) { return tti_window_find(window); }

static void key(int window, int symbol, int modifiers)
{
    tti_key(place_of(window), 1, 50, symbol, modifiers, 0);
    tti_key(place_of(window), 0, 50, symbol, modifiers, 0);
}

static void point(int what, int item)
{
    const tti_item *it = &tti_items[tti_item_find(item)];

    tti_pointer(it->window, what, it->rect.x + 3, it->rect.y + 3, 0);
}

static int state(int item) { return tti_input_state(tti_item_find(item)); }
static int has_frame(int item) { return (state(item) & TTI_FOCUSED) != 0; }

#endif
