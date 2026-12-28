#include "input.h"
#include "event.h"
#include "item.h"
#include "layout.h"
#include "look.h"
#include "menu.h"
#include "paint.h"
#include "twotone.h"

#include <limits.h>

/* There is one pointer and one keyboard, so one of each of these is enough.
 * -1 means none. */

/* What the pointer holds down. A button only counts if the pointer is still over
 * it when it is let go. */
static struct {
    int item, over;
    int part;  /* of a scroll bar or slider: TTI_HANDLE and so on */
    int from;  /* where the handle was taken: distance to its upper end or middle */
    int entry; /* of options */
} held = {-1, 0, TTI_NOWHERE, 0, 0};

/* The button that a key holds down. It has been pressed already. */
static struct {
    int item, window, code;
} key_held = {-1, -1, 0};

/* The window whose close box is held down. */
static struct {
    int window, over;
} closing = {-1, 0};

static int alt_alone; /* Alt is down, and nothing else happened since */

/* ---- What belongs to a window ---- */

/* The dialog that was opened last, or -1. */
static int dialog_of(int window)
{
    int last = -1;

    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (tti_windows[i].kind == TTI_DIALOG && tti_windows[i].open &&
            tti_windows[i].owner == window &&
            (last < 0 || tti_windows[i].number > tti_windows[last].number))
            last = i;
    return last;
}

void tti_input_close(int window)
{
    tt_event event = {0};

    if (tti_windows[window].ours) {
        tti_window_close(window);
        return;
    }
    event.type = TT_EVENT_CLOSE;
    event.window = tti_item_handle(tti_windows[window].item);
    tti_event_add(&event);
}

void tti_input_changed(int item)
{
    const tti_item *it = &tti_items[item];

    if (tti_menu_holds(item))
        tti_window_changed(tti_menu_window(),
                           it->kind == TTI_MENU_ENTRY ? it->rect : tti_layout_popup(it));
    if (it->kind == TTI_MENU_ENTRY) {
        return;
    } else if (it->kind == TTI_WINDOW) {
        tti_window_changed_all(it->window);
    } else {
        tti_window_changed(it->window, tti_rect_grown(it->rect, TTI_REACH));
    }
}

void tti_input_forget(int window)
{
    if (held.item >= 0 && tti_items[held.item].window == window)
        held.item = -1;
    if (key_held.window == window)
        key_held.item = key_held.window = -1;
    if (closing.window == window)
        closing.window = -1;
    tti_menu_forget(window);
    alt_alone = 0;
}

void tti_input_let_go(void)
{
    if (held.item >= 0)
        tti_input_changed(held.item);
    held.item = -1;
    if (closing.window >= 0)
        tti_window_changed_all(closing.window);
    closing.window = -1;
}

static void let_key_go(void);

void tti_input_covered(int window)
{
    if (tti_menu_window() >= 0 && tti_windows[tti_menu_window()].owner == window)
        tti_menu_close();
    tti_input_let_go();
    let_key_go();
}

int tti_input_scroll_part(int item) { return item == held.item ? held.part : TTI_NOWHERE; }

int tti_input_state(int item)
{
    const tti_item *it = &tti_items[item];
    const tti_window *w = &tti_windows[it->window];
    int state = 0;

    if ((item == held.item && held.over) || item == key_held.item || tti_menu_state(item))
        state |= TTI_PRESSED;
    if (it->disabled)
        state |= TTI_DISABLED;
    if (it->stop)
        state |= TTI_STOP;
    if (w->focus == item && w->focus_shown)
        state |= TTI_FOCUSED;
    return state;
}

/* The user pressed a button or chose from a menu. A dialog has nothing to say
 * to the program; every button closes it. */
void tti_input_press(int item, int x, int y, int modifiers)
{
    int window = tti_items[item].window;
    tt_event event = {0};

    if (tti_windows[window].ours) {
        tti_window_close(window);
        return;
    }
    event.type = TT_EVENT_PRESS;
    event.window = tti_item_handle(tti_windows[window].item);
    event.item = tti_item_handle(item);
    event.modifiers = modifiers;
    event.x = x;
    event.y = y;
    tti_event_add(&event);
}

static void tell_change(int item)
{
    tt_event event = {0};

    event.type = TT_EVENT_CHANGE;
    event.window = tti_item_handle(tti_windows[tti_items[item].window].item);
    event.item = tti_item_handle(item);
    tti_event_add(&event);
}

