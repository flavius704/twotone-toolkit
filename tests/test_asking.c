/* Context menus, the help line, and everything that asks the user something. */
#include "menu.h"
#include "redraw.h"
#include "rows.h"
#include "user.h"

static int window;

static tti_item *it(int item) { return &tti_items[tti_item_find(item)]; }

static int value(int item)
{
    int result = -100;

    CHECK(tt_value(item, &result) == 0);
    return result;
}

/* The last event of this kind since the last call: its item, or 0. */
static int last(int type)
{
    int item = 0;

    while (tt_wait(&event, 0) > 0)
        if (event.type == type)
            item = event.item;
    return item;
}

static const char *help(void) { return tti_input_help(tti_window_find(window)); }

static tti_rect middle_of(int item)
{
    tti_rect rect = it(item)->rect;

    return (tti_rect){rect.x + rect.width / 2, rect.y + rect.height / 2, 1, 1};
}

static void right(int x, int y)
{
    tti_right(tti_window_find(window), x, y, 0);
    settle();
}

/* A click on an entry of the open menu. */
static void choose(int entry)
{
    tti_rect at = middle_of(entry);

    tti_pointer(tti_menu_window(), TTI_PRESS, at.x, at.y, 0);
    tti_pointer(tti_menu_window(), TTI_RELEASE, at.x, at.y, 0);
}

static void check_ticks(void)
{
    int menu = tt_menu(window, "View");
    int first = tt_menu_item(menu, "Play");
    int line = tt_line(menu);
    int full = tt_check(menu, "Full screen");
    int gone = tt_check(menu, "Remove");

    CHECK(first > 0 && line > 0 && full > 0 && gone > 0);
    CHECK(tt_set_key(full, TT_KEY_F1 + 10, 0) == 0 && tt_set_enabled(gone, 0) == 0);
    CHECK(tt_value(first, &full) == TT_ERROR_HANDLE && value(full) == 0);
    CHECK(tt_set_value(first, 1) == TT_ERROR_HANDLE && tt_set_value(full, 2) == TT_ERROR_VALUE);
    CHECK(tt_set_text(line, "x") == TT_ERROR_HANDLE && tt_set_enabled(line, 0) == TT_ERROR_HANDLE);
    settle();
    key(window, TT_KEY_F1 + 10, 0);
    CHECK(last(TT_EVENT_CHANGE) == full && value(full) == 1);
    key(window, TT_KEY_F1 + 9, 0);
    settle();
    CHECK(is_drawn_completely());
    /* The line is never selected, and nothing disabled is. */
    CHECK(tti_menu_selected() == tti_item_find(first));
    key(window, TT_KEY_DOWN, 0);
    CHECK(tti_menu_selected() == tti_item_find(full));
    key(window, TT_KEY_DOWN, 0);
    CHECK(tti_menu_selected() == tti_item_find(first));
    key(window, TT_KEY_UP, 0);
    settle();
    CHECK(is_drawn_completely());
    key(window, ' ', 0);
    CHECK(last(TT_EVENT_CHANGE) == full && value(full) == 0 && tti_menu_window() < 0);
    /* What the program does is not reported. */
    CHECK(tt_set_value(full, 1) == 0 && last(TT_EVENT_CHANGE) == 0);
    tti_menu_open(tti_item_find(menu), 0);
    settle();
    CHECK(it(line)->rect.height == TTI_BORDER && it(full)->rect.y == it(line)->rect.y + TTI_BORDER);
    choose(line);
    CHECK(tti_menu_window() >= 0 && pressed() == 0);
    CHECK(tt_set_value(full, 0) == 0);
    settle();
    CHECK(is_drawn_completely());
    tti_menu_close();
}

static void check_context(void)
{
    int list = tt_list(window);
    int button = tt_button(window, "Button");
    int menu = tt_context_menu(list);
    int remove = tt_menu_item(menu, "Remove");
    int others = tt_context_menu(window);
    int about = tt_menu_item(others, "About");
    tti_rect row;
    tti_rect at;

    CHECK(menu > 0 && remove > 0 && others > 0 && about > 0);
    CHECK(tt_context_menu(list) == TT_ERROR_VALUE && tt_context_menu(remove) == TT_ERROR_HANDLE);
    CHECK(tt_context_menu(menu) == TT_ERROR_HANDLE && tt_button(menu, "x") == TT_ERROR_HANDLE);
    CHECK(tt_weight(menu, 1, 1) == TT_ERROR_HANDLE && tt_set_text(menu, "x") == TT_ERROR_HANDLE);
    CHECK(tt_set_key(remove, TT_KEY_DELETE, 0) == 0);
    for (int i = 0; i < 5; i++)
        tt_add(list, "Row");
    settle();
    /* The row there is chosen first, and the menu opens at the pointer. */
    row = tti_rows_rect(it(list), 3);
    right(row.x + 30, row.y + 5);
    CHECK(tti_menu_window() >= 0 && value(list) == 3);
    CHECK(tti_windows[tti_menu_window()].placed_x == row.x + 30);
    CHECK(is_drawn_completely());
    choose(remove);
    CHECK(pressed() == remove && tti_menu_window() < 0);
    /* Its key works although nothing of it can be seen. */
    key(window, TT_KEY_DELETE, 0);
    CHECK(pressed() == remove);

    /* The button has none, so it is that of the window. */
    at = middle_of(button);
    right(at.x, at.y);
    CHECK(tti_menu_window() >= 0 && tti_windows[tti_menu_window()].item == tti_item_find(others));
    CHECK(value(list) == 3);
    /* A right click beside it closes it and opens the one that belongs there. */
    right(row.x + 30, row.y + 5);
    CHECK(tti_menu_window() >= 0 && tti_windows[tti_menu_window()].item == tti_item_find(menu));
    key(window, TT_KEY_RIGHT, 0); /* there is nothing beside it */
    CHECK(tti_menu_window() >= 0);
    key(window, TT_KEY_ESCAPE, 0);
    CHECK(tti_menu_window() < 0);

    /* With the keyboard: below the chosen row. */
    CHECK(tt_set_focus(list) == 0);
    key(window, TT_KEY_F1 + 9, TT_SHIFT);
    settle();
    CHECK(tti_menu_window() >= 0 && tti_menu_selected() == tti_item_find(remove));
    CHECK(tti_windows[tti_menu_window()].placed_y == row.y + row.height);
    key(window, TT_KEY_ENTER, 0);
    CHECK(pressed() == remove);
    key(window, TT_KEY_MENU, 0);
    CHECK(tti_menu_window() >= 0);
    tti_menu_close();

    /* A finger that stays. A button is pressed, however long it takes. */
    tti_pointer(tti_window_find(window), TTI_PRESS, row.x + 30, row.y + 5, 5000);
    tti_pointer(tti_window_find(window), TTI_RELEASE, row.x + 32, row.y + 5, 5300);
    CHECK(tti_menu_window() < 0);
    tti_pointer(tti_window_find(window), TTI_PRESS, row.x + 30, row.y + 5, 7000);
    tti_pointer(tti_window_find(window), TTI_RELEASE, row.x + 90, row.y + 5, 7900);
    CHECK(tti_menu_window() < 0);
    tti_pointer(tti_window_find(window), TTI_PRESS, row.x + 30, row.y + 5, 9000);
    tti_pointer(tti_window_find(window), TTI_RELEASE, row.x + 32, row.y + 5, 9900);
    CHECK(tti_menu_window() >= 0);
    tti_menu_close();
    /* Pressed twice, but only for a short time. The second one closes a menu. */
    tti_pointer(tti_window_find(window), TTI_PRESS, row.x + 30, row.y + 5, 11000);
    tti_pointer(tti_window_find(window), TTI_RELEASE, row.x + 30, row.y + 5, 11100);
    key(window, TT_KEY_MENU, 0);
    CHECK(tti_menu_window() >= 0);
    tti_pointer(tti_window_find(window), TTI_PRESS, row.x + 30, row.y + 5, 13000);
    tti_pointer(tti_window_find(window), TTI_RELEASE, row.x + 30, row.y + 5, 13100);
    CHECK(tti_menu_window() < 0);
    last(0);
    tti_pointer(tti_window_find(window), TTI_PRESS, at.x, at.y, 15000);
    tti_pointer(tti_window_find(window), TTI_RELEASE, at.x, at.y, 19000);
    CHECK(tti_menu_window() < 0 && pressed() == button);

    /* With several chosen rows, the menu is for all of them. */
    CHECK(tt_set_multiple(list, 1) == 0 && tt_set_selected(list, 0, 1) == 0);
    right(row.x + 30, row.y + 5);
    CHECK(tt_selected(list, 0) == 1 && tt_selected(list, 3) == 1);
    tti_menu_close();
    row = tti_rows_rect(it(list), 1);
    right(row.x + 30, row.y + 5);
    CHECK(tt_selected(list, 0) == 0 && tt_selected(list, 1) == 1);
}

