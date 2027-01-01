#include "input.h"
#include "edit_menu.h"
#include "area.h"
#include "carrier.h"
#include "clipboard.h"
#include "event.h"
#include "field.h"
#include "image.h"
#include "item.h"
#include "layout.h"
#include "look.h"
#include "menu.h"
#include "paint.h"
#include "tabs.h"
#include "rows.h"
#include "twotone.h"

#include <limits.h>

/* There is one pointer and one keyboard, so one of each of these is enough.
 * -1 means none. */

/* What the pointer holds down. A button only counts if the pointer is still over
 * it when it is let go. */
static struct {
    int item, over;
    int part;  /* of a scroll bar or slider: TTI_HANDLE and so on */
    int from;  /* where the handle was taken. Of a scroll bar: how far from its upper end */
    int is_below; /* it is the bar at the bottom of a text area */
    int value; /* of a slider, at that moment */
    int entry; /* of options; of tabs: the page */
} held = {-1, 0, TTI_NOWHERE, 0, 0, 0, 0};

/* The button that a key holds down. It has been pressed already. */
static struct {
    int item, window, code;
} key_held = {-1, -1, 0};

/* The window whose close box is held down. */
static struct {
    int window, over;
} closing = {-1, 0};

/* Where the pointer was last, in pixels of its window. Only pictures need it that exactly. */
static struct {
    int x, y;
} pixel;

static int modifiers_down; /* for clicks: see tti_modifiers() */
static int alt_alone; /* Alt is down, and nothing else happened since */

/* ---- What belongs to a window ---- */

static void user_event(const tt_event *event);

/* The dialog that was opened last, or -1. */
static int dialog_of(int window)
{
    int last = -1;

    /* What stops a window stops its tools, too: they may change what the user is asked about. */
    if (tti_windows[window].kind == TTI_TOOL)
        last = dialog_of(tti_windows[window].owner);
    if (last >= 0)
        return last;
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (tti_windows[i].kind == TTI_DIALOG && tti_windows[i].open &&
            tti_windows[i].owner == window &&
            (last < 0 || tti_windows[i].number > tti_windows[last].number))
            last = i;
    return last;
}

static tt_event event_in(int window, int type)
{
    return (tt_event){.type = type, .window = tti_item_handle(tti_windows[window].item)};
}

void tti_input_close(int window)
{
    tt_event event = event_in(window, TT_EVENT_CLOSE);

    if (tti_windows[window].ours)
        tti_window_close(window);
    else
        user_event(&event);
}

void tti_input_changed(int item)
{
    const tti_item *it = &tti_items[item];

    if (tti_item_is_row_of_menu(it->kind)) {
        if (tti_menu_window_of(item) >= 0)
            tti_window_changed(tti_menu_window_of(item), it->rect);
        return;
    } else if (it->kind == TTI_WINDOW) {
        tti_window_changed_all(it->window);
    } else {
        if (it->kind == TTI_DROPDOWN && tti_menu_window_of(item) >= 0) /* and its scroll bar */
            tti_window_changed_all(tti_menu_window_of(item));
        tti_window_changed(it->window, tti_rect_grown(it->rect, TTI_REACH));
    }
}

/* The window that the server gives the keyboard, or -1. */
static int keyboard_at = -1;

void tti_input_forget(int window)
{
    if (held.item >= 0 && tti_items[held.item].window == window)
        held.item = -1;
    if (key_held.window == window)
        key_held.item = key_held.window = -1;
    if (closing.window == window)
        closing.window = -1;
    if (keyboard_at == window)
        keyboard_at = -1;
    tti_menu_forget(window);
    alt_alone = 0;
}

/* To the program, which has asked for it with tt_set_pointer(). */
static void tell_pointer(int picture, int type, int value)
{
    tt_event event = event_in(tti_items[picture].window, type);
    tti_rect place = tti_image_place(&tti_items[picture]);

    event.item = tti_item_handle(picture);
    event.value = value;
    event.x = pixel.x - place.x;
    event.y = pixel.y - place.y;
    event.modifiers = modifiers_down;
    /* Who only moves the pointer has not finished typing a number. */
    if (type == TT_EVENT_POINTER && value == TT_POINTER_MOVE)
        tti_event_add(&event);
    else
        user_event(&event);
}

void tti_input_let_go(void)
{
    int item = held.item;

    held.item = -1;
    if (item >= 0 && tti_items[item].kind == TTI_PICTURE)
        tell_pointer(item, TT_EVENT_POINTER, TT_POINTER_RELEASE);
    else if (item >= 0)
        tti_input_changed(item);
    if (closing.window >= 0)
        tti_window_changed_all(closing.window);
    closing.window = -1;
}

void tti_input_title_gone(int window)
{
    if (closing.window == window)
        closing.window = -1;
}

static void let_key_go(void);

/* The user looks elsewhere: others may look here. */
void tti_input_hide_password(int window)
{
    int focus = tti_windows[window].focus;

    if (focus >= 0 && tti_field_is(focus))
        tti_field_hide(focus);
}

void tti_input_covered(int window)
{
    tti_input_hide_password(window);
    if (tti_menu_window() >= 0 && tti_windows[tti_menu_window()].owner == window)
        tti_menu_close();
    tti_input_let_go();
    let_key_go();
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (tti_windows[i].kind == TTI_TOOL && tti_windows[i].owner == window)
            tti_input_covered(i);
}

int tti_input_scroll_part(int item) { return item == held.item ? held.part : TTI_NOWHERE; }

int tti_input_tab_part(int pages, int *page)
{
    *page = held.entry;
    return pages == held.item && held.over ? held.part : TTI_NO_TAB;
}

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

/* What an item does not explain itself, the one around it may explain. */
static const char *help_of(int item)
{
    for (; item >= 0; item = tti_items[item].parent)
        if (tti_items[item].help != NULL)
            return tti_items[item].help;
    return "";
}

const char *tti_input_help(int window)
{
    const tti_window *w = &tti_windows[window];
    int selected = tti_menu_selected();

    if (selected >= 0 && tti_items[selected].window == window)
        return help_of(selected);
    if (w->hovered >= 0)
        return help_of(w->hovered);
    return help_of(w->focus >= 0 && w->focus_shown ? w->focus : w->item);
}

/* The user pressed a button or chose from a menu. A dialog has nothing to say
 * to the program; every button closes it. */
void tti_input_press(int item, int x, int y, int modifiers)
{
    int window = tti_items[item].window;
    tt_event event = event_in(window, TT_EVENT_PRESS);

    if (tti_windows[window].ours) {
        tti_window_close(window);
        return;
    }
    event.item = tti_item_handle(item);
    event.modifiers = modifiers;
    event.x = x;
    event.y = y;
    user_event(&event);
}