void tti_input_user_value(int item, int value)
{
    if (tti_items[item].value == value)
        return;
    tti_items[item].value = value;
    tti_input_changed(item);
    tell_change(item);
}

/* ---- Focus: what the keyboard would press ---- */

static int can_focus(int item);

/* A scrolled area only needs the keyboard itself if nothing in it takes it. */
static int holds_focusable(int scroll)
{
    for (int i = tti_item_after_open(scroll); i >= 0; i = tti_item_after_open(i)) {
        int parent = tti_items[i].parent;
        while (parent >= 0 && parent != scroll)
            parent = tti_items[parent].parent;
        if (parent < 0)
            return 0; /* past its end */
        if (can_focus(i))
            return 1;
    }
    return 0;
}

/* The option at this number, or the next one in this direction that is not disabled;
 * or -1. */
static int usable_option(int item, int number, int step)
{
    const tti_entries *entries = tti_items[item].entries;

    while (number >= 0 && number < entries->count && entries->table[number].disabled)
        number += step;
    return number >= 0 && number < entries->count ? number : -1;
}

static int can_focus(int item)
{
    switch (tti_items[item].kind) {
    case TTI_BUTTON:
    case TTI_CHECK:
    case TTI_DROPDOWN:
    case TTI_SLIDER: return !tti_items[item].disabled;
    case TTI_OPTIONS: return !tti_items[item].disabled && usable_option(item, 0, 1) >= 0;
    case TTI_PAGES: return tti_items[item].first >= 0;
    case TTI_SCROLL: return tti_items[item].has_bar && !holds_focusable(item);
    default: return 0;
    }
}

/* Where the focus is seen. */
static tti_rect focus_rect(int item)
{
    int open = tti_items[item].kind == TTI_PAGES
                   ? tti_item_page(item, tti_items[item].value)
                   : -1;

    if (tti_items[item].kind == TTI_OPTIONS && tti_items[item].entries->count > 0)
        return tti_layout_option(&tti_items[item], tti_items[item].cursor);
    return open >= 0 ? tti_layout_tab(open) : tti_items[item].rect;
}

void tti_input_scroll_to(int item, int offset)
{
    tti_item *it = &tti_items[item];

    if (offset > it->content - it->seen)
        offset = it->content - it->seen;
    if (offset < 0 || !it->has_bar)
        offset = 0;
    if (offset == it->offset)
        return;
    it->offset = offset;
    if (it->kind == TTI_DROPDOWN)
        tti_input_changed(item); /* nothing else moves */
    else
        tti_window_arrange(it->window);
}

/* Scrolls until the item can be seen, if it lies in a scrolled area. */
static void reveal(int item)
{
    tti_rect rect = tti_rect_grown(focus_rect(item), TTI_REACH);

    for (int i = tti_items[item].parent; i >= 0; i = tti_items[i].parent) {
        tti_rect room = tti_layout_inside(&tti_items[i]);
        int before = tti_items[i].offset;
        if (tti_items[i].kind != TTI_SCROLL)
            continue;
        if (rect.y < room.y || rect.height > room.height)
            tti_input_scroll_to(i, before - (room.y - rect.y));
        else if (rect.y + rect.height > room.y + room.height)
            tti_input_scroll_to(i, before + rect.y + rect.height - room.y - room.height);
        rect.y -= tti_items[i].offset - before;
    }
}

static void set_focus(int window, int item, int shown)
{
    tti_window *w = &tti_windows[window];

    if (w->focus >= 0)
        tti_input_changed(w->focus);
    /* The keyboard comes to the option that is chosen. */
    if (item >= 0 && item != w->focus && shown && tti_items[item].kind == TTI_OPTIONS)
        tti_items[item].cursor = tti_items[item].value >= 0 ? tti_items[item].value
                                                            : usable_option(item, 0, 1);
    w->focus = item;
    w->focus_shown = shown && item >= 0;
    if (item >= 0)
        tti_input_changed(item);
    if (w->focus_shown)
        reveal(item);
}

/* Is it on a page that is open? */
static int is_open(int item)
{
    for (int i = item; tti_items[i].parent >= 0; i = tti_items[i].parent)
        if (tti_items[i].kind == TTI_PAGE &&
            i != tti_item_page(tti_items[i].parent, tti_items[tti_items[i].parent].value))
            return 0;
    return 1;
}