/* The pointer at this row, which can be in any of the open menus. */
static void at_row(int what, int item)
{
    tti_rect at = middle_of(item);

    tti_pointer(tti_menu_window_of(tti_item_find(item)), what, at.x, at.y, 0);
}

static int is_seen(int item) { return tti_menu_window_of(tti_item_find(item)) >= 0; }
static int is_selected(int item) { return tti_menu_selected() == tti_item_find(item); }

static void check_submenus(void)
{
    int file = tt_menu(window, "File");
    int edit = tt_menu(window, "Edit");
    int open = tt_menu_item(file, "Open");
    int recent = tt_submenu(file, "Open Recent");
    int save = tt_menu_item(file, "Save");
    int one = tt_menu_item(recent, "one.txt");
    int older = tt_submenu(recent, "Older");
    int two = tt_menu_item(older, "two.txt");
    int deep = tt_submenu(older, "Deep");
    int three = tt_check(deep, "three.txt");
    int empty = tt_submenu(file, "Empty");
    int menu = tt_context_menu(window);
    int under = tt_submenu(menu, "More");
    int about = tt_menu_item(under, "About");
    int first;
    tti_rect at;

    CHECK(one > 0 && two > 0 && three > 0 && about > 0 && empty > 0);
    CHECK(tt_submenu(deep, "x") == TT_ERROR_FULL && tt_submenu(window, "x") == TT_ERROR_HANDLE);
    CHECK(tt_submenu(open, "x") == TT_ERROR_HANDLE && tt_button(recent, "x") == TT_ERROR_HANDLE);
    CHECK(tt_set_key(recent, 'r', TT_CTRL) == TT_ERROR_HANDLE);
    CHECK(tt_context_menu(recent) == TT_ERROR_HANDLE && tt_menu_item(edit, "Undo") > 0);
    CHECK(tt_set_key(two, '2', TT_CTRL) == 0 && tt_set_key(about, '3', TT_CTRL) == 0);
    settle();
    /* Keys work without the menu, also from its depth. */
    key(window, '2', TT_CTRL);
    CHECK(pressed() == two);
    key(window, '3', TT_CTRL);
    CHECK(pressed() == about);

    /* With the keyboard: to the right into it, to the left out of it. */
    key(window, TT_KEY_F1 + 9, 0);
    key(window, TT_KEY_DOWN, 0);
    settle();
    CHECK(is_selected(recent) && !is_seen(one));
    key(window, TT_KEY_RIGHT, 0);
    settle();
    CHECK(is_selected(one) && is_seen(open) && (state(recent) & TTI_PRESSED));
    CHECK(is_drawn_completely());
    first = tti_menu_window_of(tti_item_find(one));
    CHECK(tti_windows[first].placed_x > 100 && tti_windows[first].owner == tti_menu_window());
    key(window, TT_KEY_DOWN, 0);
    key(window, TT_KEY_ENTER, 0);
    settle();
    CHECK(is_selected(two));
    key(window, TT_KEY_DOWN, 0);
    key(window, ' ', 0);
    settle();
    CHECK(is_selected(three) && is_drawn_completely());
    key(window, TT_KEY_LEFT, 0);
    CHECK(!is_seen(three) && is_selected(deep));
    key(window, TT_KEY_ESCAPE, 0);
    CHECK(!is_seen(two) && is_selected(older));
    key(window, TT_KEY_UP, 0);
    key(window, TT_KEY_RIGHT, 0); /* there is no submenu here, so the next menu opens */
    CHECK(tti_windows[tti_menu_window()].item == tti_item_find(edit));
    tti_menu_close();

    /* With the pointer. */
    point(TTI_PRESS, file);
    point(TTI_RELEASE, file);
    settle();
    at_row(TTI_MOVE, recent);
    settle();
    CHECK(is_seen(one) && tti_menu_selected() == tti_item_find(recent));
    at_row(TTI_RELEASE, recent); /* chooses nothing and closes nothing */
    CHECK(is_seen(one) && pressed() == 0);
    at_row(TTI_MOVE, save); /* another row closes it */
    CHECK(!is_seen(one) && is_seen(open) && is_selected(save));
    at_row(TTI_MOVE, recent);
    settle();
    /* On the way to it, across the row below. */
    at = middle_of(save);
    tti_pointer(tti_menu_window(), TTI_MOVE, at.x + 30, at.y - 15, 0);
    CHECK(is_seen(one) && is_selected(recent));
    tti_pointer(tti_menu_window(), TTI_LEAVE, 0, 0, 0);
    at_row(TTI_MOVE, one);
    CHECK(is_selected(one) && (state(recent) & TTI_PRESSED));
    at_row(TTI_MOVE, older);
    settle();
    at_row(TTI_MOVE, two);
    settle();
    CHECK(is_selected(two) && is_drawn_completely());
    at_row(TTI_PRESS, two);
    at_row(TTI_RELEASE, two);
    CHECK(pressed() == two && tti_menu_window() < 0);

    /* Pressed on the title, drawn into the submenu and let go there. All is reported to the
     * window, as Wayland does it. */
    point(TTI_PRESS, file);
    settle();
    at_row(TTI_MOVE, recent);
    settle();
    at = middle_of(one);
    first = tti_menu_window_of(tti_item_find(one));
    at.x += tti_windows[first].placed_x + tti_windows[tti_menu_window()].placed_x;
    at.y += tti_windows[first].placed_y + tti_windows[tti_menu_window()].placed_y;
    tti_pointer(tti_window_find(window), TTI_MOVE, at.x, at.y, 0);
    CHECK(is_selected(one));
    tti_pointer(tti_window_find(window), TTI_RELEASE, at.x, at.y, 0);
    CHECK(pressed() == one && tti_menu_window() < 0);

    /* With a finger, which presses at once and is nowhere in between. */
    point(TTI_PRESS, file);
    point(TTI_RELEASE, file);
    settle();
    at_row(TTI_PRESS, recent);
    at_row(TTI_RELEASE, recent);
    settle();
    CHECK(is_seen(one) && is_drawn_completely());
    at_row(TTI_PRESS, older);
    at_row(TTI_RELEASE, older);
    settle();
    CHECK(is_seen(two) && pressed() == 0);
    at_row(TTI_PRESS, two);
    at_row(TTI_RELEASE, two);
    CHECK(pressed() == two && tti_menu_window() < 0);

    /* It grows while it is open, gets disabled, and one that is empty does not open. */
    key(window, TT_KEY_F1 + 9, 0);
    key(window, TT_KEY_DOWN, 0);
    key(window, TT_KEY_RIGHT, 0);
    settle();
    CHECK(tt_menu_item(recent, "A file with a longer name.txt") > 0);
    settle();
    CHECK(is_seen(one) && is_selected(one) && is_drawn_completely());
    CHECK(tt_menu_item(file, "A longer text in the menu itself") > 0);
    settle();
    CHECK(is_seen(open) && is_drawn_completely());
    CHECK(tt_set_enabled(recent, 0) == 0);
    settle();
    CHECK(!is_seen(one));
    key(window, '2', TT_CTRL); /* like everything in it */
    CHECK(pressed() == 0 && tt_set_enabled(recent, 1) == 0);
    tti_menu_close();
    key(window, TT_KEY_F1 + 9, 0);
    for (int i = 0; i < 3; i++)
        key(window, TT_KEY_DOWN, 0);
    CHECK(is_selected(empty));
    key(window, TT_KEY_ENTER, 0);
    settle();
    CHECK(is_selected(empty) && pressed() == 0);
    tti_menu_close();

    /* In a context menu, and a click beside all of them closes all. */
    right(400, 300);
    at_row(TTI_MOVE, under);
    settle();
    CHECK(is_seen(about) && is_drawn_completely());
    tti_pointer(tti_window_find(window), TTI_PRESS, 20, 400, 0);
    CHECK(tti_menu_window() < 0 && pressed() == 0);
}

