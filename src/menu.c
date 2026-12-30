/* Menus with their submenus, and the open list of a drop-down list. One of them can be open. */
#include "menu.h"
#include "edit_menu.h"
#include "input.h"
#include "item.h"
#include "layout.h"
#include "look.h"
#include "paint.h"
#include "twotone.h"

/* Where the pointer button went down, as far as a menu cares. Letting it go
 * elsewhere than in a menu, or without having pressed it, chooses nothing. */
enum { NOT_DOWN, DOWN_ON_TITLE, DOWN_IN_MENU };

/* What is open: the menu that was opened first, and then the submenus, each beside a row of the
 * one before it. The title is the item it hangs from. */
typedef struct {
    int window, title, selected;
    tti_rect place; /* of the title when it was opened */
} level;
static level levels[TTI_MENU_LEVELS_MOST];
static int depth; /* how many of them are open */
static int button_down = NOT_DOWN;
/* Where the pointer was last, in the window that all of it belongs to. */
static int last_x, last_y;

/* ---- The rows of what is open ----
 *
 * An entry of a menu is an item, and is named by its place in tti_items. A row of a
 * list is not, and is named by its number. */

static int is_list(int title) { return tti_items[title].kind == TTI_DROPDOWN; }
static int list_is_open(void) { return depth > 0 && is_list(levels[0].title); }

static int first_row(int title)
{
    if (is_list(title))
        return tti_items[title].entries->count > 0 ? 0 : -1;
    return tti_items[title].first;
}

static int row_after(int title, int row)
{
    if (is_list(title))
        return row + 1 < tti_items[title].entries->count ? row + 1 : -1;
    return tti_items[row].next;
}

static int is_disabled(int title, int row)
{
    if (is_list(title))
        return tti_items[title].entries->table[row].disabled;
    return tti_items[row].kind == TTI_MENU_LINE || tti_items[row].disabled;
}

static tti_rect rect_of(int title, int row)
{
    return is_list(title) ? tti_layout_row(&tti_items[title], row) : tti_items[row].rect;
}

static void row_changed(const level *at, int row)
{
    if (is_list(at->title))
        tti_window_changed(at->window, tti_rect_common(tti_layout_popup(&tti_items[at->title]),
                                                       rect_of(at->title, row)));
    else
        tti_input_changed(row);
}

int tti_menu_window(void) { return depth > 0 ? levels[0].window : -1; }

int tti_menu_window_of(int item)
{
    int title = is_list(item) ? item : tti_items[item].parent;

    for (int i = 0; i < depth; i++)
        if (levels[i].title == title)
            return levels[i].window;
    return -1;
}

/* The place of this window among those that are open, or -1. */
static int level_of(int window)
{
    for (int i = 0; i < depth; i++)
        if (levels[i].window == window)
            return i;
    return -1;
}

int tti_menu_has_window(int window) { return level_of(window) >= 0; }

int tti_menu_selected(void)
{
    for (int i = depth - 1; i >= 0; i--)
        if (levels[i].selected >= 0)
            return is_list(levels[i].title) ? -1 : levels[i].selected;
    return -1;
}

int tti_menu_state(int item)
{
    for (int i = 0; i < depth; i++)
        if (item == levels[i].title || (!is_list(levels[i].title) && item == levels[i].selected))
            return 1;
    return 0;
}

int tti_menu_row_state(int row)
{
    const level *at = &levels[0];

    return (row == at->selected ? TTI_PRESSED : 0) |
           (row == tti_items[at->title].value ? TTI_CHOSEN : 0) |
           (is_disabled(at->title, row) ? TTI_DISABLED : 0);
}

void tti_menu_forget(int window)
{
    int at = level_of(window);

    if (at < 0)
        return;
    depth = at; /* those that hang from it are closed already */
    if (at == 0) {
        button_down = NOT_DOWN;
        tti_input_changed(levels[0].title);
    }
}

/* Only so many stay open. */
static void close_to(int count)
{
    if (depth > count)
        tti_window_close(levels[count].window); /* with all behind it; and that forgets them */
}

void tti_menu_close(void) { close_to(0); }

static void select_row(level *at, int row)
{
    int before = at->selected;

    if (row >= 0 && is_disabled(at->title, row))
        row = -1;
    if (row == before)
        return;
    close_to((int)(at - levels) + 1); /* it belonged to the other row */
    at->selected = row;
    if (before >= 0)
        row_changed(at, before);
    if (row >= 0)
        row_changed(at, row);
}