void tti_input_open_page(int pages, int number)
{
    tti_window *w = &tti_windows[tti_items[pages].window];

    if (tti_items[pages].value == number)
        return;
    tti_items[pages].value = number;
    /* What cannot be seen any more cannot be held or have the focus. */
    if (held.item >= 0 && !is_open(held.item))
        tti_input_let_go();
    if (key_held.item >= 0 && !is_open(key_held.item))
        let_key_go();
    if (tti_menu_window() >= 0 && !is_open(tti_windows[tti_menu_window()].item))
        tti_menu_close();
    if (w->focus >= 0 && !is_open(w->focus))
        set_focus(tti_items[pages].window, pages, w->focus_shown);
    tti_window_arrange(tti_items[pages].window);
}

/* The user did it, so the program has to know. */
static void user_opens_page(int pages, int number)
{
    if (tti_items[pages].value == number)
        return;
    tti_input_open_page(pages, number);
    tell_change(pages);
}

void tti_input_disabled(int item)
{
    if (held.item == item)
        tti_input_let_go();
    if (tti_menu_holds(item) && tti_items[item].kind != TTI_MENU_ENTRY)
        tti_menu_close();
}

/* The next page that is not disabled, but not round and round. */
static void open_page_beside(int pages, int back)
{
    int number = tti_items[pages].value;
    int page;

    do
        number += back ? -1 : 1;
    while ((page = tti_item_page(pages, number)) >= 0 && tti_items[page].disabled);
    if (page >= 0)
        user_opens_page(pages, number);
}

/* The scrolled area or the pages that this item is in, itself included; or else
 * the first ones in the window; or -1. */
static int around(int window, int item, int kind)
{
    for (int i = item; i >= 0; i = tti_items[i].parent)
        if (tti_items[i].kind == kind && (kind != TTI_SCROLL || tti_items[i].has_bar))
            return i;
    for (int i = tti_item_after_open(tti_windows[window].item); i >= 0; i = tti_item_after_open(i))
        if (tti_items[i].kind == kind && (kind != TTI_SCROLL || tti_items[i].has_bar))
            return i;
    return -1;
}

/* The next or the previous button that can be pressed. The one that has the
 * focus now may be disabled in the meantime; it is only the starting point. */
static void move_focus(int window, int back)
{
    const tti_window *w = &tti_windows[window];
    int first = -1;
    int last = -1;
    int before = -1;
    int after = -1;
    int passed = 0;

    for (int i = tti_item_after_open(w->item); i >= 0; i = tti_item_after_open(i)) {
        if (i == w->focus) {
            passed = 1;
            continue;
        }
        if (!can_focus(i))
            continue;
        if (first < 0)
            first = i;
        last = i;
        if (!passed)
            before = i;
        else if (after < 0)
            after = i;
    }
    if (back)
        before = before >= 0 ? before : last;
    else
        before = after >= 0 ? after : first;
    /* It may be the only one, and without its frame since it was clicked. */
    if (before < 0 && w->focus >= 0 && can_focus(w->focus))
        before = w->focus;
    if (before >= 0)
        set_focus(window, before, 1);
}

/* How far apart two stretches are; 0 if they overlap. */
static int apart(int a, int a_length, int b, int b_length)
{
    if (a + a_length <= b)
        return b - (a + a_length) + 1;
    if (b + b_length <= a)
        return a - (b + b_length) + 1;
    return 0;
}

/* The nearest button in the direction of an arrow key. Something straight ahead
 * is always better than something beside it. */
static void move_focus_towards(int window, int key)
{
    enum { BESIDE = 100000 }; /* farther than anything straight ahead */
    const tti_window *w = &tti_windows[window];
    int best = -1;
    int best_distance = INT_MAX;
    tti_rect from;

    if (w->focus < 0 || !w->focus_shown) {
        if (w->focus >= 0 && can_focus(w->focus))
            set_focus(window, w->focus, 1);
        else
            move_focus(window, 0);
        return;
    }
    from = focus_rect(w->focus);
    for (int i = tti_item_after_open(w->item); i >= 0; i = tti_item_after_open(i)) {
        tti_rect to = focus_rect(i);
        int sideways = key == TT_KEY_LEFT || key == TT_KEY_RIGHT;
        int across = apart(from.x, from.width, to.x, to.width);
        int down = apart(from.y, from.height, to.y, to.height);
        int ahead = key == TT_KEY_LEFT    ? to.x + to.width <= from.x
                    : key == TT_KEY_RIGHT ? to.x >= from.x + from.width
                    : key == TT_KEY_UP    ? to.y + to.height <= from.y
                                          : to.y >= from.y + from.height;
        int beside = sideways ? down : across;
        int distance = (sideways ? across : down) + (beside > 0 ? BESIDE + 4 * beside : 0);
        if (i != w->focus && can_focus(i) && ahead && distance < best_distance) {
            best = i;
            best_distance = distance;
        }
    }
    if (best >= 0)
        set_focus(window, best, 1);
}