static void check_careful_menu(void)
{
    int list = tt_list(window);
    int remove = tt_menu_item(tt_context_menu(list), "Remove");
    tti_rect row;

    for (int i = 0; i < 500; i++)
        tt_add(list, "Row");
    tt_set_careful(list, 1);
    tt_set_value(list, 1);
    settle();
    /* The user points at the row that is meant, so it is chosen. */
    row = tti_rows_rect(it(list), 4);
    last(0);
    tti_right(place_of(window), row.x + 20, row.y + 5, 0);
    CHECK(tti_menu_window() >= 0 && value(list) == 4 && last(TT_EVENT_CHANGE) == list);
    settle();
    choose(remove);
    CHECK(pressed() == remove && tti_menu_window() < 0);
    CHECK(tt_set_focus(list) == 0);
    key(window, TT_KEY_DOWN, 0);
    key(window, TT_KEY_DOWN, 0);
    CHECK(value(list) == 4);
    key(window, TT_KEY_MENU, 0);
    CHECK(tti_menu_window() >= 0 && value(list) == 6);
    tti_menu_close();
    /* That row can be far away. It is shown first, and the menu at it. */
    tti_input_scroll_to(tti_item_find(list), 5000);
    settle();
    key(window, TT_KEY_MENU, 0);
    settle();
    row = tti_rows_rect(it(list), 6);
    CHECK(tti_menu_window() >= 0 && row.y >= it(list)->rect.y);
    CHECK(tti_windows[tti_menu_window()].placed_y == row.y + row.height);
    tti_menu_close();

    /* Several rows, and careful: the arrows choose nothing, Enter only this one, Space one
     * more, and with Shift all between. */
    tt_set_multiple(list, 1);
    tt_set_value(list, 1);
    key(window, TT_KEY_DOWN, 0);
    CHECK(value(list) == 1 && tt_selected(list, 2) == 0);
    key(window, ' ', 0);
    CHECK(tt_selected(list, 1) == 1 && tt_selected(list, 2) == 1);
    key(window, TT_KEY_DOWN, 0);
    key(window, TT_KEY_ENTER, 0);
    CHECK(tt_selected(list, 1) == 0 && tt_selected(list, 2) == 0 && tt_selected(list, 3) == 1);
    key(window, TT_KEY_DOWN, TT_SHIFT);
    CHECK(tt_selected(list, 3) == 1 && tt_selected(list, 4) == 1);
    /* Also one of those that are chosen already. The next Enter opens it. */
    last(0);
    key(window, TT_KEY_ENTER, 0);
    CHECK(tt_selected(list, 3) == 0 && tt_selected(list, 4) == 1 && value(list) == 4);
    CHECK(last(TT_EVENT_ACTIVATE) == 0);
    key(window, TT_KEY_ENTER, 0);
    CHECK(last(TT_EVENT_ACTIVATE) == list && value(list) == 4);
}

