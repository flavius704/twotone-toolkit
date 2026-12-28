#include "input.h"
#include "event.h"
#include "item.h"
#include "layout.h"
#include "look.h"
#include "paint.h"
#include "twotone.h"

#include <limits.h>

/* There is one pointer and one keyboard, so one of each of these is enough.
 * -1 means none. */

/* The button that the pointer holds down. It only counts if the pointer is
 * still over it when it is let go. */
static struct {
    int item, over;
    int part;  /* of a scroll bar: TTI_HANDLE and so on */
    int from;  /* where the handle was taken: distance to its upper end */
} held = {-1, 0, TTI_NOWHERE, 0};

/* The button that a key holds down. It has been pressed already. */
static struct {
    int item, window, code;
} key_held = {-1, -1, 0};

/* Where the pointer button went down, as far as a menu cares. Letting it go
 * elsewhere than in a menu, or without having pressed it, chooses nothing. */
enum { NOT_DOWN, DOWN_ON_TITLE, DOWN_IN_MENU };

/* The menu that is open. */
static struct {
    int window, title, selected, down;
} menu = {-1, -1, -1, NOT_DOWN};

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

    if (it->kind == TTI_MENU_ENTRY) {
        if (menu.window >= 0 && it->parent == menu.title)
            tti_window_changed(menu.window, it->rect);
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
    if (menu.window == window) {
        tti_input_changed(menu.title);
        menu.window = menu.title = menu.selected = -1;
        menu.down = NOT_DOWN;
    }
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

static void close_menu(void);
static void let_key_go(void);

void tti_input_covered(int window)
{
    if (menu.window >= 0 && tti_windows[menu.window].owner == window)
        close_menu();
    tti_input_let_go();
    let_key_go();
}

int tti_input_scroll_part(int item) { return item == held.item ? held.part : TTI_NOWHERE; }

int tti_input_state(int item)
{
    const tti_item *it = &tti_items[item];
    const tti_window *w = &tti_windows[it->window];
    int state = 0;

    if ((item == held.item && held.over) || item == key_held.item || item == menu.title ||
        item == menu.selected)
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
static void press(int item, int x, int y, int modifiers)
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

static int can_focus(int item)
{
    switch (tti_items[item].kind) {
    case TTI_BUTTON: return !tti_items[item].disabled;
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

    return open >= 0 ? tti_layout_tab(open) : tti_items[item].rect;
}

static void scroll_to(int item, int offset)
{
    tti_item *it = &tti_items[item];

    if (offset > it->content - it->seen)
        offset = it->content - it->seen;
    if (offset < 0 || !it->has_bar)
        offset = 0;
    if (offset == it->offset)
        return;
    it->offset = offset;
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
            scroll_to(i, before - (room.y - rect.y));
        else if (rect.y + rect.height > room.y + room.height)
            scroll_to(i, before + rect.y + rect.height - room.y - room.height);
        rect.y -= tti_items[i].offset - before;
    }
}

static void set_focus(int window, int item, int shown)
{
    tti_window *w = &tti_windows[window];

    if (w->focus >= 0)
        tti_input_changed(w->focus);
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
    if (w->focus >= 0 && !is_open(w->focus))
        set_focus(tti_items[pages].window, pages, w->focus_shown);
    tti_window_arrange(tti_items[pages].window);
}

/* The user did it, so the program has to know. */
static void user_opens_page(int pages, int number)
{
    tt_event event = {0};

    if (tti_items[pages].value == number)
        return;
    tti_input_open_page(pages, number);
    event.type = TT_EVENT_CHANGE;
    event.window = tti_item_handle(tti_windows[tti_items[pages].window].item);
    event.item = tti_item_handle(pages);
    tti_event_add(&event);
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

/* ---- Menus ---- */

static void close_menu(void)
{
    if (menu.window >= 0)
        tti_window_close(menu.window); /* and that forgets it */
}

static void select_entry(int entry)
{
    int before = menu.selected;

    if (entry >= 0 && tti_items[entry].disabled)
        entry = -1;
    if (entry == before)
        return;
    menu.selected = entry;
    if (before >= 0)
        tti_input_changed(before);
    if (entry >= 0)
        tti_input_changed(entry);
}

/* The next entry that can be chosen, round and round. */
static void move_selection(int back)
{
    int first = -1;
    int last = -1;
    int before = -1;
    int after = -1;
    int passed = 0;

    for (int i = tti_items[menu.title].first; i >= 0; i = tti_items[i].next) {
        if (i == menu.selected) {
            passed = 1;
            continue;
        }
        if (tti_items[i].disabled)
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
        before = before >= 0 && menu.selected >= 0 ? before : last;
    else
        before = after >= 0 ? after : first;
    if (before >= 0)
        select_entry(before);
}

static void open_menu(int title, int down)
{
    int owner = tti_items[title].window;
    tti_rect anchor = tti_items[title].rect;
    int window;

    close_menu();
    tti_input_let_go(); /* from now on the menu gets the pointer */
    if (tti_items[title].first < 0)
        return;
    window = tti_window_add(TTI_MENU, owner);
    if (window < 0)
        return;
    tti_windows[window].item = title;
    menu.window = window;
    menu.title = title;
    menu.down = down;
    tti_input_changed(title);
    anchor.height += TTI_BORDER; /* it hangs below the line of the bar */
    if (tti_window_open(window, anchor) != 0) {
        /* Another program holds the pointer. Rather no menu than one that
         * cannot be closed. */
        close_menu();
    }
}

static void open_menu_by_key(int title)
{
    open_menu(title, NOT_DOWN);
    if (menu.window >= 0)
        move_selection(0);
}

void tti_menu_arrange(int title)
{
    if (menu.window >= 0 && menu.title == title)
        tti_window_arrange(menu.window);
}

/* Servers do not like it when an open menu changes its size. */
void tti_menu_open_again(void)
{
    int selected = menu.selected;

    open_menu(menu.title, menu.down);
    if (menu.window >= 0)
        select_entry(selected);
}

/* The menu beside the open one, round and round. */
static void open_menu_beside(int back)
{
    int first = -1;
    int last = -1;
    int before = -1;
    int after = -1;
    int passed = 0;
    int parent = tti_items[menu.title].parent;

    for (int i = tti_items[parent].first; i >= 0; i = tti_items[i].next) {
        if (i == menu.title) {
            passed = 1;
            continue;
        }
        if (tti_items[i].kind != TTI_MENU_TITLE || tti_items[i].first < 0)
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
    if (before >= 0)
        open_menu_by_key(before);
}

/* The first menu, or the first one that starts with this letter. 1 if there
 * is one. */
static int open_menu_for(int window, int letter)
{
    int parent = tti_windows[window].item;

    for (int i = tti_items[parent].first; i >= 0; i = tti_items[i].next) {
        const char *text = tti_items[i].text;
        int key = tti_next_character(&text);
        int modifiers = 0;
        if (tti_items[i].kind != TTI_MENU_TITLE || tti_items[i].first < 0)
            continue;
        tti_key_simplify(&key, &modifiers);
        if (letter == 0 || key == letter) {
            open_menu_by_key(i);
            return 1;
        }
    }
    return 0;
}

static void choose(int entry, int modifiers)
{
    /* It may have become disabled after it was selected. */
    if (entry < 0 || tti_items[entry].disabled)
        return;
    close_menu();
    press(entry, 0, 0, modifiers);
}

static int entry_at(int x, int y)
{
    for (int i = tti_items[menu.title].first; i >= 0; i = tti_items[i].next)
        if (tti_rect_contains(tti_items[i].rect, x, y))
            return i;
    return -1;
}

/* The pointer in an open menu, or anywhere outside while X gives us all of its
 * events. */
static void menu_pointer(int what, int x, int y)
{
    const tti_window *w = &tti_windows[menu.window];
    int entry = entry_at(x, y);
    int down = menu.down;

    switch (what) {
    case TTI_PRESS:
        if (!tti_rect_contains((tti_rect){0, 0, w->width, w->height}, x, y))
            close_menu();
        else
            select_entry(entry);
        menu.down = DOWN_IN_MENU;
        break;
    case TTI_RELEASE:
        menu.down = NOT_DOWN;
        /* Where the screen is too small, the menu covers its own title. The
         * click that opened it must not choose what appears there. */
        if (down == DOWN_IN_MENU ||
            (down == DOWN_ON_TITLE &&
             !tti_rect_contains(tti_items[menu.title].rect, x + w->placed_x, y + w->placed_y)))
            choose(entry, 0);
        break;
    case TTI_LEAVE: select_entry(-1); break;
    default: select_entry(entry); break;
    }
}

static int title_at(int window, int x, int y)
{
    int parent = tti_windows[window].item;

    for (int i = tti_items[parent].first; i >= 0; i = tti_items[i].next)
        if (tti_items[i].kind == TTI_MENU_TITLE && tti_rect_contains(tti_items[i].rect, x, y))
            return i;
    return -1;
}

/* The pointer in a window of ours while a menu is open. */
static void pointer_beside_menu(int window, int what, int x, int y)
{
    const tti_window *open = &tti_windows[menu.window];
    tti_rect place = {open->placed_x, open->placed_y, open->width, open->height};
    int title;

    if (window != open->owner) {
        if (what == TTI_PRESS)
            close_menu();
        return;
    }
    /* While the button is down since the menu title, Wayland keeps reporting to
     * the window, even when the pointer is over the menu. */
    if (tti_rect_contains(place, x, y)) {
        menu_pointer(what, x - place.x, y - place.y);
        return;
    }
    title = title_at(window, x, y);
    if (title >= 0 && tti_items[title].first < 0)
        title = -1; /* there is nothing to open */
    if (what == TTI_RELEASE)
        menu.down = NOT_DOWN;
    else if (what == TTI_PRESS && (title < 0 || title == menu.title))
        close_menu();
    else if (what == TTI_PRESS)
        open_menu(title, DOWN_ON_TITLE);
    else if (what == TTI_MOVE && title >= 0 && title != menu.title)
        open_menu(title, menu.down);
    else if (what == TTI_MOVE)
        select_entry(-1);
}

static void menu_key(int key, int modifiers)
{
    switch (key) {
    case TT_KEY_UP: move_selection(1); break;
    case TT_KEY_DOWN: move_selection(0); break;
    case TT_KEY_LEFT: open_menu_beside(1); break;
    case TT_KEY_RIGHT: open_menu_beside(0); break;
    case TT_KEY_ENTER:
    case ' ':
        choose(menu.selected, modifiers);
        break;
    case TT_KEY_ESCAPE:
    case TT_KEY_F1 + 9: close_menu(); break;
    default: break;
    }
}

void tti_window_dismissed(int window) { tti_window_close(window); }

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

/* The last one that is there: what lies in a panel comes after the panel. */
static int item_at(int window, int x, int y)
{
    int found = -1;

    for (int i = tti_item_after_open(tti_windows[window].item); i >= 0; i = tti_item_after_open(i))
        if (tti_items[i].kind != TTI_MENU_TITLE && tti_items[i].kind != TTI_MENU_ENTRY &&
            tti_rect_contains(tti_items[i].rect, x, y) &&
            tti_rect_contains(tti_items[i].view, x, y))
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

static void press_scroll_bar(int item, int x, int y)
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
    case TTI_ARROW_UP: scroll_to(item, it->offset - TTI_SCROLL_STEP); break;
    case TTI_ARROW_DOWN: scroll_to(item, it->offset + TTI_SCROLL_STEP); break;
    case TTI_ABOVE: scroll_to(item, it->offset - page); break;
    case TTI_BELOW: scroll_to(item, it->offset + page); break;
    default: break;
    }
}

/* The handle follows the pointer. */
static void drag_handle(int item, int y)
{
    const tti_item *it = &tti_items[item];
    tti_rect bar = tti_layout_scroll_bar(it);
    int hidden = it->content - it->seen;
    int top = tti_scroll_handle(bar, (tti_scrolled){0, it->seen, it->content}).y;
    int bottom = tti_scroll_handle(bar, (tti_scrolled){hidden, it->seen, it->content}).y;

    if (it->has_bar && bottom > top)
        scroll_to(item, (int)((int64_t)(y - held.from - top) * hidden / (bottom - top)));
}

static void press_item(int window, int x, int y)
{
    int item;

    if (title_at(window, x, y) >= 0) {
        open_menu(title_at(window, x, y), DOWN_ON_TITLE);
        return;
    }
    tti_input_let_go();
    item = item_at(window, x, y);
    if (item < 0)
        return;
    if (tti_items[item].kind == TTI_PAGES) {
        press_tab(item, x, y);
    } else if (tti_items[item].kind == TTI_SCROLL) {
        press_scroll_bar(item, x, y);
    } else if (tti_items[item].kind == TTI_BUTTON && can_focus(item)) {
        held.item = item;
        held.part = TTI_NOWHERE;
        held.over = 1;
        /* Tab goes on from here, but the frame is only for the keyboard. */
        set_focus(window, item, 0);
    }
}

static int is_over(int item, int x, int y)
{
    return tti_rect_contains(tti_items[item].rect, x, y) &&
           tti_rect_contains(tti_items[item].view, x, y);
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
        if (held.part == TTI_HANDLE)
            drag_handle(item, y);
        else if (over != held.over)
            tti_input_changed(item);
        held.over = over;
        return;
    }
    held.item = -1;
    tti_input_changed(item);
    if (what == TTI_RELEASE && tti_items[item].kind == TTI_BUTTON &&
        !tti_items[item].disabled && is_over(item, x, y))
        press(item, x, y, 0);
}

/* Rounded down, also left of the window and above it. */
static int units(int pixels, int scale)
{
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
    if (window == menu.window)
        menu_pointer(what, x, y);
    else if (menu.window >= 0)
        pointer_beside_menu(window, what, x, y);
    else if (!title_pointer(window, what, x, y) && dialog_of(window) < 0)
        item_pointer(window, what, x, y);
    tti_event_time(0);
}

void tti_wheel(int window, int x, int y, int down, uint32_t time)
{
    const tti_window *w = &tti_windows[window];
    int item;

    if (w->picture.scale == 0 || menu.window >= 0 || dialog_of(window) >= 0)
        return;
    x = units(x, w->picture.scale);
    y = units(y, w->picture.scale);
    tti_event_time(time);
    /* If the inner area is at its end, the one around it goes on. */
    for (item = item_at(window, x, y); item >= 0; item = tti_items[item].parent) {
        int before = tti_items[item].offset;
        if (tti_items[item].kind != TTI_SCROLL)
            continue;
        scroll_to(item, before + down);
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
    press(item, 0, 0, modifiers);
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
            scroll_to(item, tti_items[item].offset +
                                (back ? -tti_items[item].seen : tti_items[item].seen));
        return 1;
    }
    if (modifiers != 0)
        return 0;
    if (kind == TTI_PAGES && (key == TT_KEY_LEFT || key == TT_KEY_RIGHT)) {
        open_page_beside(w->focus, back);
        return 1;
    }
    if (kind == TTI_SCROLL && (key == TT_KEY_UP || key == TT_KEY_DOWN)) {
        int before = tti_items[w->focus].offset;
        scroll_to(w->focus, before + (back ? -TTI_SCROLL_STEP : TTI_SCROLL_STEP));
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
        if (tti_items[w->focus].kind == TTI_BUTTON && can_focus(w->focus))
            press_with_key(w->focus, code, modifiers);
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
        if (menu.window >= 0)
            close_menu();
        else if (dialog_of(window) < 0)
            open_menu_for(window, 0);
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
    if (menu.window >= 0) {
        menu_key(key, modifiers);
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
        (key == TT_KEY_F1 + 9 && modifiers == 0 && open_menu_for(window, 0)) ||
        (plain_modifiers == TT_ALT && open_menu_for(window, plain_key)) ||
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
