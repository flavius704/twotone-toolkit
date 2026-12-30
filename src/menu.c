/* Menus, and the open list of a drop-down list. One of them can be open. */
#include "menu.h"
#include "input.h"
#include "item.h"
#include "layout.h"
#include "look.h"
#include "paint.h"
#include "twotone.h"

/* Where the pointer button went down, as far as a menu cares. Letting it go
 * elsewhere than in a menu, or without having pressed it, chooses nothing. */
enum { NOT_DOWN, DOWN_ON_TITLE, DOWN_IN_MENU };

/* What is open. The title is the item it hangs from; -1 means none. */
static struct {
    int window, title, selected, down;
    tti_rect place; /* of the title when it was opened */
} menu = {-1, -1, -1, NOT_DOWN, {0, 0, 0, 0}};

/* ---- The rows of what is open ----
 *
 * An entry of a menu is an item, and is named by its place in tti_items. A row of a
 * list is not, and is named by its number. */

static int is_list(void) { return tti_items[menu.title].kind == TTI_DROPDOWN; }

static int first_row(void)
{
    if (is_list())
        return tti_items[menu.title].entries->count > 0 ? 0 : -1;
    return tti_items[menu.title].first;
}

static int row_after(int row)
{
    if (is_list())
        return row + 1 < tti_items[menu.title].entries->count ? row + 1 : -1;
    return tti_items[row].next;
}

static int is_disabled(int row)
{
    if (!is_list() && tti_items[row].kind == TTI_MENU_LINE)
        return 1;
    return is_list() ? tti_items[menu.title].entries->table[row].disabled
                     : tti_items[row].disabled;
}

static tti_rect rect_of(int row)
{
    return is_list() ? tti_layout_row(&tti_items[menu.title], row) : tti_items[row].rect;
}

static void row_changed(int row)
{
    if (is_list())
        tti_window_changed(menu.window, tti_rect_common(tti_layout_popup(&tti_items[menu.title]),
                                                        rect_of(row)));
    else
        tti_input_changed(row);
}

int tti_menu_window(void) { return menu.window; }

int tti_menu_selected(void) { return menu.window >= 0 && !is_list() ? menu.selected : -1; }

int tti_menu_holds(int item)
{
    return menu.window >= 0 &&
           (tti_items[item].kind == TTI_MENU_ENTRY ? tti_items[item].parent == menu.title
                                                   : item == menu.title && is_list());
}

int tti_menu_state(int item)
{
    return menu.window >= 0 && (item == menu.title || (!is_list() && item == menu.selected));
}

int tti_menu_row_state(int row)
{
    const tti_item *list = &tti_items[menu.title];

    return (row == menu.selected ? TTI_PRESSED : 0) | (row == list->value ? TTI_CHOSEN : 0) |
           (is_disabled(row) ? TTI_DISABLED : 0);
}

void tti_menu_forget(int window)
{
    int title = menu.title;

    if (menu.window != window)
        return;
    menu.window = menu.title = menu.selected = -1;
    menu.down = NOT_DOWN;
    tti_input_changed(title);
}

void tti_menu_close(void)
{
    if (menu.window >= 0)
        tti_window_close(menu.window); /* and that forgets it */
}

static void select_row(int row)
{
    int before = menu.selected;

    if (row >= 0 && is_disabled(row))
        row = -1;
    if (row == before)
        return;
    menu.selected = row;
    if (before >= 0)
        row_changed(before);
    if (row >= 0)
        row_changed(row);
}

/* Scrolls a long list until this row can be seen. */
static void show_row(int row)
{
    const tti_item *list = &tti_items[menu.title];
    tti_rect room = tti_layout_popup(list);
    tti_rect rect;

    if (!is_list() || row < 0)
        return;
    rect = rect_of(row);
    if (rect.y < room.y)
        tti_input_scroll_to(menu.title, list->offset - (room.y - rect.y));
    else if (rect.y + rect.height > room.y + room.height)
        tti_input_scroll_to(menu.title,
                            list->offset + rect.y + rect.height - room.y - room.height);
}

/* Finds what comes before and after one of several, round and round: each of them is shown
 * to look_at() in their order. Start with all of them -1. */
typedef struct {
    int first, last, before, after;
    int passed;
} neighbours;

static void look_at(neighbours *found, int each, int here, int usable)
{
    if (each == here) {
        found->passed = 1;
    } else if (usable) {
        if (found->first < 0)
            found->first = each;
        if (!found->passed)
            found->before = each;
        else if (found->after < 0)
            found->after = each;
        found->last = each;
    }
}

/* -1 if there is no other. */
static int neighbour(const neighbours *found, int back)
{
    if (back)
        return found->before >= 0 && found->passed ? found->before : found->last;
    return found->after >= 0 ? found->after : found->first;
}