/* The keys of a menu that belongs to something nobody can see now. */
static void check_unreachable(void)
{
    int pages = tt_pages(window);
    int one = tt_page(pages, "One");
    int two = tt_page(pages, "Two");
    int list = tt_list(two);
    int remove = tt_menu_item(tt_context_menu(list), "Remove");
    int grid = tt_grid(one, 2);
    int side = tt_panel(grid, "Side");
    int button = tt_button(side, "Button");
    int rest = tt_button(grid, "Rest");

    tt_set_key(remove, TT_KEY_DELETE, 0);
    tt_set_key(button, 'h', 0);
    settle();
    last(0);
    key(window, TT_KEY_DELETE, 0);
    CHECK(pressed() == 0);
    key(window, 'h', 0);
    CHECK(pressed() == button);
    tt_set_size(side, 300, 0);
    tt_set_size(rest, 300, 0);
    tt_set_optional(side, 1);
    settle();
    resize_to(window, 400, 300);
    CHECK(tti_windows[place_of(window)].is_narrow);
    key(window, 'h', 0);
    CHECK(pressed() == 0);
    tt_set_value(pages, 1);
    key(window, TT_KEY_DELETE, 0);
    CHECK(pressed() == remove);
}

static void check_help(void)
{
    int panel = tt_panel(window, "Panel");
    int first = tt_button(panel, "First");
    int second = tt_button(panel, "Second");
    int menu = tt_menu(window, "File");
    int entry = tt_menu_item(menu, "Save");
    int height;
    tti_rect at;

    settle();
    height = it(panel)->rect.height;
    CHECK(strcmp(help(), "") == 0);
    CHECK(tt_set_help(first, "The first one") == 0 && tt_set_help(panel, "This panel") == 0);
    settle();
    CHECK(it(panel)->rect.height == height - TTI_HELP_HEIGHT - TTI_BORDER);
    CHECK(tt_set_help(window, "Nothing\nmoves") == 0 && tt_set_help(entry, "Writes the file") == 0);
    CHECK(tt_set_help(first, NULL) == TT_ERROR_VALUE && tt_set_help(7, "x") == TT_ERROR_HANDLE);
    settle();
    CHECK(strcmp(help(), "Nothing?moves") == 0 && is_drawn_completely());
    point(TTI_MOVE, first);
    CHECK(strcmp(help(), "The first one") == 0);
    settle();
    CHECK(is_drawn_completely());
    /* It has none itself. */
    at = middle_of(second);
    tti_pointer(tti_window_find(window), TTI_MOVE, at.x, at.y, 0);
    CHECK(strcmp(help(), "This panel") == 0);
    /* What is done last counts. */
    CHECK(tt_set_focus(first) == 0 && strcmp(help(), "The first one") == 0);
    tti_pointer(tti_window_find(window), TTI_MOVE, at.x, at.y, 0);
    CHECK(strcmp(help(), "This panel") == 0);
    tti_pointer(tti_window_find(window), TTI_LEAVE, 0, 0, 0);
    CHECK(strcmp(help(), "The first one") == 0);
    key(window, TT_KEY_F1 + 9, 0);
    CHECK(strcmp(help(), "Writes the file") == 0);
    settle();
    CHECK(is_drawn_completely());
    key(window, TT_KEY_ESCAPE, 0);
    CHECK(strcmp(help(), "The first one") == 0);
    settle();
    CHECK(is_drawn_completely());
    /* What is hidden is not explained any more, although the pointer has not moved. */
    at = middle_of(second);
    tti_pointer(tti_window_find(window), TTI_MOVE, at.x, at.y, 0);
    CHECK(strcmp(help(), "This panel") == 0 && tt_set_shown(second, 0) == 0);
    CHECK(strcmp(help(), "The first one") == 0);
    /* The line is there already, but nothing was ever said in it. */
    CHECK(tt_set_status(window, "", "") == 0 && strcmp(help(), "The first one") == 0);
    settle();
    CHECK(is_drawn_completely());
}

/* What the program says all the time shares the line with the explanations. */
static void check_status(void)
{
    int panel = tt_panel(window, "Panel");
    int first = tt_button(panel, "First");
    tti_window *w = &tti_windows[tti_window_find(window)];
    int height;
    int width;

    settle();
    height = it(panel)->rect.height;
    CHECK(tt_set_status(first, "", "") == TT_ERROR_HANDLE);
    CHECK(tt_set_status(window, NULL, "") == TT_ERROR_VALUE);
    CHECK(tt_set_status(window, "", NULL) == TT_ERROR_VALUE && !w->has_bottom_line);
    CHECK(tt_set_status(window, "Line 1,\ncolumn 1", "") == 0);
    CHECK(strcmp(w->status, "Line 1,?column 1") == 0);
    settle();
    CHECK(it(panel)->rect.height == height - TTI_HELP_HEIGHT - TTI_BORDER);
    CHECK(is_drawn_completely());
    CHECK(tt_set_status(window, "Line 1, column 2", "Invalid Unicode, use Save As") == 0);
    CHECK(!w->arrange); /* only the line is drawn again */
    settle();
    CHECK(is_drawn_completely());
    CHECK(tt_set_help(first, "The first one") == 0 && tt_set_focus(first) == 0);
    settle();
    CHECK(strcmp(help(), "The first one") == 0 && is_drawn_completely());
    CHECK(tt_set_status(window, "", "") == 0);
    settle();
    CHECK(is_drawn_completely());

    CHECK(tt_window_size(window, &width, &height) == 0 && width == w->width && height == w->height);
    CHECK(tt_window_size(window, NULL, &height) == TT_ERROR_VALUE);
    CHECK(tt_window_size(first, &width, &height) == TT_ERROR_HANDLE);
}

