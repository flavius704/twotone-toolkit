/* Each part gets exactly the width that it asks for. Then its whole text has to be there:
 * otherwise it was measured in another way than it is drawn. All texts here are solid
 * blocks, so a text that is complete is one line of ink of a known length. */
#include "tabs.h"
#include "menu.h"
#include "rows.h"
#include "user.h"

#include <stdio.h>

#define BLOCK "\xE2\x96\x88"
#define TEXT BLOCK BLOCK BLOCK BLOCK BLOCK BLOCK BLOCK BLOCK BLOCK BLOCK
enum { LETTERS = 10 };

static int is_ink(const tti_picture *picture, int x, int y)
{
    return picture->bits[y * picture->stride + x / 8] >> (x % 8) & 1;
}

/* Is there a line of ink of exactly this length, and nothing longer, in this part? */
static int is_whole(const char *what, int window, tti_rect rect, int length)
{
    const tti_picture *picture = &tti_windows[window].picture;
    int y = rect.y + rect.height / 2;
    int longest = 0;
    int run = 0;

    for (int x = rect.x; x < rect.x + rect.width; x++) {
        run = is_ink(picture, x, y) ? run + 1 : 0;
        longest = run > longest ? run : longest;
    }
    if (longest != length)
        fprintf(stderr, "%s: %d of %d are seen\n", what, longest, length);
    return longest == length;
}

static int is_item_whole(const char *what, int item, const tti_font *font)
{
    const tti_item *it = &tti_items[tti_item_find(item)];

    return is_whole(what, it->window, it->rect, LETTERS * font->width);
}

/* Alone in its row, and not wider than it wants to be. */
static int lonely(int window)
{
    int grid = tt_grid(window, 2);

    CHECK(tt_weight(tt_label(grid, ""), 1, 0) == 0);
    return grid;
}

static int narrow(int item)
{
    CHECK(tt_weight(item, 0, 0) == 0);
    return item;
}

static void check_items(int window)
{
    int button = narrow(tt_button(lonely(window), TEXT));
    int large = tt_button(lonely(window), TEXT);
    int label = narrow(tt_label(lonely(window), TEXT));
    int check = narrow(tt_check(lonely(window), TEXT));
    int options = tt_options(lonely(window), 1);
    int dropdown = tt_dropdown(lonely(window));
    int list = tt_list(lonely(window));
    int table = tt_table(lonely(window), 1);
    int panel = narrow(tt_panel(lonely(window), TEXT));
    int pages = tt_pages(lonely(window));
    int page = tt_page(pages, TEXT);
    const tti_item *it;
    tti_rect title;

    CHECK(tt_set_font(large, "", 32) == 0 && narrow(large) > 0);
    CHECK(tt_add(options, TEXT) == 0 && narrow(options) > 0);
    CHECK(tt_add(dropdown, TEXT) == 0 && tt_add(dropdown, TEXT) == 1);
    CHECK(tt_set_value(dropdown, 0) == 0 && narrow(dropdown) > 0);
    CHECK(tt_add(list, TEXT) == 0 && tt_add(list, TEXT) == 1 && narrow(list) > 0);
    CHECK(tt_set_column(table, 0, TEXT, TT_COLUMN_SORT_TEXT) == 0 && tt_sort(table, 0, 0) == 0);
    CHECK(tt_add(table, TEXT) == 0 && narrow(table) > 0 && narrow(pages) > 0);
    CHECK(tt_show(window) == 0);
    settle();
    CHECK(is_item_whole("button", button, &tti_font_normal));
    CHECK(is_item_whole("large button", large, &tti_font_large));
    CHECK(is_item_whole("label", label, &tti_font_normal));
    CHECK(is_item_whole("checkbox", check, &tti_font_normal));
    CHECK(is_item_whole("options", options, &tti_font_normal));
    CHECK(is_item_whole("drop-down list", dropdown, &tti_font_normal));
    it = &tti_items[tti_item_find(list)];
    CHECK(is_whole("list", place_of(window), tti_rows_rect(it, 1), 80));
    it = &tti_items[tti_item_find(table)];
    CHECK(is_whole("table", place_of(window), tti_rows_rect(it, 0), 80));
    CHECK(is_whole("heading", place_of(window), tti_rows_heading(it, 0), 80));
    title = tti_items[tti_item_find(panel)].rect;
    title.height = 28;
    CHECK(is_whole("panel", place_of(window), title, 80));
    CHECK(is_whole("tab", place_of(window), tti_tab_rect(tti_item_find(page)), 80));

    tti_menu_open(tti_item_find(dropdown), 0);
    settle();
    it = &tti_items[tti_item_find(dropdown)];
    CHECK(is_whole("open list", tti_menu_window(), tti_layout_row(it, 1), 80));
    tti_menu_close();
    tt_close(window);
}

static void check_menu(int window)
{
    int menu = tt_menu(window, TEXT);
    int entry = tt_menu_item(menu, TEXT);
    int help = tt_label(window, "");

    CHECK(tt_check(menu, "x") > 0 && tt_set_key(entry, TT_KEY_F1, TT_CTRL | TT_SHIFT) == 0);
    CHECK(tt_set_help(help, "x") == 0 && tt_show(window) == 0);
    settle();
    CHECK(is_item_whole("menu", menu, &tti_font_bold));
    tti_menu_open(tti_item_find(menu), 0);
    key(window, TT_KEY_DOWN, 0); /* the first one is black now */
    settle();
    CHECK(is_whole("menu entry", tti_menu_window(), tti_items[tti_item_find(entry)].rect, 80));
    tti_menu_close();
    tt_close(window);
}

int main(void)
{
    setenv("TT_SCALE", "1", 1);
    CHECK(tt_init(TT_API_1) == 0);
    check_items(tt_window("Widths", TT_COLOURS_2));
    check_menu(tt_window("Menu", TT_COLOURS_2));
    tt_quit();
    return CHECK_RESULT();
}