/* Scrolls a long list until this row can be seen. */
static void show_row(const level *at, int row)
{
    const tti_item *list = &tti_items[at->title];
    tti_rect room = tti_layout_popup(list);
    tti_rect rect;

    if (!is_list(at->title) || row < 0)
        return;
    rect = rect_of(at->title, row);
    if (rect.y < room.y)
        tti_input_scroll_to(at->title, list->offset - (room.y - rect.y));
    else if (rect.y + rect.height > room.y + room.height)
        tti_input_scroll_to(at->title,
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
static void move_selection(level *at, int back)
{
    neighbours found = {-1, -1, -1, -1, 0};
    int row;

    for (int i = first_row(at->title); i >= 0; i = row_after(at->title, i))
        look_at(&found, i, at->selected, !is_disabled(at->title, i));
    row = neighbour(&found, back);
    if (row >= 0)
        select_row(at, row);
    show_row(at, row);
}

/* Opens the window for this title, which hangs from the anchor in the owner. */
static int open_level(int title, int owner, tti_rect anchor)
{
    int window = tti_window_add(TTI_MENU, owner);

    if (window < 0)
        return 0;
    tti_windows[window].item = title;
    levels[depth++] = (level){window, title, -1, tti_items[title].rect};
    tti_input_changed(title);
    if (tti_window_open(window, anchor) == 0)
        return 1;
    /* Another program holds the pointer. Rather no menu than one that cannot be closed. */
    tti_window_close(window);
    return 0;
}

static void open_menu(int title, int down)
{
    int owner = tti_items[title].window;
    tti_rect anchor = tti_items[title].rect;
    int is_context = tti_items[title].kind == TTI_CONTEXT;

    tti_menu_close();
    tti_input_let_go(); /* from now on the menu gets the pointer */
    tti_input_hide_password(owner);
    if (first_row(title) < 0)
        return;
    /* A menu hangs below the line of the bar, a list shares its line with the field. */
    anchor.height += is_context ? 0 : is_list(title) ? -TTI_BORDER : TTI_BORDER;
    if (!open_level(title, owner, anchor))
        return;
    button_down = down;
    if (is_list(title) && tti_items[title].value >= 0) {
        select_row(&levels[0], tti_items[title].value);
        show_row(&levels[0], tti_items[title].value);
    }
}

void tti_menu_open(int title, int by_pointer)
{
    open_menu(title, by_pointer ? DOWN_ON_TITLE : NOT_DOWN);
    if (!by_pointer && depth > 0 && levels[0].selected < 0)
        move_selection(&levels[0], 0);
}

void tti_menu_open_at(int context, tti_rect place, int by_pointer)
{
    tti_menu_close();
    tti_items[context].rect = place;
    open_menu(context, NOT_DOWN);
    if (!by_pointer && depth > 0)
        move_selection(&levels[0], 0);
}

/* The selected row of this menu has a submenu: opens it, if it is not open. 1 if it is. */
static int open_submenu(level *at)
{
    int row = at->selected;
    int place = (int)(at - levels);
    tti_rect anchor;

    if (is_list(at->title) || row < 0 || tti_items[row].kind != TTI_SUBMENU ||
        tti_items[row].first < 0)
        return 0;
    if (place + 1 < depth)
        return 1;
    anchor = tti_items[row].rect;
    anchor.y -= TTI_BORDER; /* then its first row is beside this one */
    return open_level(row, at->window, anchor);
}

void tti_menu_arrange(int title)
{
    for (int i = 0; i < depth; i++)
        if (levels[i].title == title)
            tti_window_arrange(levels[i].window);
}

/* Closes this one and opens it again, where its title is now. */
static void open_again(int place)
{
    int selected = levels[place].selected;
    int offset = (int)tti_items[levels[place].title].offset;
    int down = button_down;

    if (place > 0) {
        close_to(place);
        if (!open_submenu(&levels[place - 1]))
            return;
    } else {
        open_menu(levels[0].title, down);
        if (depth == 0)
            return;
    }
    select_row(&levels[place], selected);
    if (list_is_open())
        tti_input_scroll_to(levels[0].title, offset);
}

/* Servers do not like it when an open menu changes its size. */
void tti_menu_open_again(int window)
{
    if (level_of(window) >= 0)
        open_again(level_of(window));
}

void tti_menu_follow(int window)
{
    for (int i = 0; i < depth; i++) {
        tti_rect now = tti_items[levels[i].title].rect;
        tti_rect before = levels[i].place;
        if (tti_windows[levels[i].window].owner == window &&
            (now.x != before.x || now.y != before.y || now.width != before.width ||
             now.height != before.height)) {
            open_again(i);
            return;
        }
    }
}

/* The menu beside the open one. */
static void open_menu_beside(int back)
{
    neighbours found = {-1, -1, -1, -1, 0};
    int title = levels[0].title;

    if (tti_items[title].kind != TTI_MENU_TITLE)
        return;
    for (int i = tti_items[tti_items[title].parent].first; i >= 0; i = tti_items[i].next)
        look_at(&found, i, title, tti_items[i].kind == TTI_MENU_TITLE && tti_items[i].first >= 0);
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

static void choose(const level *at, int row, int modifiers)
{
    int title = at->title;

    /* It may have become disabled after it was selected. A submenu is open already. */
    if (row < 0 || is_disabled(title, row) ||
        (!is_list(title) && tti_items[row].kind == TTI_SUBMENU))
        return;
    tti_menu_close();
    if (is_list(title))
        tti_input_user_value(title, row);
    else if (tti_items[row].edits)
        tti_edit_menu_chosen(row);
    else if (tti_items[row].ticks)
        tti_input_user_value(row, !tti_items[row].value);
    else
        tti_input_press(row, 0, 0, modifiers);
}

static int row_at(const level *at, int x, int y)
{
    if (is_list(at->title) &&
        !tti_rect_contains(tti_layout_popup(&tti_items[at->title]), x, y))
        return -1;
    for (int i = first_row(at->title); i >= 0; i = row_after(at->title, i))
        if (tti_rect_contains(rect_of(at->title, i), x, y))
            return i;
    return -1;
}

/* The scroll bar of a long list. 1 if the event was for it. */
static int bar_pointer(int what, int x, int y)
{
    int title = levels[0].title;

    if (!is_list(title))
        return 0;
    if (what == TTI_PRESS && tti_rect_contains(tti_layout_scroll_bar(&tti_items[title]), x, y))
        tti_input_press_bar(title, x, y);
    else if (tti_input_scroll_part(title) == TTI_NOWHERE)
        return 0;
    else if (what == TTI_MOVE)
        tti_input_drag_bar(title, x, y);
    else
        tti_input_let_go();
    return 1;
}

/* Where this window of a menu is, in the window that all of it belongs to. */
static tti_rect place_of(const level *at)
{
    tti_rect rect = {0, 0, tti_windows[at->window].width, tti_windows[at->window].height};

    for (const level *each = at; each >= levels; each--) {
        rect.x += tti_windows[each->window].placed_x;
        rect.y += tti_windows[each->window].placed_y;
    }
    return rect;
}

/* On its way to an open submenu, the pointer crosses the rows above or below. They must not
 * close it, as long as it goes more to that side than up or down. */
static int is_on_way(const level *at, int right, int down)
{
    int is_open = (int)(at - levels) + 1 < depth;
    int is_left = is_open && tti_windows[at[1].window].placed_x < 0;

    right = is_left ? -right : right;
    return is_open && right > 0 && 2 * right >= (down < 0 ? -down : down);
}

/* The pointer over this menu. The place is in its window. */
static void point_at(level *at, int what, int x, int y, int right, int down)
{
    int row = row_at(at, x, y);
    int before = button_down;

    switch (what) {
    case TTI_PRESS:
        button_down = DOWN_IN_MENU;
        select_row(at, row);
        open_submenu(at);
        break;
    case TTI_RELEASE:
        button_down = NOT_DOWN;
        /* Where the screen is too small, the menu covers its own title. The
         * click that opened it must not choose what appears there. */
        if (before == DOWN_IN_MENU ||
            (before == DOWN_ON_TITLE &&
             !tti_rect_contains(tti_items[levels[0].title].rect, last_x, last_y)))
            choose(at, row, 0);
        break;
    default:
        if (row != at->selected && is_on_way(at, right, down))
            break;
        /* Beside the rows, and on a line, an open submenu stays. */
        if ((row >= 0 && !is_disabled(at->title, row)) || (int)(at - levels) + 1 == depth)
            select_row(at, row);
        open_submenu(at);
        break;
    }
}

/* The pointer in the window that all of it belongs to. The windows of the menus lie above it, the
 * last one on top. 1 if it is over one of them. */
static int point(int what, int x, int y)
{
    int right = x - last_x;
    int down = y - last_y;

    last_x = x;
    last_y = y;
    for (level *at = &levels[depth - 1]; at >= levels; at--) {
        tti_rect place = place_of(at);
        if (tti_rect_contains(place, x, y)) {
            point_at(at, what, x - place.x, y - place.y, right, down);
            return 1;
        }
    }
    return 0;
}

/* The pointer in an open menu, or anywhere outside while X gives us all of its
 * events. */
static void menu_pointer(level *at, int what, int x, int y)
{
    tti_rect place = place_of(at);

    if (bar_pointer(what, x, y))
        return;
    if (what == TTI_LEAVE) {
        if ((int)(at - levels) + 1 == depth) /* or else the submenu would go, too */
            select_row(at, -1);
    } else if (!point(what, x + place.x, y + place.y)) {
        if (what == TTI_PRESS)
            tti_menu_close();
        else if (what == TTI_RELEASE)
            button_down = NOT_DOWN;
        else
            select_row(&levels[depth - 1], -1);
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
    int owner = tti_windows[levels[0].window].owner;
    int title;

    /* The handle of a scroll bar stays held outside, too. */
    if (tti_input_scroll_part(levels[0].title) != TTI_NOWHERE && window == owner) {
        tti_rect place = place_of(&levels[0]);
        bar_pointer(what, x - place.x, y - place.y);
        return;
    }
    if (window != owner) {
        if (what == TTI_PRESS)
            tti_menu_close();
        return;
    }
    /* While the button is down since the menu title, Wayland keeps reporting to
     * the window, even when the pointer is over the menu. */
    if (what != TTI_LEAVE && point(what, x, y))
        return;
    title = tti_items[levels[0].title].kind == TTI_MENU_TITLE ? tti_menu_title_at(window, x, y)
                                                              : -1;
    if (title >= 0 && tti_items[title].first < 0)
        title = -1; /* there is nothing to open */
    if (what == TTI_RELEASE)
        button_down = NOT_DOWN;
    else if (what == TTI_PRESS && (title < 0 || title == levels[0].title))
        tti_menu_close();
    else if (what == TTI_PRESS)
        open_menu(title, DOWN_ON_TITLE);
    else if (what == TTI_MOVE && title >= 0 && title != levels[0].title)
        open_menu(title, button_down);
    else if (what == TTI_MOVE)
        select_row(&levels[depth - 1], -1);
}

void tti_menu_pointer(int window, int what, int x, int y)
{
    int at = level_of(window);

    if (at >= 0)
        menu_pointer(&levels[at], what, x, y);
    else
        pointer_beside_menu(window, what, x, y);
}

void tti_menu_wheel(int down)
{
    if (list_is_open())
        tti_input_scroll_to(levels[0].title, tti_items[levels[0].title].offset + down);
}

/* The next row that begins with this letter, round and round. */
static void select_letter(int letter)
{
    level *at = &levels[0];
    int count = tti_items[at->title].entries->count;
    int modifiers = 0;

    tti_key_simplify(&letter, &modifiers);
    for (int i = 1; i <= count; i++) {
        int row = (at->selected + i) % count;
        const char *text = tti_entries_text(tti_items[at->title].entries, row, 0);
        int first = tti_next_character(&text);
        tti_key_simplify(&first, &modifiers);
        if (first == letter && !is_disabled(at->title, row)) {
            select_row(at, row);
            show_row(at, row);
            return;
        }
    }
}

/* Keys that only a list has. */
static void list_key(int key, int modifiers)
{
    level *at = &levels[0];
    int page = tti_items[at->title].seen / TTI_ROW_HEIGHT;

    switch (key) {
    case TT_KEY_HOME:
    case TT_KEY_END:
        select_row(at, -1);
        move_selection(at, key == TT_KEY_END);
        break;
    case TT_KEY_PAGE_UP:
    case TT_KEY_PAGE_DOWN:
        for (int i = 1; i < page; i++) {
            int before = at->selected;
            move_selection(at, key == TT_KEY_PAGE_UP);
            /* Not round and round here. */
            if (before >= 0 && (at->selected < before) != (key == TT_KEY_PAGE_UP)) {
                select_row(at, before);
                show_row(at, before);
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

/* To the side: into a submenu and out of it, or else to the next menu. */
static void key_to_side(int back)
{
    level *at = &levels[depth - 1];

    if (back && depth > 1)
        close_to(depth - 1);
    else if (!back && open_submenu(at))
        move_selection(&levels[depth - 1], 0);
    else
        open_menu_beside(back);
}

void tti_menu_key(int key, int modifiers)
{
    level *at = &levels[depth - 1];

    switch (key) {
    case TT_KEY_UP: move_selection(at, 1); break;
    case TT_KEY_DOWN: move_selection(at, 0); break;
    case TT_KEY_LEFT:
    case TT_KEY_RIGHT:
        if (!list_is_open())
            key_to_side(key == TT_KEY_LEFT);
        break;
    case TT_KEY_ENTER:
    case ' ':
        if (open_submenu(at))
            move_selection(&levels[depth - 1], 0);
        else
            choose(at, at->selected, modifiers);
        break;
    case TT_KEY_ESCAPE: close_to(depth - 1); break;
    case TT_KEY_F1 + 9: tti_menu_close(); break;
    default:
        if (list_is_open())
            list_key(key, modifiers);
        break;
    }
}

void tti_window_dismissed(int window) { tti_window_close(window); }