/* The size that a window has is the one with which it opens again. */
static void check_same_size(void)
{
    int width;
    int height;
    int new_width;
    int new_height;
    int second = tt_window("Second", TT_COLOURS_2);

    CHECK(tt_window_size(second, &width, &height) == 0 && width == 0 && height == 0);
    CHECK(tt_set_size(second, 457, 333) == 0 && tt_show(second) == 0);
    settle();
    CHECK(tt_window_size(second, &width, &height) == 0 && width > 0 && height > 0);
    CHECK(tt_close(second) == 0);
    second = tt_window("Second", TT_COLOURS_2);
    CHECK(tt_set_size(second, width, height) == 0 && tt_show(second) == 0);
    settle();
    CHECK(tt_window_size(second, &new_width, &new_height) == 0);
    CHECK(new_width == width && new_height == height);
    /* A program that ends before the new size is drawn remembers it too. */
    tti_window_resized(tti_window_find(second), 601, 399, 2);
    CHECK(tt_window_size(second, &width, &height) == 0 && width == 301 && height == 200);
    CHECK(tt_close(second) == 0);
}

/* The list of places in a file chooser is one. */
static void check_careful(void)
{
    int list = tt_list(window);
    tti_rect row;

    tt_add(list, "Places");
    tt_add(list, "Home");
    tt_add(list, "Desktop");
    tt_add(list, "Mounted");
    tt_add(list, "/");
    CHECK(tt_set_entry_heading(list, 0, 1) == 0 && tt_set_entry_heading(list, 3, 1) == 0);
    CHECK(tt_set_entry_enabled(list, 0, 1) == TT_ERROR_VALUE);
    CHECK(tt_set_entry_heading(list, 5, 1) == TT_ERROR_VALUE);
    CHECK(tt_set_careful(list, 1) == 0 && tt_set_careful(window, 1) == TT_ERROR_HANDLE);
    CHECK(tt_set_value(list, 1) == 0 && tt_set_focus(list) == 0);
    settle();
    CHECK(is_drawn_completely());
    row = tti_rows_rect(it(list), 3);
    tti_pointer(tti_window_find(window), TTI_PRESS, row.x + 9, row.y + 5, 0);
    CHECK(value(list) == 1);
    /* The arrows pass over the heading and choose nothing. */
    key(window, TT_KEY_DOWN, 0);
    key(window, TT_KEY_DOWN, 0);
    CHECK(it(list)->cursor == 4 && value(list) == 1 && last(TT_EVENT_CHANGE) == 0);
    settle();
    CHECK(is_drawn_completely());
    key(window, TT_KEY_ENTER, 0);
    CHECK(value(list) == 4 && last(TT_EVENT_CHANGE) == list);
    key(window, TT_KEY_ENTER, 0);
    CHECK(last(TT_EVENT_ACTIVATE) == list);
    key(window, 'd', 0);
    CHECK(it(list)->cursor == 2 && value(list) == 4);
    /* A click does. */
    row = tti_rows_rect(it(list), 1);
    tti_pointer(tti_window_find(window), TTI_PRESS, row.x + 9, row.y + 5, 0);
    CHECK(value(list) == 1 && last(TT_EVENT_CHANGE) == list);
    /* Back at the first row, its heading is seen again, too. */
    for (int i = 0; i < 40; i++)
        tt_add(list, "more");
    settle();
    key(window, TT_KEY_END, 0);
    CHECK(it(list)->offset > 0);
    key(window, TT_KEY_HOME, 0);
    CHECK(it(list)->cursor == 1 && it(list)->offset == 0);
}

static void check_optional(void)
{
    int grid = tt_grid(window, 3);
    int side = tt_panel(grid, "Side");
    int inside = tt_button(side, "In the panel");
    int middle = tt_button(grid, "Middle");
    int last_one = tt_button(grid, "Last");
    int below = tt_button(grid, "Below");
    int place = tti_window_find(window);
    int wide;

    tt_span(below, 3, 1);
    tt_set_size(side, 200, 0);
    tt_weight(middle, 1, 1);
    CHECK(tt_set_optional(side, 1) == 0 && tt_set_optional(window, 1) == TT_ERROR_HANDLE);
    CHECK(tt_set_optional(inside, 1) == TT_ERROR_HANDLE);
    settle();
    CHECK(it(middle)->rect.x == it(side)->rect.x + it(side)->rect.width + TTI_GAP);
    wide = tti_windows[place].width;
    CHECK(tti_windows[place].least_width < 400 && !tti_windows[place].is_narrow);
    CHECK(tt_set_focus(inside) == 0);

    /* No gap is left where it was, and nobody can reach what is in it. */
    resize_to(window, 330, 420);
    CHECK(tti_windows[place].is_narrow && it(middle)->rect.x == TTI_MARGIN);
    CHECK(it(last_one)->rect.x + it(last_one)->rect.width == 330 - TTI_MARGIN);
    CHECK(it(below)->rect.y > it(middle)->rect.y && it(below)->rect.width == 330 - 2 * TTI_MARGIN);
    tt_span(below, 1, 1); /* now something else is in that column */
    settle();
    CHECK(it(middle)->rect.x == TTI_MARGIN + it(below)->rect.width + TTI_GAP);
    CHECK(tt_set_focus(inside) == TT_ERROR_VALUE && is_drawn_completely());
    key(window, ' ', 0);
    CHECK(pressed() == 0);
    for (int i = 0; i < 5; i++) {
        key(window, TT_KEY_TAB, 0);
        CHECK(!has_frame(inside));
    }
    resize_to(window, wide, 420);
    CHECK(!tti_windows[place].is_narrow && it(side)->rect.width == 200 && is_drawn_completely());
}

/* A window opens so large that the optional items have all the room that they need. */
static void check_optional_height(void)
{
    int own = tt_window("Own size", 2);
    int grid = tt_grid(own, 2);
    int high = tt_button(grid, "High");
    int side = tt_panel(grid, "Side");
    int under = tt_panel(grid, "Under");
    int log = tt_log(under, 10);
    int place = tti_window_find(own);

    tt_span(high, 1, 2);
    tt_button(side, "In the panel");
    tt_set_size(log, 300, 90);
    CHECK(tt_set_optional(under, 1) == 0 && tt_show(own) == 0);
    /* But a small screen can give it less from the start. */
    CHECK(tti_windows[place].least_height < 150 && tti_windows[place].first_height > 150);
    settle();
    CHECK(!tti_windows[place].is_narrow && it(log)->rect.height >= 90);
    CHECK(it(side)->rect.height >= it(side)->need_height);
    /* Without it, less is enough. */
    resize_to(own, 250, 100);
    CHECK(tti_windows[place].is_narrow && tti_windows[place].least_height < 150);
    CHECK(is_drawn_completely() && tt_close(own) == 0);
}

