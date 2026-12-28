#include "input.h"
#include "event.h"
#include "item.h"
#include "look.h"
#include "paint.h"
#include "twotone.h"

/* The window whose close box is held down, or -1. */
static int closing = -1;
static int over_close_box;

void tti_input_close(int window)
{
    tt_event event = {0};

    event.type = TT_EVENT_CLOSE;
    event.window = tti_item_handle(tti_windows[window].item);
    tti_event_add(&event);
}

tti_rect tti_input_title_bar(const tti_window *window)
{
    return (tti_rect){TTI_BORDER, TTI_BORDER, window->width - 2 * TTI_BORDER, TTI_TITLE_HEIGHT};
}

int tti_input_close_state(const tti_window *window)
{
    return closing >= 0 && window == &tti_windows[closing] && over_close_box ? TTI_PRESSED : 0;
}

static int edges_at(const tti_window *w, int x, int y)
{
    int edges = 0;

    if (w->kind != TTI_NORMAL)
        return 0;
    /* The corners reach further, because they are hard to hit. */
    if (x < TTI_GRIP || (x < TTI_GRIP_CORNER && (y < TTI_GRIP || y >= w->height - TTI_GRIP)))
        edges += TTI_LEFT;
    else if (x >= w->width - TTI_GRIP ||
             (x >= w->width - TTI_GRIP_CORNER && (y < TTI_GRIP || y >= w->height - TTI_GRIP)))
        edges += TTI_RIGHT;
    if (y < TTI_GRIP || (y < TTI_GRIP_CORNER && edges != 0))
        edges += TTI_TOP;
    else if (y >= w->height - TTI_GRIP || (y >= w->height - TTI_GRIP_CORNER && edges != 0))
        edges += TTI_BOTTOM;
    return edges;
}

/* Returns 1 if our own title bar or frame used the event. */
static int title_pointer(int window, int what, int x, int y)
{
    tti_window *w = &tti_windows[window];
    tti_rect bar = tti_input_title_bar(w);
    tti_rect box = tti_title_close_box(bar);
    int over = tti_rect_contains(box, x, y);

    if (closing == window) {
        if (what == TTI_RELEASE || what == TTI_LEAVE) {
            closing = -1;
            if (what == TTI_RELEASE && over)
                tti_input_close(window);
            over = 0;
        }
        if (over != over_close_box)
            tti_window_changed(window, box);
        over_close_box = over;
        return 1;
    }
    if (!w->own_title || what != TTI_PRESS)
        return 0;
    if (over) {
        closing = window;
        over_close_box = 1;
        tti_window_changed(window, box);
        return 1;
    }
    if (edges_at(w, x, y) != 0) {
        tti_server->drag(window, edges_at(w, x, y));
        return 1;
    }
    if (tti_rect_contains(bar, x, y)) {
        tti_server->drag(window, 0);
        return 1;
    }
    return 0;
}

void tti_pointer(int window, int what, int x, int y)
{
    tti_window *w = &tti_windows[window];

    if (w->picture.scale == 0)
        return;
    title_pointer(window, what, x / w->picture.scale, y / w->picture.scale);
}

void tti_key(int window, int down, int code, int key, int modifiers)
{
    tt_event event = {0};

    (void)code;
    if (!down || key == 0)
        return;
    event.type = TT_EVENT_KEY;
    event.window = tti_item_handle(tti_windows[window].item);
    event.key = key;
    event.modifiers = modifiers;
    tti_event_add(&event);
}

void tti_keyboard_left(int window) { (void)window; }

void tti_window_dismissed(int window) { tti_window_close(window); }
