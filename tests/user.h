/* Plays the user by telling the library directly what pointer and keyboard do. */
#ifndef USER_H
#define USER_H

#include "check.h"
#include "field.h"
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

/* Is there a window for which the server has not asked for a picture yet? Until then, a menu
 * under Wayland does not know its place either. */
static inline int is_window_expected(void)
{
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (tti_windows[i].kind != 0 && tti_windows[i].open && !tti_windows[i].seen)
            return 1;
    return 0;
}

/* The rows of a long text are counted bit by bit, and the program hears of it when they all are.
 * tt_wait() comes back in between, when its time is over. */
static inline int is_counting(void)
{
    for (int i = 0; i < tti_item_count; i++) {
        const tti_field *field = tti_items[i].kind == TTI_AREA || tti_items[i].kind == TTI_LOG
                                     ? tti_items[i].field
                                     : NULL;
        if (field != NULL && field->breaks.width > 0 && field->breaks.unknown > 0)
            return 1;
    }
    return 0;
}

/* Until nothing comes any more. A server that has much to do can be silent for a while, so a
 * new window is waited for, however long that takes; at most some seconds. Counting always comes
 * to an end, however slow the computer is. */
static inline void settle(void)
{
    int patience = 100;
    int result;

    do
        result = tt_wait(&event, 60);
    while (result > 0 || (result == 0 && (is_counting() ||
                                          (is_window_expected() && patience-- > 0))));
}

/* Sway may still answer an older question with a size of its own, so this one is set until it
 * is the last. Xvfb never does that: there, one time has to be enough. */
static inline void resize_to(int window, int width, int height)
{
    const tti_window *w = &tti_windows[tti_window_find(window)];
    int tries = getenv("TEST_WAYLAND") != NULL ? 10 : 1;

    for (int i = 0; i < tries; i++) {
        tti_window_resized(tti_window_find(window), width, height, 1);
        settle();
        if (w->width == width && w->height == height)
            return;
    }
    CHECK(!"the window did not get its size");
}

/* The item that was pressed since the last call, or 0. */
static inline int pressed(void)
{
    int item = 0;

    while (tt_wait(&event, 0) > 0)
        if (event.type == TT_EVENT_PRESS)
            item = event.item;
    return item;
}

static inline int place_of(int window) { return tti_window_find(window); }

/* What the key types, in UTF-8. */
static const char *typed_text(int symbol)
{
    static char text[5];
    int count = symbol < 0x80 ? 1 : symbol < 0x800 ? 2 : symbol < 0x10000 ? 3 : 4;

    memset(text, 0, sizeof text);
    if (symbol < ' ' || symbol >= 0x110000)
        return text;
    text[0] = (char)symbol;
    for (int i = count - 1; i > 0; i--, symbol >>= 6)
        text[i] = (char)(0x80 | (symbol & 0x3F));
    if (count > 1)
        text[0] = (char)((0xF00 >> count & 0xFF) | symbol);
    return text;
}

static inline void key(int window, int symbol, int modifiers)
{
    tti_key(place_of(window), 1, 50, symbol, modifiers, typed_text(symbol), 0);
    tti_key(place_of(window), 0, 50, symbol, modifiers, "", 0);
}

static inline void point(int what, int item)
{
    const tti_item *it = &tti_items[tti_item_find(item)];

    tti_pointer(it->window, what, it->rect.x + 3, it->rect.y + 3, 0);
}

static inline int state(int item) { return tti_input_state(tti_item_find(item)); }
static inline int has_frame(int item) { return (state(item) & TTI_FOCUSED) != 0; }

#endif