/* The window shows this button as it would be painted with these. */
static int is_shown_with(int button, const char *text, int symbol, int is_after)
{
    const tti_picture *shown = &tti_windows[tti_window_find(window)].picture;
    tti_rect rect = it(button)->rect;
    tti_rect pixels = tti_picture_pixels(shown, rect);
    tti_picture painted = {0};
    int is_same = 1;

    if (tti_picture_resize(&painted, shown->width, shown->height, shown->scale) != 0)
        exit(2);
    tti_paint_symbol_button(&painted, rect, it(button)->font, text, symbol, is_after, 0);
    for (int y = pixels.y; y < pixels.y + pixels.height; y++)
        for (int x = pixels.x; x < pixels.x + pixels.width; x++) {
            int at = y * shown->stride + x / 8;
            is_same &= ((shown->bits[at] ^ painted.bits[at]) >> x % 8 & 1) == 0;
        }
    tti_picture_free(&painted);
    return is_same;
}

/* A button with a symbol loses its text before the window has to be wider. */
static void check_symbols(void)
{
    int grid = tt_grid(window, 4);
    int previous = tt_button(grid, "Previous");
    int next = tt_button(grid, "Next");
    int full = tt_button(grid, "Fullscreen");
    int plain = tt_button(grid, "Delete");
    int place = tti_window_find(window);
    int least;

    tt_weight(plain, 1, 0);
    settle();
    least = tti_windows[place].least_width;
    CHECK(tt_set_symbol(previous, TT_SYMBOL_PREVIOUS, TT_SYMBOL_BEFORE) == 0);
    CHECK(tt_set_symbol(next, TT_SYMBOL_NEXT, TT_SYMBOL_AFTER) == 0);
    CHECK(tt_set_symbol(full, TT_SYMBOL_FULLSCREEN, TT_SYMBOL_ALONE) == 0);
    CHECK(tt_set_symbol(grid, TT_SYMBOL_NEXT, TT_SYMBOL_AFTER) == TT_ERROR_HANDLE);
    CHECK(tt_set_symbol(next, TT_SYMBOL_FULLSCREEN + 1, TT_SYMBOL_AFTER) == TT_ERROR_VALUE);
    CHECK(tt_set_symbol(next, -1, TT_SYMBOL_AFTER) == TT_ERROR_VALUE);
    CHECK(tt_set_symbol(next, TT_SYMBOL_NEXT, TT_SYMBOL_ALONE + 1) == TT_ERROR_VALUE);
    CHECK(tt_set_symbol(next, TT_SYMBOL_NEXT, -1) == TT_ERROR_VALUE);
    CHECK(tt_set_focus(plain) == 0); /* the others have no frame around them */
    settle();
    resize_to(window, 500, 200);
    CHECK(!tti_windows[place].is_narrow && is_drawn_completely());
    CHECK(it(previous)->rect.width == 8 * 8 + 8 + TTI_SYMBOL_GAP + 2 * TTI_BUTTON_PADDING);
    CHECK(it(next)->rect.width == 4 * 8 + 8 + TTI_SYMBOL_GAP + 2 * TTI_BUTTON_PADDING);
    CHECK(it(full)->rect.width == TTI_BUTTON_HEIGHT);
    CHECK(is_shown_with(previous, "Previous", TT_SYMBOL_PREVIOUS, 0));
    CHECK(is_shown_with(next, "Next", TT_SYMBOL_NEXT, 1));
    CHECK(is_shown_with(full, "", TT_SYMBOL_FULLSCREEN, 0));

    /* Nothing to read leaves no gap beside the symbol. */
    CHECK(tt_set_text(next, "") == 0);
    settle();
    CHECK(it(next)->rect.width == TTI_BUTTON_HEIGHT);
    CHECK(tt_set_text(next, "Next") == 0);
    settle();

    /* Only symbols, and they still can be pressed. */
    CHECK(tti_windows[place].least_width < least);
    resize_to(window, tti_windows[place].least_width, 200);
    CHECK(tti_windows[place].is_narrow && is_drawn_completely());
    CHECK(it(previous)->rect.width == TTI_BUTTON_HEIGHT);
    CHECK(it(next)->rect.width == TTI_BUTTON_HEIGHT);
    CHECK(is_shown_with(previous, "", TT_SYMBOL_PREVIOUS, 0));
    CHECK(is_shown_with(next, "", TT_SYMBOL_NEXT, 0));
    CHECK(it(plain)->rect.width >= 6 * 8 + 2 * TTI_BUTTON_PADDING);
    point(TTI_PRESS, next);
    point(TTI_RELEASE, next);
    CHECK(pressed() == next);

    /* Without a symbol, the text is there always. */
    CHECK(tt_set_symbol(previous, TT_SYMBOL_NONE, 0) == 0);
    settle();
    CHECK(it(previous)->rect.width == 8 * 8 + 2 * TTI_BUTTON_PADDING && is_drawn_completely());
    resize_to(window, 500, 200);
    CHECK(!tti_windows[place].is_narrow && is_drawn_completely());
}