void tti_input_tell(int type, int item)
{
    tt_event event = event_in(tti_items[item].window, type);

    event.item = tti_item_handle(item);
    if (type == TT_EVENT_CHANGE && tti_items[item].kind == TTI_PAGES)
        event.value = tti_item_handle(tti_item_page(item, tti_items[item].value));
    if (type == TT_EVENT_SIZE) /* that is not something the user says */
        tti_event_add(&event);
    else
        user_event(&event);
}

void tti_input_tell_change(int item) { tti_input_tell(TT_EVENT_CHANGE, item); }

void tti_input_user_value(int item, int value)
{
    if (tti_items[item].value == value)
        return;
    tti_items[item].value = value;
    tti_input_changed(item);
    tti_input_tell_change(item);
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

/* Is it on a page that is open? */
static int is_open(int item)
{
    for (int i = item; tti_items[i].parent >= 0; i = tti_items[i].parent)
        if (tti_items[i].kind == TTI_PAGE &&
            i != tti_item_page(tti_items[i].parent, tti_items[tti_items[i].parent].value))
            return 0;
    return 1;
}

int tti_input_is_left_out(int item)
{
    int narrow = tti_windows[tti_items[item].window].is_narrow;

    while (item >= 0) {
        if (tti_items[item].hidden || (tti_items[item].optional && narrow))
            return 1;
        /* What stands behind an option goes away together with it. */
        item = tti_items[item].stands_behind != 0 ? tti_item_find(tti_items[item].stands_behind)
                                                  : tti_items[item].parent;
    }
    return 0;
}

/* Can the user see it, at least after scrolling? */
static int is_present(int item) { return !tti_input_is_left_out(item) && is_open(item); }

static int can_focus(int item)
{
    if (tti_input_is_left_out(item))
        return 0;
    switch (tti_items[item].kind) {
    case TTI_FIELD:
    case TTI_NUMBER:
    case TTI_AREA:
    case TTI_LOG:
    case TTI_LIST:
    case TTI_TABLE:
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
    return open >= 0 ? tti_rect_common(tti_tab_rect(open), tti_tabs_room(item))
                     : tti_items[item].rect;
}

void tti_input_scroll_to(int item, int64_t offset)
{
    tti_item *it = &tti_items[item];

    if (offset > it->content - it->seen)
        offset = it->content - it->seen;
    if (offset < 0 || !it->has_bar)
        offset = 0;
    if (offset == it->offset)
        return;
    it->offset = offset;
    if (tti_rows_are(item)) { /* the user looks elsewhere now */
        it->entries->wanted = -1;
        it->entries->in_middle = 0;
    }
    if (it->kind == TTI_AREA || it->kind == TTI_LOG)
        tti_area_scrolled(item);
    if (it->kind == TTI_SCROLL)
        tti_window_arrange(it->window); /* everything in it moves */
    else
        tti_input_changed(item);
}

/* Scrolls until the item can be seen, if it lies in a scrolled area. */
static void reveal(int item)
{
    tti_rect rect;

    tti_window_settle(tti_items[item].window); /* or it would be where it was before */
    rect = tti_rect_grown(focus_rect(item), TTI_REACH);

    for (int i = tti_items[item].parent; i >= 0; i = tti_items[i].parent) {
        tti_rect room = tti_layout_inside(&tti_items[i]);
        int64_t before = tti_items[i].offset;
        if (tti_items[i].kind != TTI_SCROLL)
            continue;
        if (rect.y < room.y || rect.height > room.height)
            tti_input_scroll_to(i, before - (room.y - rect.y));
        else if (rect.y + rect.height > room.y + room.height)
            tti_input_scroll_to(i, before + rect.y + rect.height - room.y - room.height);
        rect.y -= tti_items[i].offset - before;
    }
}

static int can_write(int item) { return tti_field_is(item) && tti_items[item].kind != TTI_LOG; }

static void set_focus(int window, int item, int shown)
{
    tti_window *w = &tti_windows[window];
    int before = w->focus;

    if (before >= 0)
        tti_input_changed(before);
    if (item != before)
        tti_clipboard_forget_question();
    /* The keyboard comes to the option that is chosen. */
    if (item >= 0 && item != w->focus && shown && tti_items[item].kind == TTI_OPTIONS)
        tti_items[item].cursor = tti_items[item].value >= 0 ? tti_items[item].value
                                                            : usable_option(item, 0, 1);
    if (item >= 0 && item != w->focus && tti_rows_are(item))
        tti_rows_enter(item);
    w->focus = item;
    /* Who types has to see where, also after a click. */
    w->focus_shown = item >= 0 && (shown || tti_field_is(item));
    if (before >= 0 && before != item && tti_field_is(before))
        tti_field_leave(before);
    tti_server->text_input(window, item >= 0 && can_write(item));
    if (item >= 0)
        tti_input_changed(item);
    if (w->focus_shown)
        reveal(item);
}

/* Not with a click, which also says where in the text. */
static void focus_without_pointer(int window, int item)
{
    tti_windows[window].hovered = -1; /* what the user does last is explained */
    set_focus(window, item, 1);
    if (tti_field_is(item))
        tti_field_enter(item);
}

int tti_input_focus(int item)
{
    if (!can_focus(item) || !is_open(item))
        return 0;
    focus_without_pointer(tti_items[item].window, item);
    return 1;
}

void tti_input_resized(int window)
{
    if (tti_windows[window].focus >= 0 && tti_windows[window].focus_shown)
        reveal(tti_windows[window].focus);
}

void tti_input_opened(int window)
{
    int focus = tti_windows[window].focus;

    tti_server->text_input(window, focus >= 0 && can_write(focus));
}

int tti_input_has_focus(int item)
{
    return tti_windows[tti_items[item].window].focus == item && !tti_items[item].disabled;
}

/* The program may ask for a number as soon as it hears of anything else, also from another
 * window. It must not get the old one: it may start a machine with it. */
static void user_event(const tt_event *event)
{
    for (int i = 0; i < TTI_WINDOWS_MOST; i++) {
        int focus = tti_windows[i].kind == 0 ? -1 : tti_windows[i].focus;
        if (focus >= 0 && tti_field_is(focus))
            tti_field_finish(focus);
    }
    tti_event_add(event);
}

static int is_in(int item, int outer)
{
    while (item >= 0 && item != outer)
        item = tti_items[item].parent;
    return item == outer;
}

/* What cannot be seen any more cannot be held either. */
static void let_go_of_unseen(int window)
{
    int menu = tti_menu_window() < 0 ? -1 : tti_windows[tti_menu_window()].item;

    if (menu >= 0 && tti_items[menu].kind == TTI_CONTEXT)
        menu = tti_items[menu].belongs_to;
    if (held.item >= 0 && !is_present(held.item))
        tti_input_let_go();
    if (key_held.item >= 0 && !is_present(key_held.item))
        let_key_go();
    if (menu >= 0 && !is_present(menu))
        tti_menu_close();
    if (tti_windows[window].hovered >= 0 && !is_present(tti_windows[window].hovered))
        tti_windows[window].hovered = -1;
}

/* Whoever changes to another document wants to go on writing there. */
void tti_input_enter_page(int pages)
{
    int page = tti_item_page(pages, tti_items[pages].value);

    for (int i = page; i >= 0 && is_in(i, page); i = tti_item_after_open(i))
        if (can_focus(i)) {
            set_focus(tti_items[pages].window, i, 0);
            return;
        }
}

void tti_input_open_page(int pages, int number)
{
    tti_window *w = &tti_windows[tti_items[pages].window];
    int was_inside = w->focus >= 0 && w->focus != pages && is_in(w->focus, pages);

    if (tti_items[pages].value == number)
        return;
    tti_items[pages].value = number;
    let_go_of_unseen(tti_items[pages].window);
    if (w->focus >= 0 && !is_open(w->focus))
        set_focus(tti_items[pages].window, pages, w->focus_shown);
    if (tti_items[pages].tabs != 0 && was_inside)
        tti_input_enter_page(pages);
    tti_window_arrange(tti_items[pages].window);
}

/* The user did it, so the program has to know. */
static void user_opens_page(int pages, int number)
{
    if (tti_items[pages].value == number)
        return;
    tti_input_open_page(pages, number);
    tti_input_tell_change(pages);
}

void tti_input_remove(int item)
{
    tti_window *w = &tti_windows[tti_items[item].window];

    tti_menu_close();
    tti_input_let_go();
    if (key_held.item >= 0 && is_in(key_held.item, item))
        let_key_go();
    if (w->focus >= 0 && is_in(w->focus, item))
        set_focus(tti_items[item].window, -1, 0);
    w->hovered = -1;
    for (int i = 0; i < tti_item_count; i++)
        if (tti_items[i].kind != 0 && is_in(i, item)) {
            tti_event_forget(0, tti_item_handle(i));
            w->coloured -= tti_items[i].kind == TTI_PICTURE;
            w->coloured -= tti_items[i].has_colours;
        }
}

void tti_input_hidden(int item)
{
    int window = tti_items[item].window;
    int focus = tti_windows[window].focus;

    let_go_of_unseen(window);
    if (focus >= 0 && tti_input_is_left_out(focus))
        set_focus(window, -1, 0);
}

void tti_input_disabled(int item)
{
    if (held.item == item)
        tti_input_let_go();
    if (tti_field_is(item))
        tti_field_give_up(item);
    if (tti_items[item].kind != TTI_MENU_ENTRY && tti_menu_window_of(item) >= 0)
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

/* 1 if there is a page with this number. If it is disabled, nothing happens. */
static int open_page_number(int pages, int number)
{
    int page = pages < 0 ? -1 : tti_item_page(pages, number);

    if (page >= 0 && !tti_items[page].disabled && number != tti_items[pages].value)
        user_opens_page(pages, number);
    return page >= 0;
}

/* The scrolled area or the pages that this item is in, itself included; or else
 * the first ones in the window; or -1. */
static int around(int window, int item, int kind)
{
    for (int i = item; i >= 0; i = tti_items[i].parent)
        if (tti_items[i].kind == kind && (kind != TTI_SCROLL || tti_items[i].has_bar) &&
            !tti_input_is_left_out(i))
            return i;
    for (int i = tti_item_after_open(tti_windows[window].item); i >= 0; i = tti_item_after_open(i))
        if (tti_items[i].kind == kind && (kind != TTI_SCROLL || tti_items[i].has_bar) &&
            !tti_input_is_left_out(i))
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
        focus_without_pointer(window, before);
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
        focus_without_pointer(window, best);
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
        if (!tti_item_is_of_menu(tti_items[i].kind) && is_over(i, x, y))
            found = i;
    return found;
}

/* A text area has a bar also when all of it can be seen. */
static tti_scrolled scrolled(const tti_item *item)
{
    return (tti_scrolled){item->offset, item->seen,
                          item->content > item->seen ? item->content : item->seen, 0};
}

static tti_scrolled scrolled_across(const tti_item *item)
{
    int seen = tti_area_width(item);
    int64_t widest = item->field->widest;

    return (tti_scrolled){item->field->across, seen, widest > seen ? widest : seen, 1};
}

/* 1 if there is such a bar at this point. */
static int is_on_bar(const tti_item *item, int x, int y)
{
    return (item->has_bar && tti_rect_contains(tti_layout_scroll_bar(item), x, y)) ||
           (item->has_bar_below && tti_rect_contains(tti_layout_bar_below(item), x, y));
}

tti_rect tti_input_bar_handle(int item)
{
    return tti_scroll_handle(tti_layout_scroll_bar(&tti_items[item]), scrolled(&tti_items[item]));
}

void tti_input_draw_bar(tti_picture *picture, int item)
{
    const tti_item *it = &tti_items[item];
    int pressed = tti_input_scroll_part(item);

    if (it->has_bar)
        tti_paint_scroll_bar(picture, tti_layout_scroll_bar(it), scrolled(it),
                             held.is_below ? TTI_NOWHERE : pressed);
    if (it->has_bar_below)
        tti_paint_scroll_bar(picture, tti_layout_bar_below(it), scrolled_across(it),
                             held.is_below ? pressed : TTI_NOWHERE);
}

static int number_of(int page)
{
    int number = 0;

    for (int i = tti_items[tti_items[page].parent].first; i != page; i = tti_items[i].next)
        number++;
    return number;
}

static void tell(int type, int item)
{
    tt_event event = event_in(tti_items[item].window, type);

    event.item = tti_item_handle(item);
    user_event(&event);
}

/* A tab opens at once. The cross and the + count when they are let go. */
static void press_tab(int pages, int x, int y)
{
    int page;
    int part = tti_tabs_at(pages, x, y, &page);

    if (part == TTI_TABS_LEFT || part == TTI_TABS_RIGHT)
        tti_tabs_step(pages, part == TTI_TABS_LEFT);
    if (part == TTI_NO_TAB || (part == TTI_TAB && tti_items[page].disabled))
        return;
    if (part == TTI_TAB) {
        set_focus(tti_items[pages].window, pages, 0);
        user_opens_page(pages, number_of(page));
        if (tti_items[pages].tabs != 0)
            tti_input_enter_page(pages);
        return;
    }
    held.item = pages;
    held.part = part;
    held.entry = page;
    held.over = 1;
    tti_input_changed(pages);
}

static int is_over_part(int pages, int x, int y)
{
    int page;

    return tti_tabs_at(pages, x, y, &page) == held.part && page == held.entry;
}

/* With the bar that is held. */
static void scroll_held(int item, int64_t offset)
{
    if (held.is_below)
        tti_area_scroll_across(item, offset);
    else
        tti_input_scroll_to(item, offset);
}

void tti_input_press_bar(int item, int x, int y)
{
    const tti_item *it = &tti_items[item];
    int is_below = it->has_bar_below && tti_rect_contains(tti_layout_bar_below(it), x, y);
    tti_rect bar = is_below ? tti_layout_bar_below(it) : tti_layout_scroll_bar(it);
    tti_scrolled now = is_below ? scrolled_across(it) : scrolled(it);
    tti_rect handle = tti_scroll_handle(bar, now);
    int page = now.seen - TTI_SCROLL_STEP > 0 ? now.seen - TTI_SCROLL_STEP : now.seen;

    held.part = tti_scroll_bar_at(bar, now, x, y);
    if (held.part == TTI_NOWHERE)
        return;
    held.item = item;
    held.is_below = is_below;
    held.from = is_below ? x - handle.x : y - handle.y;
    tti_input_changed(item);
    switch (held.part) {
    case TTI_ARROW_UP: scroll_held(item, now.offset - TTI_SCROLL_STEP); break;
    case TTI_ARROW_DOWN: scroll_held(item, now.offset + TTI_SCROLL_STEP); break;
    case TTI_ABOVE: scroll_held(item, now.offset - page); break;
    case TTI_BELOW: scroll_held(item, now.offset + page); break;
    default: break;
    }
}

void tti_input_drag_bar(int item, int x, int y)
{
    const tti_item *it = &tti_items[item];
    int has_bar = held.is_below ? it->has_bar_below : it->has_bar;
    tti_rect bar = held.is_below ? tti_layout_bar_below(it) : tti_layout_scroll_bar(it);
    tti_scrolled first;
    tti_scrolled last;
    tti_rect top;
    tti_rect bottom;
    int way;

    if (held.item != item || held.part != TTI_HANDLE || !has_bar)
        return;
    first = last = held.is_below ? scrolled_across(it) : scrolled(it);
    first.offset = 0;
    last.offset = last.all - last.seen;
    top = tti_scroll_handle(bar, first);
    bottom = tti_scroll_handle(bar, last);
    way = held.is_below ? bottom.x - top.x : bottom.y - top.y;
    if (way > 0)
        scroll_held(item, ((held.is_below ? x - top.x : y - top.y) - held.from) * last.offset /
                              way);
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
        held.from = x;
        held.value = it->value;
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

/* Counts from where the handle was taken. A slider can have more steps than pixels, and
 * then the place of the handle does not say the value: it must not change only because
 * somebody touches it. */
static void drag_slider(int item, int x)
{
    const tti_item *it = &tti_items[item];
    tti_measure before = {it->least, it->most, held.value};
    int middle = tti_slider_handle(it->rect, before).x + TTI_SLIDER_HANDLE / 2;
    int64_t away = (int64_t)tti_slider_value(it->rect, before, middle + x - held.from) -
                   tti_slider_value(it->rect, before, middle);

    if (held.part == TTI_HANDLE)
        tti_input_user_value(item, x == held.from ? held.value : stepped(it, held.value + away));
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

/* The buttons beside a number, a scroll bar, or the text. */
static void press_field(int item, int x, int y, int clicks)
{
    int part = tti_field_button_at(item, x, y);

    set_focus(tti_items[item].window, item, 1);
    if (is_on_bar(&tti_items[item], x, y)) {
        tti_input_press_bar(item, x, y);
        return;
    }
    held.item = item;
    held.part = part;
    if (part == TTI_NOWHERE)
        tti_field_press(item, x, y, clicks);
    else
        tti_field_press_button(item, part);
    tti_input_changed(item);
}

static int is_near(int x, int y, int other_x, int other_y, int most)
{
    return x - other_x <= most && other_x - x <= most && y - other_y <= most &&
           other_y - y <= most;
}

/* How many times the user clicked here in a short time: 1, 2 or 3. near is in logical
 * units. */
static int count_clicks(int window, int x, int y, uint32_t time, int near)
{
    enum { QUICK = 400 }; /* milliseconds */
    static struct {
        int window, x, y, count;
        uint32_t time;
    } last;
    int is_same = window == last.window && time != 0 && time - last.time <= QUICK &&
                  is_near(x, y, last.x, last.y, near);

    last.count = is_same ? last.count % 3 + 1 : 1;
    last.window = window;
    last.x = x;
    last.y = y;
    last.time = time;
    return last.count;
}

static void press_rows(int item, int x, int y, int clicks)
{
    set_focus(tti_items[item].window, item, 0);
    tti_input_changed(item); /* the chosen row gets black */
    if (is_on_bar(&tti_items[item], x, y))
        tti_input_press_bar(item, x, y);
    else
        tti_rows_press(item, x, y, clicks, modifiers_down);
}

/* The picture at this item that wants to hear of the pointer: itself, or what it lies on; or -1. */
static int picture_under(int item)
{
    while (item >= 0 && !tti_items[item].has_pointer)
        item = tti_items[item].parent;
    return item;
}

/* It has no focus, and looks the same when it is held. */
static void press_picture(int item)
{
    held.item = item;
    held.part = TTI_NOWHERE;
    tell_pointer(item, TT_EVENT_POINTER, TT_POINTER_PRESS);
}

static void press_item(int window, int x, int y, uint32_t time)
{
    /* In a text, two letters are two places. A row is one, and a finger is not exact. */
    enum { NEAR = 4, NEAR_IN_ROWS = 24 };
    int item = item_at(window, x, y);
    int clicks = count_clicks(window, x, y, time,
                              item >= 0 && tti_rows_are(item) ? NEAR_IN_ROWS : NEAR);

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
    } else if (tti_items[item].has_pointer) {
        press_picture(item);
    } else if (!can_focus(item)) {
        return;
    } else if (tti_field_is(item)) {
        press_field(item, x, y, clicks);
    } else if (tti_rows_are(item)) {
        press_rows(item, x, y, clicks);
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
    /* The program may have disabled this one option since the press. */
    if (it->kind == TTI_OPTIONS && usable_option(item, held.entry, 1) != held.entry)
        return;
    if (it->kind == TTI_PAGES) {
        if (is_over_part(item, x, y) && held.part == TTI_TAB_CROSS)
            tell(TT_EVENT_TAB_CLOSE, held.entry);
        else if (is_over_part(item, x, y) && held.part == TTI_TAB_NEW)
            tell(TT_EVENT_TAB_NEW, item);
    } else if (it->kind == TTI_BUTTON)
        tti_input_press(item, x, y, 0);
    else if (it->kind == TTI_CHECK)
        tti_input_user_value(item, !it->value);
    else if (it->kind == TTI_OPTIONS && option_at(item, x, y) == held.entry)
        tti_input_user_value(item, held.entry);
}

/* ---- Context menus ---- */

/* The context menu that the program gave to this item, or -1. */
static int own_context_of(int item)
{
    int root = tti_windows[tti_items[item].window].item;

    for (int i = tti_items[root].first; i >= 0; i = tti_items[i].next)
        if (tti_items[i].kind == TTI_CONTEXT && !tti_items[i].edits &&
            tti_items[i].belongs_to == item && tti_items[i].first >= 0)
            return i;
    return -1;
}

/* That of the item, or of what it lies in; or -1. A field has one by itself. */
static int context_of(int item)
{
    for (; item >= 0; item = tti_items[item].parent) {
        int menu = own_context_of(item);
        if (menu < 0 && tti_field_is(item) && !tti_items[item].disabled)
            menu = tti_edit_menu(item);
        if (menu >= 0)
            return menu;
    }
    return -1;
}

/* The menu is for what the user points at, so that gets chosen first. 0 if there is no
 * menu. */
static int open_context(int window, int x, int y)
{
    int item = item_at(window, x, y);
    int context = context_of(item >= 0 ? item : tti_windows[window].item);

    if (context < 0)
        return 0;
    tti_input_let_go();
    if (item >= 0 && can_focus(item)) {
        set_focus(window, item, tti_field_is(item));
        if (tti_rows_are(item))
            tti_rows_point(item, x, y);
        else if (tti_field_is(item))
            tti_field_point(item, x, y);
    }
    tti_menu_open_at(context, (tti_rect){x, y, 1, 1}, 1);
    return 1;
}

/* Below the row that is chosen, or else at the item. */
static int open_context_with_key(int window)
{
    const tti_window *w = &tti_windows[window];
    int item = w->focus >= 0 && !tti_input_is_left_out(w->focus) ? w->focus : w->item;
    int context = context_of(item);
    int row = -1;
    tti_rect place;

    if (context < 0)
        return 0;
    if (item != w->item)
        reveal(item);
    place = item == w->item ? tti_window_inside(w) : focus_rect(item);
    if (tti_rows_are(item))
        row = tti_rows_point_with_key(item);
    if (row >= 0)
        place = tti_rect_common(tti_rows_rect(&tti_items[item], row), place);
    else if (tti_field_is(item))
        place = tti_rect_common(tti_field_cursor(item), place);
    else if (item == w->item)
        place.height = 1;
    tti_menu_open_at(context, place, 0);
    return 1;
}

/* A finger has no second button. It opens the menu by staying for a while. That is only
 * noticed when it leaves: until then there is no event, and we have no timer. A button
 * that is held down is meant to be pressed, however long it takes. */
static struct {
    int window, x, y;
    uint32_t time;
} pressed = {-1, 0, 0, 0};

enum { NEAR_ENOUGH = 8 }; /* logical units: a finger never stays exactly in its place */

static int was_held_long(int window, uint32_t time)
{
    enum { LONG = 600 }; /* milliseconds */
    int is_free = held.item < 0 || tti_items[held.item].kind == TTI_PICTURE ||
                  (tti_field_is(held.item) && held.part == TTI_NOWHERE);

    return is_free && pressed.window == window && pressed.time != 0 && time != 0 &&
           time - pressed.time >= LONG && time - pressed.time < INT_MAX;
}

/* Of a picture that is held. */
static void drag_picture(int item, int what)
{
    if (what == TTI_MOVE)
        tell_pointer(item, TT_EVENT_POINTER, TT_POINTER_DRAG);
    else
        tti_input_let_go();
}

static void item_pointer(int window, int what, int x, int y, uint32_t time)
{
    int item = held.item;

    if (what == TTI_PRESS) {
        pressed.window = window;
        pressed.x = x;
        pressed.y = y;
        pressed.time = time;
        press_item(window, x, y, time);
        return;
    }
    if (!is_near(x, y, pressed.x, pressed.y, NEAR_ENOUGH)) /* and not if it only comes back */
        pressed.time = 0;
    if (what == TTI_RELEASE && was_held_long(window, time) && open_context(window, x, y))
        return;
    if (item < 0 && what == TTI_MOVE && picture_under(item_at(window, x, y)) >= 0)
        tell_pointer(picture_under(item_at(window, x, y)), TT_EVENT_POINTER, TT_POINTER_MOVE);
    if (item < 0 || tti_items[item].window != window)
        return;
    if (tti_items[item].kind == TTI_PICTURE) {
        drag_picture(item, what);
        return;
    }
    if (what == TTI_MOVE) {
        int over = is_over(item, x, y) &&
                   (tti_items[item].kind != TTI_PAGES || is_over_part(item, x, y));
        if (tti_items[item].kind == TTI_SLIDER) {
            drag_slider(item, x);
            return;
        }
        if (tti_field_is(item) && held.part == TTI_NOWHERE) {
            tti_field_drag(item, x, y);
            return;
        }
        if (held.part == TTI_HANDLE)
            tti_input_drag_bar(item, x, y);
        else if (over != held.over)
            tti_input_changed(item);
        held.over = over;
        return;
    }
    held.item = -1;
    tti_input_changed(item);
    if (tti_field_is(item) && held.part == TTI_NOWHERE)
        tti_field_release(item); /* and not of its scroll bar or its buttons */
    else if (what == TTI_RELEASE)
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

/* From pixels to units, and remembers the pixels. 0 if the window has no picture yet: then nothing
 * can be meant. */
static int to_units(int window, int *x, int *y)
{
    int scale = tti_windows[window].picture.scale;

    if (scale == 0)
        return 0;
    pixel.x = *x;
    pixel.y = *y;
    *x = units(*x, scale);
    *y = units(*y, scale);
    return 1;
}

static void hover(int window, int what, int x, int y)
{
    if (tti_windows[window].has_bottom_line && dialog_of(window) < 0)
        tti_windows[window].hovered = what == TTI_LEAVE ? -1 : item_at(window, x, y);
}

/* A press beside an open menu only closes it, unless it is on a stop button. */
static int is_on_stop(int window, int x, int y)
{
    int item = tti_windows[window].kind == TTI_MENU || dialog_of(window) >= 0
                   ? -1
                   : item_at(window, x, y);

    return item >= 0 && tti_items[item].stop && !tti_items[item].disabled;
}

void tti_pointer(int window, int what, int x, int y, uint32_t time)
{
    if (!to_units(window, &x, &y))
        return;
    tti_event_time(time);
    if (what != TTI_MOVE)
        alt_alone = 0;
    if (what == TTI_PRESS)
        pressed.time = 0; /* an open menu may take this one */
    if (tti_windows[window].kind != TTI_MENU)
        hover(window, what, x, y);
    if (what == TTI_PRESS && tti_menu_window() >= 0 && is_on_stop(window, x, y))
        tti_menu_close();
    if (tti_menu_window() >= 0)
        tti_menu_pointer(window, what, x, y);
    else if (!title_pointer(window, what, x, y) && dialog_of(window) < 0)
        item_pointer(window, what, x, y, time);
    tti_event_time(0);
}

int tti_pointer_holds(int window)
{
    /* While a menu is open, only the scroll bar of a list can be held. */
    return closing.window == window ||
           (held.item >= 0 &&
            (tti_items[held.item].window == window || tti_windows[window].kind == TTI_MENU));
}

void tti_pointer_lost(int window)
{
    if (!tti_pointer_holds(window))
        return;
    tti_pointer(window, TTI_LEAVE, pixel.x, pixel.y, 0); /* where it was last */
}

void tti_modifiers(int modifiers) { modifiers_down = modifiers; }

void tti_middle(int window, int x, int y, uint32_t time)
{
    int item;

    alt_alone = 0;
    if (tti_menu_window() >= 0 || dialog_of(window) >= 0 || !to_units(window, &x, &y))
        return;
    item = item_at(window, x, y);
    if (item >= 0 && tti_items[item].kind == TTI_PAGES) {
        int page;
        tti_event_time(time);
        if (tti_tabs_at(item, x, y, &page) != TTI_NO_TAB && page >= 0 &&
            (tti_items[item].tabs & TT_TABS_CLOSE))
            tell(TT_EVENT_TAB_CLOSE, page);
        tti_event_time(0);
        return;
    }
    if (item < 0 || !tti_field_is(item) || !can_focus(item))
        return;
    tti_event_time(time);
    set_focus(window, item, 1);
    tti_field_middle(item, x, y);
    tti_event_time(0);
}

void tti_right(int window, int x, int y, uint32_t time)
{
    const tti_window *w = &tti_windows[window];

    alt_alone = 0;
    if (!to_units(window, &x, &y) ||
        (tti_menu_has_window(window) &&
         tti_rect_contains((tti_rect){0, 0, w->width, w->height}, x, y)))
        return;
    tti_event_time(time);
    tti_menu_close();
    if (tti_windows[window].kind != 0 && dialog_of(window) < 0)
        open_context(window, x, y);
    tti_event_time(0);
}

/* 1 if there is something to scroll to the side. */
static int wheel_across(int window, int x, int y, int right, uint32_t time)
{
    int item;

    if (tti_menu_window() >= 0 || dialog_of(window) >= 0 || !to_units(window, &x, &y))
        return 0;
    item = item_at(window, x, y);
    if (item < 0 || !tti_items[item].has_bar_below)
        return 0;
    tti_event_time(time);
    tti_area_scroll_across(item, tti_items[item].field->across + units(right, 1));
    tti_event_time(0);
    return 1;
}

void tti_wheel_across(int window, int x, int y, int right, uint32_t time)
{
    wheel_across(window, x, y, right, time);
}

/* The number that has the keyboard: one step for each notch, up is more. Others are left alone,
 * because who only scrolls a page must not change what is on it. Two fingers send less than a
 * notch at a time, so the rest counts later. */
static void wheel_number(int item, int down)
{
    enum { MOST = 10 * TTI_WHEEL_STEP };
    static int rest;

    rest = (rest < 0) == (down < 0) ? rest : 0;
    rest += down > MOST ? MOST : down < -MOST ? -MOST : down;
    for (; rest >= TTI_WHEEL_STEP; rest -= TTI_WHEEL_STEP)
        tti_field_step(item, 0);
    for (; rest <= -TTI_WHEEL_STEP; rest += TTI_WHEEL_STEP)
        tti_field_step(item, 1);
}

void tti_wheel(int window, int x, int y, int down, uint32_t time)
{
    int item;

    alt_alone = 0;
    if ((modifiers_down & TT_SHIFT) && wheel_across(window, x, y, down, time))
        return;
    down = units(down, 1);
    if (tti_menu_window() >= 0) {
        tti_menu_wheel(down);
        return;
    }
    if (dialog_of(window) >= 0 || !to_units(window, &x, &y))
        return;
    item = item_at(window, x, y);
    tti_event_time(time);
    if (item >= 0 && tti_items[item].kind == TTI_NUMBER && item == tti_windows[window].focus) {
        wheel_number(item, down);
        tti_event_time(0);
        return;
    }
    /* If the inner area is at its end, the one around it goes on. */
    for (; item >= 0; item = tti_items[item].parent) {
        int64_t before = tti_items[item].offset;
        int page;
        if (tti_items[item].has_pointer) {
            if (down != 0)
                tell_pointer(item, TT_EVENT_WHEEL, down);
            break;
        }
        if (tti_items[item].kind == TTI_PAGES && tti_tabs_at(item, x, y, &page) != TTI_NO_TAB)
            tti_tabs_move(item, down);
        else if (tti_items[item].kind == TTI_SCROLL || tti_items[item].kind == TTI_AREA ||
                 tti_items[item].kind == TTI_LOG || tti_rows_are(item))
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

/* A context menu is where the item is that it belongs to. */
static int owner_of(int item)
{
    int menu = tti_items[item].parent;

    while (menu >= 0 && tti_items[menu].kind == TTI_SUBMENU)
        menu = tti_items[menu].parent;
    return menu >= 0 && tti_items[menu].kind == TTI_CONTEXT ? tti_items[menu].belongs_to : item;
}

static int has_key(const tti_item *item, int key, int modifiers)
{
    for (int k = 0; k < TTI_KEYS_MOST; k++)
        if (item->keys[k].key == key && item->keys[k].modifiers == modifiers)
            return 1;
    return 0;
}

/* An entry of a menu is disabled with the submenu that it is in. */
static int is_disabled(int item)
{
    while (!tti_items[item].disabled && tti_items[item].parent >= 0 &&
           tti_items[tti_items[item].parent].kind == TTI_SUBMENU)
        item = tti_items[item].parent;
    return tti_items[item].disabled;
}

/* The item in this window that has this key, and can be pressed: the first one, but a stop
 * button before all others. An entry of a menu may have the same key. */
static int item_for_key(int window, int key, int modifiers)
{
    int found = -1;

    for (int i = tti_item_after_open(tti_windows[window].item); i >= 0; i = tti_item_after_open(i))
        if ((found < 0 || tti_items[i].stop) && !tti_items[i].edits &&
            has_key(&tti_items[i], key, modifiers) && !is_disabled(i) && is_present(owner_of(i))) {
            found = i;
            if (tti_items[i].stop)
                break;
        }
    return found;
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
    if (tti_items[item].kind == TTI_CHECK || tti_items[item].ticks)
        tti_input_user_value(item, !tti_items[item].value);
    else
        tti_input_press(item, 0, 0, modifiers);
}

/* Keys that do the same again and again while they are held down. All others count once:
 * a button of a machine must not be pressed thirty times a second. */
static int is_moving_key(int key)
{
    return key == TT_KEY_TAB || (key >= TT_KEY_LEFT && key <= TT_KEY_PAGE_DOWN);
}

/* The arrows only move the frame from one option to the next. Who passes by must not
 * change anything: Space or Enter does that. 0 if there is no other one there. */
static int options_key(int item, int key)
{
    tti_item *it = &tti_items[item];
    int sideways = key == TT_KEY_LEFT || key == TT_KEY_RIGHT;
    int step = sideways ? 1 : it->columns;
    int option;

    if (key != TT_KEY_UP && key != TT_KEY_DOWN && !sideways)
        return 0;
    step = key == TT_KEY_LEFT || key == TT_KEY_UP ? -step : step;
    /* Sideways it goes through all of them, also from one row to the next. Otherwise one
     * whose neighbours are disabled could not be reached. */
    option = usable_option(item, it->cursor + step, step);
    if (option < 0)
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

/* One page of the scrolled area around the focus, and if that is at its end, of the one
 * around that. */
static void scroll_page(int scroll, int back)
{
    for (int i = scroll; i >= 0; i = tti_items[i].parent) {
        int64_t before = tti_items[i].offset;
        if (tti_items[i].kind != TTI_SCROLL)
            continue;
        tti_input_scroll_to(i, before + (back ? -tti_items[i].seen : tti_items[i].seen));
        if (tti_items[i].offset != before)
            return;
    }
}

/* Page Up and Page Down scroll, and with Ctrl they turn pages. The arrows do it
 * where the focus is on a scrolled area or on tabs. 1 if it was one of them. */
static int holder_key(int window, int key, int modifiers)
{
    const tti_window *w = &tti_windows[window];
    int kind = w->focus >= 0 && w->focus_shown ? tti_items[w->focus].kind : 0;
    int back = key == TT_KEY_PAGE_UP || key == TT_KEY_UP || key == TT_KEY_LEFT;
    int item;

    /* Also after a click, when the frame is not there yet. */
    if (w->focus >= 0 && tti_rows_are(w->focus) && can_focus(w->focus) &&
        tti_rows_key(w->focus, key, modifiers)) {
        if (w->focus_shown)
            reveal(w->focus);
        else
            set_focus(window, w->focus, 1); /* draws the frame, even if no row has changed */
        return 1;
    }
    if (key == TT_KEY_TAB && (modifiers & ~TT_SHIFT) == TT_CTRL) {
        item = around(window, w->focus, TTI_PAGES);
        if (item >= 0)
            open_page_beside(item, modifiers & TT_SHIFT);
        return item >= 0;
    }
    /* On some keyboards digits need Shift. */
    if (key >= '1' && key <= '9' && (modifiers & ~TT_SHIFT) == TT_ALT)
        return open_page_number(around(window, w->focus, TTI_PAGES), key - '1');
    if (key == TT_KEY_PAGE_UP || key == TT_KEY_PAGE_DOWN) {
        item = around(window, w->focus, modifiers == TT_CTRL ? TTI_PAGES : TTI_SCROLL);
        if (item < 0 || (modifiers & ~TT_CTRL) != 0)
            return 0;
        if (modifiers == TT_CTRL)
            open_page_beside(item, back);
        else
            scroll_page(item, back);
        return 1;
    }
    if (modifiers != 0 || kind == 0 || !can_focus(w->focus))
        return 0;
    if (kind != TTI_SCROLL && is_moving_key(key))
        reveal(w->focus); /* the wheel may have moved it away: nothing changes unseen */
    if (kind == TTI_OPTIONS)
        return options_key(w->focus, key);
    if (kind == TTI_SLIDER)
        return slider_key(w->focus, key);
    if (kind == TTI_PAGES && (key == TT_KEY_LEFT || key == TT_KEY_RIGHT)) {
        open_page_beside(w->focus, back);
        return 1;
    }
    if (kind == TTI_SCROLL && (key == TT_KEY_UP || key == TT_KEY_DOWN)) {
        int64_t before = tti_items[w->focus].offset;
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
        reveal(w->focus);
        if (kind == TTI_BUTTON || kind == TTI_CHECK)
            press_with_key(w->focus, code, modifiers);
        else if (kind == TTI_OPTIONS && !tti_items[w->focus].entries
                                             ->table[tti_items[w->focus].cursor].disabled)
            tti_input_user_value(w->focus, tti_items[w->focus].cursor);
        else if (kind == TTI_DROPDOWN)
            tti_menu_open(w->focus, 0);
        else if (tti_field_is(w->focus) && key == TT_KEY_ENTER)
            tti_input_tell(TT_EVENT_ACTIVATE, w->focus);
        return 1;
    }
    return 0;
}

/* In a dialog, Enter usually is the key of OK. But whoever has moved the frame to Cancel
 * means that. */
static int enter_belongs_to_focus(int window, int key, int modifiers)
{
    const tti_window *w = &tti_windows[window];

    return key == TT_KEY_ENTER && modifiers == 0 &&
           (w->kind == TTI_DIALOG || w->kind == TTI_TOOL) && w->focus >= 0 &&
           w->focus_shown && tti_items[w->focus].kind == TTI_BUTTON && can_focus(w->focus);
}

static void key_up(int window, int code, int key)
{
    if (code == key_held.code)
        let_key_go();
    if (key == TTI_KEY_ALT && alt_alone) {
        alt_alone = 0;
        if (tti_menu_window() >= 0)
            tti_menu_close();
        else
            tti_menu_open_for(tti_window_with_keyboard(window), 0);
    }
}

/* A text field gets nearly all keys, also those that belong to buttons. */
static int typed(int window, int key, int modifiers, const char *text)
{
    int focus = tti_windows[window].focus;

    if (focus < 0 || !tti_field_is(focus) || !can_focus(focus) ||
        !tti_field_key(focus, key, modifiers, text))
        return 0;
    reveal(focus);
    return 1;
}

/* What a key does while it is held, if anything. A key that opened a window must not go
 * on in that window, so the same item has to have the keyboard. */
static struct {
    int code; /* -1: nothing */
    int in_menu;
    int item; /* a handle, or 0 */
} again = {-1, 0, 0};

static int focused_handle(int window)
{
    int focus = tti_windows[window].focus;

    return focus < 0 ? 0 : tti_item_handle(focus);
}

int tti_window_with_keyboard(int window)
{
    while (dialog_of(window) >= 0)
        window = dialog_of(window);
    return window;
}

static void repeat_later(int window, int code)
{
    again.code = code;
    again.in_menu = tti_menu_window() >= 0;
    again.item = focused_handle(window);
}

static void key_again(int window, int code, int key, int modifiers, const char *text)
{
    if (code != again.code || again.in_menu != (tti_menu_window() >= 0))
        return;
    if (again.in_menu) {
        tti_menu_key(key, modifiers);
        return;
    }
    window = tti_window_with_keyboard(window);
    if (again.item != focused_handle(window)) {
        again.code = -1;
        return;
    }
    if (!typed(window, key, modifiers, text) && is_moving_key(key) &&
        !holder_key(window, key, modifiers))
        focus_key(window, code, key, modifiers);
    again.item = focused_handle(window); /* Tab moves on */
}

/* A stop comes first. Escape closes a menu and brings an old number back, and a menu takes all
 * keys: but if the key belongs to a stop button, that must hear of it the first time. Only
 * what moves in a menu stays there. */
static int stopped_with_key(int window, int code, int key, int modifiers)
{
    int plain_key = key;
    int plain_modifiers = modifiers;
    int item;

    if (tti_menu_window() >= 0) {
        if (is_moving_key(key))
            return 0;
        window = tti_items[tti_windows[tti_menu_window()].item].window;
    } else if (key != TT_KEY_ESCAPE) {
        return 0;
    }
    window = tti_window_with_keyboard(window);
    tti_key_simplify(&plain_key, &plain_modifiers);
    item = item_for_key(window, plain_key, plain_modifiers);
    if (item < 0 || !tti_items[item].stop)
        return 0;
    tti_menu_close();
    if (tti_windows[window].focus >= 0 && tti_field_is(tti_windows[window].focus))
        tti_field_give_up(tti_windows[window].focus);
    press_with_key(item, code, modifiers);
    return 1;
}

static void key_down(int window, int code, int key, int modifiers, const char *text)
{
    tt_event event;
    int plain_key = key;
    int plain_modifiers = modifiers;
    int item;

    alt_alone = key == TTI_KEY_ALT && (modifiers & ~TT_ALT) == 0;
    if (key == TTI_KEY_ALT || (key == 0 && text[0] == '\0'))
        return;
    if (stopped_with_key(window, code, key, modifiers))
        return;
    if (tti_menu_window() >= 0) {
        /* Held to the side, it would run through the menus round and round. */
        if (is_moving_key(key) && key != TT_KEY_LEFT && key != TT_KEY_RIGHT)
            repeat_later(window, code);
        tti_menu_key(key, modifiers);
        return;
    }
    window = tti_window_with_keyboard(window);
    if (typed(window, key, modifiers, text)) {
        repeat_later(window, code);
        return;
    }
    if (key == 0)
        return;
    if (enter_belongs_to_focus(window, key, modifiers)) {
        focus_key(window, code, key, modifiers);
        return;
    }
    tti_key_simplify(&plain_key, &plain_modifiers);
    item = item_for_key(window, plain_key, plain_modifiers);
    if (item >= 0) {
        press_with_key(item, code, modifiers);
        return;
    }
    if (holder_key(window, key, modifiers) || focus_key(window, code, key, modifiers)) {
        if (is_moving_key(key))
            repeat_later(window, code);
        return;
    }
    if ((key == TT_KEY_MENU || (key == TT_KEY_F1 + 9 && modifiers == TT_SHIFT)) &&
        open_context_with_key(window))
        return;
    if ((key == TT_KEY_F1 + 9 && modifiers == 0 && tti_menu_open_for(window, 0)) ||
        (plain_modifiers == TT_ALT && tti_menu_open_for(window, plain_key)) ||
        tti_windows[window].ours)
        return;
    if (key == TT_KEY_ESCAPE && modifiers == 0 &&
        (tti_windows[window].kind == TTI_DIALOG || tti_windows[window].kind == TTI_TOOL)) {
        tti_input_close(window);
        return;
    }
    event = event_in(window, TT_EVENT_KEY);
    event.key = key;
    event.modifiers = modifiers;
    user_event(&event);
}

static void hide_and_let_go(int window)
{
    tti_input_hide_password(window);
    if (key_held.window == window)
        let_key_go();
}

int tti_input_keyboard_came(int window)
{
    int is_new = keyboard_at != window;

    keyboard_at = window;
    return is_new;
}

void tti_input_show_keyboard(void)
{
    int holder = keyboard_at < 0 ? -1 : tti_window_with_keyboard(keyboard_at);

    for (int i = 0; i < TTI_WINDOWS_MOST; i++) {
        tti_window *w = &tti_windows[i];
        if (w->kind == 0 || w->has_keyboard == (i == holder))
            continue;
        w->has_keyboard = i == holder;
        if (!w->has_keyboard)
            hide_and_let_go(i);
        if (w->focus >= 0)
            tti_input_changed(w->focus);
    }
}

int tti_key(int window, int what, int code, int key, int modifiers, const char *text,
            uint32_t time)
{
    /* X without a window manager does not say it before. A question also gets the keys of the
     * window behind it. An input method then names the question, but the keyboard stays there. */
    if (what == TTI_KEY_DOWN &&
        (keyboard_at < 0 || tti_window_with_keyboard(keyboard_at) != window))
        keyboard_at = window;
    tti_event_time(time);
    if (what == TTI_KEY_AGAIN) {
        key_again(window, code, key, modifiers, text);
    } else if (what == TTI_KEY_DOWN) {
        again.code = -1;
        key_down(window, code, key, modifiers, text);
    } else {
        if (again.code == code)
            again.code = -1;
        key_up(window, code, key);
    }
    tti_event_time(0);
    return again.code >= 0;
}

/* The menu stays open: opening it is itself a reason for the window to lose the
 * keyboard. If the user goes elsewhere, the server or the carrier closes it. */
void tti_keyboard_left(int window)
{
    if (keyboard_at == window)
        keyboard_at = -1;
    alt_alone = 0;
    modifiers_down = 0;
    again.code = -1;
    hide_and_let_go(window);
}