/* The next row that can be chosen. */
static void move_selection(int back)
{
    neighbours found = {-1, -1, -1, -1, 0};
    int row;

    for (int i = first_row(); i >= 0; i = row_after(i))
        look_at(&found, i, menu.selected, !is_disabled(i));
    row = neighbour(&found, back);
    if (row >= 0)
        select_row(row);
    show_row(row);
}

static void open_menu(int title, int down)
{
    int owner = tti_items[title].window;
    tti_rect anchor = tti_items[title].rect;
    int is_dropdown = tti_items[title].kind == TTI_DROPDOWN;
    int is_context = tti_items[title].kind == TTI_CONTEXT;
    int window;

    tti_menu_close();
    tti_input_let_go(); /* from now on the menu gets the pointer */
    tti_input_hide_password(owner);
    if (is_dropdown ? tti_items[title].entries->count == 0 : tti_items[title].first < 0)
        return;
    window = tti_window_add(TTI_MENU, owner);
    if (window < 0)
        return;
    tti_windows[window].item = title;
    menu.window = window;
    menu.title = title;
    menu.down = down;
    menu.place = anchor;
    tti_input_changed(title);
    /* A menu hangs below the line of the bar, a list shares its line with the field. */
    anchor.height += is_context ? 0 : is_dropdown ? -TTI_BORDER : TTI_BORDER;
    if (tti_window_open(window, anchor) != 0) {
        /* Another program holds the pointer. Rather no menu than one that
         * cannot be closed. */
        tti_menu_close();
        return;
    }
    if (is_dropdown && tti_items[title].value >= 0) {
        select_row(tti_items[title].value);
        show_row(tti_items[title].value);
    }
}

void tti_menu_open(int title, int by_pointer)
{
    open_menu(title, by_pointer ? DOWN_ON_TITLE : NOT_DOWN);
    if (!by_pointer && menu.window >= 0 && menu.selected < 0)
        move_selection(0);
}

void tti_menu_open_at(int context, tti_rect place, int by_pointer)
{
    tti_menu_close();
    tti_items[context].rect = place;
    open_menu(context, NOT_DOWN);
    if (!by_pointer && menu.window >= 0)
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
    int offset = tti_items[menu.title].offset;

    open_menu(menu.title, menu.down);
    if (menu.window < 0)
        return;
    select_row(selected);
    if (is_list())
        tti_input_scroll_to(menu.title, offset);
}

void tti_menu_follow(int window)
{
    tti_rect now;

    if (menu.window < 0 || tti_items[menu.title].window != window)
        return;
    now = tti_items[menu.title].rect;
    if (now.x != menu.place.x || now.y != menu.place.y || now.width != menu.place.width ||
        now.height != menu.place.height)
        tti_menu_open_again();
}

/* The menu beside the open one. */
static void open_menu_beside(int back)
{
    neighbours found = {-1, -1, -1, -1, 0};
    int parent = tti_items[menu.title].parent;

    if (tti_items[menu.title].kind == TTI_CONTEXT)
        return;
    for (int i = tti_items[parent].first; i >= 0; i = tti_items[i].next)
        look_at(&found, i, menu.title,
                tti_items[i].kind == TTI_MENU_TITLE && tti_items[i].first >= 0);
    if (neighbour(&found, back) >= 0)
        tti_menu_open(neighbour(&found, back), 0);
}

int tti_menu_open_for(int window, int letter)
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
            tti_menu_open(i, 0);
            return 1;
        }
    }
    return 0;
}

static void choose(int row, int modifiers)
{
    int title = menu.title;

    /* It may have become disabled after it was selected. */
    if (row < 0 || is_disabled(row))
        return;
    tti_menu_close();
    if (tti_items[title].kind == TTI_DROPDOWN)
        tti_input_user_value(title, row);
    else if (tti_items[row].ticks)
        tti_input_user_value(row, !tti_items[row].value);
    else
        tti_input_press(row, 0, 0, modifiers);
}

static int row_at(int x, int y)
{
    if (is_list() && !tti_rect_contains(tti_layout_popup(&tti_items[menu.title]), x, y))
        return -1;
    for (int i = first_row(); i >= 0; i = row_after(i))
        if (tti_rect_contains(rect_of(i), x, y))
            return i;
    return -1;
}

/* The scroll bar of a long list. 1 if the event was for it. */
static int bar_pointer(int what, int x, int y)
{
    int is_held = tti_input_scroll_part(menu.title) != TTI_NOWHERE;

    if (!is_list())
        return 0;
    if (what == TTI_PRESS &&
        tti_rect_contains(tti_layout_scroll_bar(&tti_items[menu.title]), x, y))
        tti_input_press_bar(menu.title, x, y);
    else if (!is_held)
        return 0;
    else if (what == TTI_MOVE)
        tti_input_drag_bar(menu.title, x, y);
    else
        tti_input_let_go();
    return 1;
}

/* The pointer in an open menu, or anywhere outside while X gives us all of its
 * events. */