/* What the program hides takes no room, and nobody reaches it. */
static void check_shown(void)
{
    int grid = tt_grid(window, 3);
    int side = tt_panel(grid, "Side");
    int inside = tt_button(side, "In the panel");
    int choice = tt_dropdown(side);
    int middle = tt_button(grid, "Middle");
    int last_one = tt_button(grid, "Last");
    int below = tt_label(window, "Below");
    int pages = tt_pages(window);
    int page = tt_page(pages, "Page");
    int menu = tt_context_menu(inside);
    const tti_window *w = &tti_windows[tti_window_find(window)];
    tti_rect before[2];

    tt_weight(middle, 1, 0);
    tt_menu_item(menu, "Entry");
    CHECK(tt_add(choice, "One") == 0 && tt_set_key(inside, 'k', TT_CTRL) == 0);
    CHECK(tt_set_shown(window, 0) == TT_ERROR_HANDLE && tt_set_shown(page, 0) == TT_ERROR_HANDLE);
    CHECK(tt_set_shown(menu, 0) == TT_ERROR_HANDLE && tt_set_shown(0, 0) == TT_ERROR_HANDLE);
    settle();
    before[0] = it(middle)->rect;
    before[1] = it(below)->rect;
    CHECK(before[0].x > TTI_MARGIN);

    /* The user can be holding it, or can have opened its menu. */
    CHECK(tt_set_focus(inside) == 0);
    point(TTI_PRESS, inside);
    CHECK(state(inside) & TTI_PRESSED);
    CHECK(tt_set_shown(side, 0) == 0 && w->focus < 0 && !(state(inside) & TTI_PRESSED));
    settle();
    point(TTI_RELEASE, inside);
    CHECK(pressed() == 0);
    CHECK(it(middle)->rect.x == TTI_MARGIN && it(inside)->view.width == 0);
    CHECK(it(last_one)->rect.x > it(middle)->rect.x && is_drawn_completely());
    key(window, 'k', TT_CTRL);
    CHECK(pressed() == 0 && tt_set_focus(inside) == TT_ERROR_VALUE);
    for (int i = 0; i < 5; i++) {
        key(window, TT_KEY_TAB, 0);
        CHECK(!has_frame(inside) && !has_frame(choice));
    }

    CHECK(tt_set_shown(side, 1) == 0);
    settle();
    CHECK(memcmp(&before[0], &it(middle)->rect, sizeof before[0]) == 0 && is_drawn_completely());
    key(window, 'k', TT_CTRL);
    CHECK(pressed() == inside);
    /* Held with a key, too. */
    CHECK(tt_set_focus(inside) == 0);
    tti_key(place_of(window), 1, 50, ' ', 0, " ", 0);
    CHECK((state(inside) & TTI_PRESSED) && tt_set_shown(side, 0) == 0);
    CHECK(!(state(inside) & TTI_PRESSED));
    tti_key(place_of(window), 0, 50, ' ', 0, "", 0);
    CHECK(tt_set_shown(side, 1) == 0);
    settle();
    pressed();
    right(middle_of(inside).x, middle_of(inside).y);
    CHECK(tti_menu_window() >= 0 && tt_set_shown(side, 0) == 0 && tti_menu_window() < 0);
    CHECK(tt_set_shown(side, 1) == 0);
    settle();
    point(TTI_PRESS, choice);
    CHECK(tti_menu_window() >= 0 && tt_set_shown(choice, 0) == 0 && tti_menu_window() < 0);
    settle();

    /* All that is in a row, or all of a grid: then not even the gap stays. */
    CHECK(tt_set_shown(grid, 0) == 0);
    settle();
    CHECK(it(below)->rect.y == TTI_MARGIN && is_drawn_completely());
    CHECK(tt_set_shown(grid, 1) == 0 && tt_set_shown(side, 0) == 0);
    CHECK(tt_set_shown(middle, 0) == 0 && tt_set_shown(last_one, 0) == 0);
    settle();
    CHECK(it(grid)->need_width == 0 && it(grid)->need_height == 0 && is_drawn_completely());
    CHECK(tt_set_shown(side, 1) == 0 && tt_set_shown(choice, 1) == 0);
    CHECK(tt_set_shown(middle, 1) == 0 && tt_set_shown(last_one, 1) == 0);
    settle();
    CHECK(memcmp(&before[1], &it(below)->rect, sizeof before[1]) == 0 && is_drawn_completely());
}

/* Where all cells have the same size, the others keep theirs. And an item behind an option
 * can go without the option. */
static void check_shown_even(void)
{
    int grid = tt_grid(window, 2);
    int left = tt_button(grid, "Left");
    int second = tt_button(grid, "Right");
    int options = tt_options(window, 1);
    int field = tt_field(window, "");
    tti_rect before;

    CHECK(tt_add(options, "Usual") == 0 && tt_add(options, "Own") == 1);
    CHECK(tt_set_entry_item(options, 1, field) == 0);
    settle();
    before = it(second)->rect;
    CHECK(it(field)->view.width > 0);
    CHECK(tt_set_shown(left, 0) == 0 && tt_set_shown(field, 0) == 0);
    settle();
    CHECK(memcmp(&before, &it(second)->rect, sizeof before) == 0);
    CHECK(it(left)->view.width == 0 && it(field)->view.width == 0 && it(options)->view.width > 0);
    CHECK(tt_set_focus(field) == TT_ERROR_VALUE && is_drawn_completely());
    CHECK(tt_set_shown(field, 1) == 0 && tt_set_shown(options, 0) == 0);
    settle();
    CHECK(it(field)->view.width == 0 && tt_set_focus(field) == TT_ERROR_VALUE);
}

/* A hidden part changes nothing for the others: not their room, not their frames, not what the
 * keys do. */
static void check_shown_others(void)
{
    int top = tt_grid(window, 2);
    int high = tt_button(top, "High");
    int panel = tt_panel(window, "");
    int log = tt_log(panel, 10);
    int beside = tt_button(panel, "Beside");
    int area = tt_scroll(window, "");

    for (int i = 0; i < 40; i++)
        tt_label(area, "A row");
    CHECK(tt_weight(high, 1, 1) == 0);
    settle();
    resize_to(window, 700, 700); /* more than they need */
    CHECK(it(top)->rect.height > it(high)->need_height && tti_layout_frame(it(log)) > 0);
    CHECK(!tti_layout_on_ground(tti_item_find(window)));
    CHECK(tt_set_shown(high, 0) == 0 && tt_set_shown(beside, 0) == 0);
    settle();
    CHECK(it(top)->rect.height == 0 && tti_layout_frame(it(log)) == 0 && is_drawn_completely());
    CHECK(tti_layout_on_ground(tti_item_find(window))); /* only framed parts are left */

    key(window, TT_KEY_PAGE_DOWN, 0);
    CHECK(it(area)->has_bar && it(area)->offset > 0);
    key(window, TT_KEY_PAGE_UP, 0);
    CHECK(it(area)->offset == 0 && tt_set_shown(area, 0) == 0);
    key(window, TT_KEY_PAGE_DOWN, 0); /* before there is a new layout */
    CHECK(it(area)->offset == 0);
    settle();
}