/* ---- Our own title bar ---- */

tti_rect tti_input_title_bar(const tti_window *window)
{
    return (tti_rect){TTI_BORDER, TTI_BORDER, window->width - 2 * TTI_BORDER, TTI_TITLE_HEIGHT};
}

int tti_input_close_state(const tti_window *window)
{
    return closing.window >= 0 && window == &tti_windows[closing.window] && closing.over
               ? TTI_PRESSED
               : 0;
}

static int edges_at(const tti_window *w, int x, int y)
{
    int edges = 0;

    if (w->ours)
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

static void close_box_pointer(int what, int x, int y)
{
    int window = closing.window;
    tti_rect box = tti_title_close_box(tti_input_title_bar(&tti_windows[window]));
    int over = tti_rect_contains(box, x, y);

    tti_window_changed(window, box);
    closing.over = over;
    if (what == TTI_RELEASE || what == TTI_LEAVE) {
        closing.window = -1;
        if (what == TTI_RELEASE && over)
            tti_input_close(window);
    }
}

/* Returns 1 if our own title bar or frame used the event. */
static int title_pointer(int window, int what, int x, int y)
{
    const tti_window *w = &tti_windows[window];
    tti_rect bar = tti_input_title_bar(w);

    if (closing.window == window) {
        close_box_pointer(what, x, y);
        return 1;
    }
    if (!w->own_title || what != TTI_PRESS)
        return 0;
    if (tti_rect_contains(tti_title_close_box(bar), x, y)) {
        closing.window = window;
        close_box_pointer(what, x, y);
    } else if (edges_at(w, x, y) != 0) {
        tti_server->drag(window, edges_at(w, x, y));
    } else if (tti_rect_contains(bar, x, y)) {
        tti_server->drag(window, 0);
    } else {
        return 0;
    }
    return 1;
}

/* ---- The pointer ---- */

/* Checkboxes and options are too low for a finger. Half of the space above and below
 * belongs to them. */
static tti_rect touched(tti_rect rect)
{
    rect.y -= TTI_GAP / 2;
    rect.height += TTI_GAP;
    return rect;
}

static int is_over(int item, int x, int y)
{
    const tti_item *it = &tti_items[item];
    int is_low = it->kind == TTI_CHECK || it->kind == TTI_OPTIONS;

    return tti_rect_contains(is_low ? touched(it->rect) : it->rect, x, y) &&
           tti_rect_contains(it->view, x, y);
}

/* The last one that is there: what lies in a panel comes after the panel. */
static int item_at(int window, int x, int y)
{
    int found = -1;

    for (int i = tti_item_after_open(tti_windows[window].item); i >= 0; i = tti_item_after_open(i))
        if (tti_items[i].kind != TTI_MENU_TITLE && tti_items[i].kind != TTI_MENU_ENTRY &&
            is_over(i, x, y))
            found = i;
    return found;
}

static tti_scrolled scrolled(const tti_item *item)
{
    return (tti_scrolled){item->offset, item->seen, item->content};
}

static void press_tab(int pages, int x, int y)
{
    int number = 0;

    for (int i = tti_items[pages].first; i >= 0; i = tti_items[i].next) {
        if (!tti_items[i].disabled && tti_rect_contains(tti_layout_tab(i), x, y)) {
            set_focus(tti_items[pages].window, pages, 0);
            user_opens_page(pages, number);
            return;
        }
        number++;
    }
}

void tti_input_press_bar(int item, int x, int y)
{
    const tti_item *it = &tti_items[item];
    tti_rect bar = tti_layout_scroll_bar(it);
    int page = it->seen - TTI_SCROLL_STEP > 0 ? it->seen - TTI_SCROLL_STEP : it->seen;

    held.part = tti_scroll_bar_at(bar, scrolled(it), x, y);
    if (held.part == TTI_NOWHERE)
        return;
    held.item = item;
    held.from = y - tti_scroll_handle(bar, scrolled(it)).y;
    tti_input_changed(item);
    switch (held.part) {
    case TTI_ARROW_UP: tti_input_scroll_to(item, it->offset - TTI_SCROLL_STEP); break;
    case TTI_ARROW_DOWN: tti_input_scroll_to(item, it->offset + TTI_SCROLL_STEP); break;
    case TTI_ABOVE: tti_input_scroll_to(item, it->offset - page); break;
    case TTI_BELOW: tti_input_scroll_to(item, it->offset + page); break;
    default: break;
    }
}

void tti_input_drag_bar(int item, int y)
{
    const tti_item *it = &tti_items[item];
    tti_rect bar = tti_layout_scroll_bar(it);
    int hidden = it->content - it->seen;
    int top = tti_scroll_handle(bar, (tti_scrolled){0, it->seen, it->content}).y;
    int bottom = tti_scroll_handle(bar, (tti_scrolled){hidden, it->seen, it->content}).y;

    if (held.item == item && held.part == TTI_HANDLE && it->has_bar && bottom > top)
        tti_input_scroll_to(item, (int)((int64_t)(y - held.from - top) * hidden / (bottom - top)));
}

static tti_measure measure_of(const tti_item *item)
{
    return (tti_measure){item->least, item->most, item->value};
}

/* The nearest value that the steps reach. The last one can always be reached. */
static int stepped(const tti_item *it, int64_t value)
{
    int64_t steps = (value - it->least + it->step / 2) / it->step;

    if (value <= it->least)
        return it->least;
    if (value >= it->most || it->least + steps * it->step > it->most)
        return it->most;
    return (int)(it->least + steps * it->step);
}

/* Beside its handle, a slider moves by a tenth, not to where the finger is: it may
 * be the speed of a machine. */
static void press_slider(int item, int x, int y)
{
    const tti_item *it = &tti_items[item];
    tti_rect handle = tti_slider_handle(it->rect, measure_of(it));
    int target = stepped(it, tti_slider_value(it->rect, measure_of(it), x));
    int64_t tenth = ((int64_t)it->most - it->least) / 10;

    if (tti_rect_contains(tti_rect_grown(handle, TTI_SLIDER_HANDLE / 2), x, y)) {
        held.item = item;
        held.part = TTI_HANDLE;
        held.from = x - (handle.x + handle.width / 2);
        held.over = 1;
        tti_input_changed(item);
        return;
    }
    tenth = tenth < it->step ? it->step : tenth;
    if (target > it->value && target - (int64_t)it->value > tenth)
        target = stepped(it, it->value + tenth);
    else if (target < it->value && (int64_t)it->value - target > tenth)
        target = stepped(it, it->value - tenth);
    tti_input_user_value(item, target);
}

static void drag_slider(int item, int x)
{
    const tti_item *it = &tti_items[item];

    tti_input_user_value(item,
                         stepped(it, tti_slider_value(it->rect, measure_of(it), x - held.from)));
}

static int option_at(int item, int x, int y)
{
    const tti_item *it = &tti_items[item];

    for (int i = 0; i < it->entries->count; i++)
        if (tti_rect_contains(touched(tti_layout_option(it, i)), x, y))
            return i;
    return -1;
}

static void hold(int item, int entry)
{
    held.item = item;
    held.entry = entry;
    held.part = TTI_NOWHERE;
    held.over = 1;
    /* Tab goes on from here, but the frame is only for the keyboard. */
    set_focus(tti_items[item].window, item, 0);
}

static void press_item(int window, int x, int y)
{
    int item;

    if (tti_menu_title_at(window, x, y) >= 0) {
        tti_menu_open(tti_menu_title_at(window, x, y), 1);
        return;
    }
    tti_input_let_go();
    item = item_at(window, x, y);
    if (item < 0)
        return;
    if (tti_items[item].kind == TTI_PAGES) {
        press_tab(item, x, y);
    } else if (tti_items[item].kind == TTI_SCROLL) {
        tti_input_press_bar(item, x, y);
    } else if (!can_focus(item)) {
        return;
    } else if (tti_items[item].kind == TTI_SLIDER) {
        set_focus(window, item, 0);
        press_slider(item, x, y);
    } else if (tti_items[item].kind == TTI_DROPDOWN) {
        set_focus(window, item, 0);
        tti_menu_open(item, 1);
    } else if (tti_items[item].kind == TTI_OPTIONS) {
        int option = option_at(item, x, y);
        if (option >= 0 && !tti_items[item].entries->table[option].disabled) {
            tti_items[item].cursor = option;
            hold(item, option);
        }
    } else {
        hold(item, 0);
    }
}

/* The button was let go where it had been pressed. */
static void item_pressed(int item, int x, int y)
{
    const tti_item *it = &tti_items[item];

    if (it->disabled || !is_over(item, x, y))
        return;
    if (it->kind == TTI_BUTTON)
        tti_input_press(item, x, y, 0);
    else if (it->kind == TTI_CHECK)
        tti_input_user_value(item, !it->value);
    else if (it->kind == TTI_OPTIONS && option_at(item, x, y) == held.entry)
        tti_input_user_value(item, held.entry);
}

static void item_pointer(int window, int what, int x, int y)
{
    int item = held.item;

    if (what == TTI_PRESS) {
        press_item(window, x, y);
        return;
    }
    if (item < 0 || tti_items[item].window != window)
        return;
    if (what == TTI_MOVE) {
        int over = is_over(item, x, y);
        if (tti_items[item].kind == TTI_SLIDER) {
            drag_slider(item, x);
            return;
        }
        if (held.part == TTI_HANDLE)
            tti_input_drag_bar(item, y);
        else if (over != held.over)
            tti_input_changed(item);
        held.over = over;
        return;
    }
    held.item = -1;
    tti_input_changed(item);
    if (what == TTI_RELEASE)
        item_pressed(item, x, y);
}

/* Rounded down, also left of the window and above it. Far outside, it does not matter
 * how far: everything behind this can add and subtract without a second thought. */
static int units(int pixels, int scale)
{
    enum { FAR = 1000000 };

    pixels = pixels > FAR ? FAR : pixels < -FAR ? -FAR : pixels;
    return pixels < 0 ? -1 - (-1 - pixels) / scale : pixels / scale;
}

void tti_pointer(int window, int what, int x, int y, uint32_t time)
{
    const tti_window *w = &tti_windows[window];

    if (w->picture.scale == 0)
        return;
    x = units(x, w->picture.scale);
    y = units(y, w->picture.scale);
    tti_event_time(time);
    if (what != TTI_MOVE)
        alt_alone = 0;
    if (tti_menu_window() >= 0)
        tti_menu_pointer(window, what, x, y);
    else if (!title_pointer(window, what, x, y) && dialog_of(window) < 0)
        item_pointer(window, what, x, y);
    tti_event_time(0);
}

void tti_wheel(int window, int x, int y, int down, uint32_t time)
{
    const tti_window *w = &tti_windows[window];
    int item;

    if (tti_menu_window() >= 0)
        tti_menu_wheel(units(down, 1));
    if (w->picture.scale == 0 || tti_menu_window() >= 0 || dialog_of(window) >= 0)
        return;
    x = units(x, w->picture.scale);
    y = units(y, w->picture.scale);
    down = units(down, 1);
    tti_event_time(time);
    /* If the inner area is at its end, the one around it goes on. */
    for (item = item_at(window, x, y); item >= 0; item = tti_items[item].parent) {
        int before = tti_items[item].offset;
        if (tti_items[item].kind != TTI_SCROLL)
            continue;
        tti_input_scroll_to(item, before + down);
        if (tti_items[item].offset != before)
            break;
    }
    tti_event_time(0);
}

/* ---- The keyboard ---- */

/* Lower case for the Latin letters up to U+017F. In Unicode the capital mostly
 * comes right before its small letter. */
static int lower_case(int key)
{
    int in_latin_1 = key >= 0xC0 && key <= 0xDE && key != 0xD7;
    int even_capitals = (key >= 0x100 && key <= 0x137 && key != 0x130 && key != 0x131) ||
                        (key >= 0x14A && key <= 0x177);
    int odd_capitals = (key >= 0x139 && key <= 0x148) || (key >= 0x179 && key <= 0x17E);

    if ((key >= 'A' && key <= 'Z') || in_latin_1)
        return key + 32;
    if ((even_capitals && key % 2 == 0) || (odd_capitals && key % 2 == 1))
        return key + 1;
    return key == 0x178 ? 0xFF : key;
}

int tti_key_upper_case(int key)
{
    if (key == 0xFF)
        return 0x178;
    if (lower_case(key - 32) == key)
        return key - 32;
    return lower_case(key - 1) == key ? key - 1 : key;
}

static int is_letter(int key)
{
    return (key >= 'a' && key <= 'z') || (key >= 0xDF && key <= 0x17F && key != 0xF7);
}

void tti_key_simplify(int *key, int *modifiers)
{
    if (*key <= ' ' || *key >= TT_KEY_LEFT || *key == TT_KEY_DELETE)
        return;
    *key = lower_case(*key);
    /* Which keys need Shift depends on the keyboard: '+' does on some. So
     * Shift only counts for letters, and only beside Ctrl or Alt. */
    if (!is_letter(*key) || !(*modifiers & (TT_CTRL | TT_ALT)))
        *modifiers &= ~TT_SHIFT;
}

/* The item in this window that has this key, and can be pressed. */
static int item_for_key(int window, int key, int modifiers)
{
    for (int i = tti_item_after_open(tti_windows[window].item); i >= 0; i = tti_item_after_open(i))
        for (int k = 0; k < TTI_KEYS_MOST; k++)
            if (tti_items[i].keys[k].key == key && tti_items[i].keys[k].modifiers == modifiers &&
                !tti_items[i].disabled)
                return i;
    return -1;
}

static void let_key_go(void)
{
    if (key_held.item >= 0)
        tti_input_changed(key_held.item);
    key_held.item = key_held.window = -1;
}

/* The button looks pressed as long as the key is down, but counts at once. */
static void press_with_key(int item, int code, int modifiers)
{
    let_key_go();
    if (tti_items[item].kind == TTI_BUTTON) {
        key_held.item = item;
        key_held.window = tti_items[item].window;
        key_held.code = code;
        tti_input_changed(item);
    }
    if (tti_items[item].kind == TTI_CHECK)
        tti_input_user_value(item, !tti_items[item].value);
    else
        tti_input_press(item, 0, 0, modifiers);
}

/* The arrows only move the frame from one option to the next. Who passes by must not
 * change anything: Space or Enter does that. 0 if there is no other one there. */
static int options_key(int item, int key)
{
    tti_item *it = &tti_items[item];
    int sideways = key == TT_KEY_LEFT || key == TT_KEY_RIGHT;
    int step = sideways ? 1 : it->columns;
    int option = it->cursor;

    if (key != TT_KEY_UP && key != TT_KEY_DOWN && !sideways)
        return 0;
    step = key == TT_KEY_LEFT || key == TT_KEY_UP ? -step : step;
    option = usable_option(item, option + step, step);
    if (option < 0 || (sideways && option / it->columns != it->cursor / it->columns))
        return 0;
    it->cursor = option;
    tti_input_changed(item);
    reveal(item);
    return 1;
}

static int slider_key(int item, int key)
{
    const tti_item *it = &tti_items[item];
    int64_t value = it->value;

    switch (key) {
    case TT_KEY_LEFT: value -= it->step; break;
    case TT_KEY_RIGHT: value += it->step; break;
    case TT_KEY_HOME: value = it->least; break;
    case TT_KEY_END: value = it->most; break;
    default: return 0;
    }
    tti_input_user_value(item, stepped(it, value));
    return 1;
}

/* Page Up and Page Down scroll, and with Ctrl they turn pages. The arrows do it
 * where the focus is on a scrolled area or on tabs. 1 if it was one of them. */
static int holder_key(int window, int key, int modifiers)
{
    const tti_window *w = &tti_windows[window];
    int kind = w->focus >= 0 && w->focus_shown ? tti_items[w->focus].kind : 0;
    int back = key == TT_KEY_PAGE_UP || key == TT_KEY_UP || key == TT_KEY_LEFT;
    int item;

    if (key == TT_KEY_PAGE_UP || key == TT_KEY_PAGE_DOWN) {
        item = around(window, w->focus, modifiers == TT_CTRL ? TTI_PAGES : TTI_SCROLL);
        if (item < 0 || (modifiers & ~TT_CTRL) != 0)
            return 0;
        if (modifiers == TT_CTRL)
            open_page_beside(item, back);
        else
            tti_input_scroll_to(item, tti_items[item].offset +
                                (back ? -tti_items[item].seen : tti_items[item].seen));
        return 1;
    }
    if (modifiers != 0 || kind == 0 || !can_focus(w->focus))
        return 0;
    if (kind == TTI_OPTIONS)
        return options_key(w->focus, key);
    if (kind == TTI_SLIDER)
        return slider_key(w->focus, key);
    if (kind == TTI_PAGES && (key == TT_KEY_LEFT || key == TT_KEY_RIGHT)) {
        open_page_beside(w->focus, back);
        return 1;
    }
    if (kind == TTI_SCROLL && (key == TT_KEY_UP || key == TT_KEY_DOWN)) {
        int before = tti_items[w->focus].offset;
        tti_input_scroll_to(w->focus, before + (back ? -TTI_SCROLL_STEP : TTI_SCROLL_STEP));
        return tti_items[w->focus].offset != before; /* at its end, the focus moves on */
    }
    return 0;
}

/* Keys that move the focus and press what has it. 1 if it was one of them. */
static int focus_key(int window, int code, int key, int modifiers)
{
    const tti_window *w = &tti_windows[window];

    if (modifiers & (TT_CTRL | TT_ALT))
        return 0;
    if (key == TT_KEY_TAB) {
        move_focus(window, (modifiers & TT_SHIFT) != 0);
        return w->focus >= 0;
    }
    if (key == TT_KEY_LEFT || key == TT_KEY_RIGHT || key == TT_KEY_UP || key == TT_KEY_DOWN) {
        move_focus_towards(window, key);
        return w->focus >= 0;
    }
    if ((key == ' ' || key == TT_KEY_ENTER) && w->focus >= 0 && w->focus_shown) {
        int kind = tti_items[w->focus].kind;
        if (!can_focus(w->focus))
            return 1;
        if (kind == TTI_BUTTON || kind == TTI_CHECK)
            press_with_key(w->focus, code, modifiers);
        else if (kind == TTI_OPTIONS && !tti_items[w->focus].entries
                                             ->table[tti_items[w->focus].cursor].disabled)
            tti_input_user_value(w->focus, tti_items[w->focus].cursor);
        else if (kind == TTI_DROPDOWN)
            tti_menu_open(w->focus, 0);
        return 1;
    }
    return 0;
}

static void key_up(int window, int code, int key)
{
    if (code == key_held.code)
        let_key_go();
    if (key == TTI_KEY_ALT && alt_alone) {
        alt_alone = 0;
        if (tti_menu_window() >= 0)
            tti_menu_close();
        else if (dialog_of(window) < 0)
            tti_menu_open_for(window, 0);
    }
}

static void key_down(int window, int code, int key, int modifiers)
{
    tt_event event = {0};
    int plain_key = key;
    int plain_modifiers = modifiers;
    int item;

    alt_alone = key == TTI_KEY_ALT && (modifiers & ~TT_ALT) == 0;
    if (key == TTI_KEY_ALT || key == 0)
        return;
    if (tti_menu_window() >= 0) {
        tti_menu_key(key, modifiers);
        return;
    }
    /* Some servers let the owner cover its dialog. Then the keyboard still has
     * to reach it. */
    while (dialog_of(window) >= 0)
        window = dialog_of(window);
    tti_key_simplify(&plain_key, &plain_modifiers);
    item = item_for_key(window, plain_key, plain_modifiers);
    if (item >= 0) {
        press_with_key(item, code, modifiers);
        return;
    }
    if (holder_key(window, key, modifiers) || focus_key(window, code, key, modifiers) ||
        (key == TT_KEY_F1 + 9 && modifiers == 0 && tti_menu_open_for(window, 0)) ||
        (plain_modifiers == TT_ALT && tti_menu_open_for(window, plain_key)) ||
        tti_windows[window].ours)
        return;
    if (key == TT_KEY_ESCAPE && modifiers == 0 && tti_windows[window].kind == TTI_DIALOG) {
        tti_input_close(window);
        return;
    }
    event.type = TT_EVENT_KEY;
    event.window = tti_item_handle(tti_windows[window].item);
    event.key = key;
    event.modifiers = modifiers;
    tti_event_add(&event);
}

void tti_key(int window, int down, int code, int key, int modifiers, uint32_t time)
{
    tti_event_time(time);
    if (down)
        key_down(window, code, key, modifiers);
    else
        key_up(window, code, key);
    tti_event_time(0);
}

/* The menu stays open: opening it is itself a reason for the window to lose the
 * keyboard. If the user goes elsewhere, the server or the carrier closes it. */
void tti_keyboard_left(int window)
{
    alt_alone = 0;
    if (key_held.window == window)
        let_key_go();
}