static void menu_pointer(int what, int x, int y)
{
    const tti_window *w = &tti_windows[menu.window];
    int row = row_at(x, y);
    int down = menu.down;

    if (bar_pointer(what, x, y))
        return;

    switch (what) {
    case TTI_PRESS:
        if (!tti_rect_contains((tti_rect){0, 0, w->width, w->height}, x, y))
            tti_menu_close();
        else
            select_row(row);
        menu.down = DOWN_IN_MENU;
        break;
    case TTI_RELEASE:
        menu.down = NOT_DOWN;
        /* Where the screen is too small, the menu covers its own title. The
         * click that opened it must not choose what appears there. */
        if (down == DOWN_IN_MENU ||
            (down == DOWN_ON_TITLE &&
             !tti_rect_contains(tti_items[menu.title].rect, x + w->placed_x, y + w->placed_y)))
            choose(row, 0);
        break;
    case TTI_LEAVE: select_row(-1); break;
    default: select_row(row); break;
    }
}

int tti_menu_title_at(int window, int x, int y)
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

    /* The handle of a scroll bar stays held outside, too. */
    if (tti_input_scroll_part(menu.title) != TTI_NOWHERE && window == open->owner) {
        bar_pointer(what, x - place.x, y - place.y);
        return;
    }
    if (window != open->owner) {
        if (what == TTI_PRESS)
            tti_menu_close();
        return;
    }
    /* While the button is down since the menu title, Wayland keeps reporting to
     * the window, even when the pointer is over the menu. */
    if (tti_rect_contains(place, x, y)) {
        menu_pointer(what, x - place.x, y - place.y);
        return;
    }
    title = tti_items[menu.title].kind == TTI_MENU_TITLE ? tti_menu_title_at(window, x, y) : -1;
    if (title >= 0 && tti_items[title].first < 0)
        title = -1; /* there is nothing to open */
    if (what == TTI_RELEASE)
        menu.down = NOT_DOWN;
    else if (what == TTI_PRESS && (title < 0 || title == menu.title))
        tti_menu_close();
    else if (what == TTI_PRESS)
        open_menu(title, DOWN_ON_TITLE);
    else if (what == TTI_MOVE && title >= 0 && title != menu.title)
        open_menu(title, menu.down);
    else if (what == TTI_MOVE)
        select_row(-1);
}

void tti_menu_pointer(int window, int what, int x, int y)
{
    if (window == menu.window)
        menu_pointer(what, x, y);
    else
        pointer_beside_menu(window, what, x, y);
}

void tti_menu_wheel(int down)
{
    if (is_list())
        tti_input_scroll_to(menu.title, tti_items[menu.title].offset + down);
}

/* The next row that begins with this letter, round and round. */
static void select_letter(int letter)
{
    int count = tti_items[menu.title].entries->count;
    int modifiers = 0;

    tti_key_simplify(&letter, &modifiers);
    for (int i = 1; i <= count; i++) {
        int row = (menu.selected + i) % count;
        const char *text = tti_entries_text(tti_items[menu.title].entries, row, 0);
        int first = tti_next_character(&text);
        tti_key_simplify(&first, &modifiers);
        if (first == letter && !is_disabled(row)) {
            select_row(row);
            show_row(row);
            return;
        }
    }
}

/* Keys that only a list has. */
static void list_key(int key, int modifiers)
{
    int page = tti_items[menu.title].seen / TTI_ROW_HEIGHT;

    switch (key) {
    case TT_KEY_HOME:
    case TT_KEY_END:
        select_row(-1);
        move_selection(key == TT_KEY_END);
        break;
    case TT_KEY_PAGE_UP:
    case TT_KEY_PAGE_DOWN:
        for (int i = 1; i < page; i++) {
            int before = menu.selected;
            move_selection(key == TT_KEY_PAGE_UP);
            /* Not round and round here. */
            if (before >= 0 && (menu.selected < before) != (key == TT_KEY_PAGE_UP)) {
                select_row(before);
                show_row(before);
                break;
            }
        }
        break;
    default:
        if ((modifiers & (TT_CTRL | TT_ALT)) == 0 && key > ' ' && key < TT_KEY_LEFT)
            select_letter(key);
        break;
    }
}

void tti_menu_key(int key, int modifiers)
{
    switch (key) {
    case TT_KEY_UP: move_selection(1); break;
    case TT_KEY_DOWN: move_selection(0); break;
    case TT_KEY_LEFT:
    case TT_KEY_RIGHT:
        if (!is_list())
            open_menu_beside(key == TT_KEY_LEFT);
        break;
    case TT_KEY_ENTER:
    case ' ':
        choose(menu.selected, modifiers);
        break;
    case TT_KEY_ESCAPE:
    case TT_KEY_F1 + 9: tti_menu_close(); break;
    default:
        if (is_list())
            list_key(key, modifiers);
        break;
    }
}

void tti_window_dismissed(int window) { tti_window_close(window); }