/* While a place for a picture is hidden, the program hears of no size and is told the last one, so
 * that it can change the picture. What is hidden on it needs no room. */
static void check_shown_picture(void)
{
    int picture = tt_picture(window);
    int wide = tt_button(picture, "A button that is wider than the picture has to be");
    const tti_window *w = &tti_windows[tti_window_find(window)];
    int width = -1, height = -1, width_then, height_then;

    CHECK(tt_set_shown(picture, 0) == 0);
    settle();
    CHECK(tt_picture_size(picture, &width, &height) == 0 && width == 0 && height == 0);
    CHECK(tt_set_shown(picture, 1) == 0 && last(TT_EVENT_SIZE) == picture);
    CHECK(it(picture)->need_width > it(wide)->need_width && it(wide)->need_width > 200);
    CHECK(tt_set_shown(wide, 0) == 0);
    settle();
    CHECK(it(picture)->need_width < 200);
    last(TT_EVENT_SIZE);
    CHECK(tt_picture_size(picture, &width, &height) == 0 && width > w->width / 2 && height > 0);
    CHECK(tt_set_shown(picture, 0) == 0 && last(TT_EVENT_SIZE) == 0);
    CHECK(is_drawn_completely());
    CHECK(tt_picture_size(picture, &width_then, &height_then) == 0);
    CHECK(width_then == width && height_then == height);
    CHECK(tt_set_shown(picture, 1) == 0 && last(TT_EVENT_SIZE) == 0);
    CHECK(tt_picture_size(picture, &width_then, &height_then) == 0);
    CHECK(width_then == width && height_then == height);
    CHECK(it(picture)->rect.width > w->width / 2);
}

/* A server alone has no fullscreen. Then we say what a desktop would. */
static void fill_screen(int on)
{
    int result = tt_set_fullscreen(window, on);

    if (getenv("TEST_WAYLAND") == NULL) {
        CHECK(result == (on ? TT_ERROR_NOT_SUPPORTED : 0));
        tti_window_fullscreen(tti_window_find(window), on);
    } else {
        CHECK(result == 0);
    }
    do
        CHECK(tt_wait(&event, 5000) > 0);
    while (event.type != TT_EVENT_FULLSCREEN && check_failures == 0);
    CHECK(event.window == window && event.value == on && tt_fullscreen(window) == on);
    settle();
}

/* A picture that is all there is to be seen has no frame and no margin, but only in fullscreen. */
static void check_fullscreen(void)
{
    int line = tt_label(window, "A line");
    int picture = tt_picture(tt_grid(window, 1));
    int dialog = tt_dialog(window, "Small");
    const tti_window *w = &tti_windows[tti_window_find(window)];

    CHECK(tt_set_fullscreen(dialog, 1) == TT_ERROR_HANDLE && tt_close(dialog) == 0);
    CHECK(tt_set_fullscreen(line, 1) == TT_ERROR_HANDLE && tt_fullscreen(line) == TT_ERROR_HANDLE);
    CHECK(tt_fullscreen(window) == 0 && tt_set_shown(line, 0) == 0);
    settle();
    CHECK(it(picture)->rect.x == TTI_MARGIN && tti_layout_frame(it(picture)) > 0);

    fill_screen(1);
    CHECK(it(picture)->rect.x == 0 && it(picture)->rect.y == 0);
    CHECK(it(picture)->rect.width == w->width && it(picture)->rect.height == w->height);
    CHECK(tti_layout_frame(it(picture)) == 0 && is_drawn_completely());
    CHECK(tt_set_shown(line, 1) == 0);
    settle();
    CHECK(it(picture)->rect.x == TTI_MARGIN && tti_layout_frame(it(picture)) > 0);
    CHECK(tt_set_shown(line, 0) == 0);
    fill_screen(0);
    CHECK(it(picture)->rect.x == TTI_MARGIN && is_drawn_completely());
}

/* Menus and the line at the bottom stay, so there is more to be seen than the picture. */
static void check_not_alone(void)
{
    int picture = tt_picture(window);

    fill_screen(1);
    CHECK(it(picture)->rect.x == TTI_MARGIN && tti_layout_frame(it(picture)) > 0);
    fill_screen(0);
}

static void check_fullscreen_menus(void)
{
    tt_menu_item(tt_menu(window, "File"), "Quit");
    check_not_alone();
}

static void check_fullscreen_status(void)
{
    CHECK(tt_set_status(window, "Ready", "") == 0);
    check_not_alone();
}

/* The close box goes away while the user holds it: then letting go closes nothing. */
static void check_close_box_gone(void)
{
    int place = tti_window_find(window);
    const tti_window *w = &tti_windows[place];
    int had_title = w->has_no_title;
    tti_rect box;

    tt_picture(window);
    tti_window_own_title(place, 1);
    settle();
    box = tti_title_close_box(tti_input_title_bar(w));
    tti_pointer(place, TTI_PRESS, box.x + 3, box.y + 3, 0);
    CHECK(tti_input_close_state(w) != 0);
    fill_screen(1);
    tti_pointer(place, TTI_RELEASE, box.x + 3, box.y + 3, 0);
    while (tt_wait(&event, 0) > 0)
        CHECK(event.type != TT_EVENT_CLOSE);
    fill_screen(0);
    tti_window_own_title(place, had_title);
}

static void with_window(void (*check)(void))
{
    window = tt_window("Asking", TT_COLOURS_2);
    CHECK(window > 0 && tt_set_size(window, 700, 420) == 0 && tt_show(window) == 0);
    settle();
    check();
    settle();
    CHECK(tt_close(window) == 0);
}

int main(void)
{
    CHECK(tt_init(TT_API_1) == 0);
    with_window(check_ticks);
    with_window(check_context);
    with_window(check_submenus);
    with_window(check_careful_menu);
    with_window(check_unreachable);
    with_window(check_help);
    with_window(check_status);
    with_window(check_same_size);
    with_window(check_careful);
    with_window(check_optional);
    with_window(check_optional_height);
    with_window(check_symbols);
    with_window(check_shown);
    with_window(check_shown_even);
    with_window(check_shown_others);
    with_window(check_shown_picture);
    with_window(check_fullscreen);
    with_window(check_fullscreen_menus);
    with_window(check_fullscreen_status);
    with_window(check_close_box_gone);
    tt_quit();
    return check_failures != 0;
}
