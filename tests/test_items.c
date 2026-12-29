/* Items without a user: wrong calls, the layout, the focus and the keys. What
 * the pointer and the keyboard do is told to the library directly here;
 * drive_calculator.py does the same with real ones. */
#include "menu.h"
#include "random.h"
#include "user.h"

#ifdef TWOTONE_TRUETYPE
/* As many fonts as there is room for. None may go while a button uses it. */
static void check_many_fonts(void)
{
    enum { FONTS = 64 };
    int window = tt_window("Fonts", 2);
    int grid = tt_grid(window, 8);
    int buttons[FONTS + 1];
    char name[20];

    for (int i = 0; i <= FONTS; i++) {
        buttons[i] = tt_button(grid, "Ąg");
        snprintf(name, sizeof name, "No Font %d", i);
        CHECK(tt_set_font(buttons[i], name, 10 + i) == (i < FONTS ? 0 : TT_ERROR_FULL));
    }
    CHECK(tt_show(window) == 0);
    settle(); /* draws them all */
    for (int i = 0; i < FONTS; i++)
        CHECK(tti_items[tti_item_find(buttons[i])].font->height == 10 + i);
    CHECK(tt_set_font(buttons[0], "", 16) == 0);
    CHECK(tt_set_font(buttons[FONTS], name, 20) == 0); /* now there is room */
    settle();
    CHECK(tt_close(window) == 0);
}
#endif

/* A button grows with its font, and shrinks again. */
static void check_system_font(void)
{
    int window = tt_window("Font", 2);
    int button = tt_button(window, "Įrašyti");
    const tti_item *item = &tti_items[tti_item_find(button)];
    int width, height, small;

#ifndef TWOTONE_TRUETYPE
    CHECK(tt_set_font(button, "sans", 16) == TT_ERROR_NOT_SUPPORTED);
#else
    int error = tt_set_font(button, "sans", 100);
    CHECK(error == 0 || error == TT_ERROR_NOT_SUPPORTED); /* a system without fonts */
#endif
    tti_layout_need(tti_item_find(window), 0, 0, &width, &height);
    small = item->need_width;
#ifdef TWOTONE_TRUETYPE
    CHECK(error != 0 || (item->need_height > 100 && item->need_width > 200));
    CHECK(tt_set_font(button, "", 16) == 0);
    tti_layout_need(tti_item_find(window), 0, 0, &width, &height);
#endif
    CHECK(item->need_height == TTI_BUTTON_HEIGHT && item->need_width <= small);
    CHECK(tt_close(window) == 0);
#ifdef TWOTONE_TRUETYPE
    if (error == 0)
        check_many_fonts();
#endif
}

static void check_application_names(void)
{
    static const char *const wrong[] = {"", ".x", "-x", "a b", "a/b", "../x", "\xC4\x85", "a\n"};
    char text[102];

    for (int i = 0; i < 8; i++)
        CHECK(tt_set_application(wrong[i]) == TT_ERROR_VALUE);
    CHECK(tt_set_application(NULL) == TT_ERROR_VALUE);
    memset(text, 'a', sizeof text);
    text[101] = '\0';
    CHECK(tt_set_application(text) == TT_ERROR_VALUE);
    text[100] = '\0';
    CHECK(tt_set_application(text) == 0);
    CHECK(tt_set_application("org.example.Some_program-2") == 0);
}

static void check_wrong_calls(void)
{
    char *long_text = malloc(TTI_TEXT_MOST + 2);
    int window;
    int other;
    int grid;
    int button;
    int display;
    int menu;
    int entry;

    CHECK(tt_button(1, "x") == TT_ERROR_NOT_STARTED);
    CHECK(tt_grid(1, 1) == TT_ERROR_NOT_STARTED);
    CHECK(tt_about(1, "", "", "") == TT_ERROR_NOT_STARTED);
    CHECK(tt_set_application("x") == TT_ERROR_NOT_STARTED);
    CHECK(tt_init(TT_API_1) == 0);
    check_application_names();
    window = tt_window("Wrong", 2);
    other = tt_window("Other", 2);
    CHECK(tt_about(window, "", "", "") == TT_ERROR_VALUE); /* not shown yet */
    CHECK(tt_grid(window, 0) == TT_ERROR_VALUE);
    CHECK(tt_grid(window, 65) == TT_ERROR_VALUE);
    CHECK(tt_grid(window, -1) == TT_ERROR_VALUE);
    grid = tt_grid(window, 4);
    button = tt_button(grid, "Button");
    display = tt_display(window, "1");
    menu = tt_menu(window, "File");
    entry = tt_menu_item(menu, "Quit");
    CHECK(grid > 0 && button > 0 && display > 0 && menu > 0 && entry > 0);

    /* Every function with every wrong kind of parent or item. */
    for (int i = 0; i < 7; i++) {
        int wrong[] = {0, -1, 0x7FFFFFFF, -0x7FFFFFFF - 1, TT_ERROR_FULL, button + 65536, 12345};
        CHECK(tt_grid(wrong[i], 1) == TT_ERROR_HANDLE);
        CHECK(tt_button(wrong[i], "x") == TT_ERROR_HANDLE);
        CHECK(tt_display(wrong[i], "x") == TT_ERROR_HANDLE);
        CHECK(tt_menu(wrong[i], "x") == TT_ERROR_HANDLE);
        CHECK(tt_menu_item(wrong[i], "x") == TT_ERROR_HANDLE);
        CHECK(tt_span(wrong[i], 1, 1) == TT_ERROR_HANDLE);
        CHECK(tt_set_text(wrong[i], "x") == TT_ERROR_HANDLE);
        CHECK(tt_set_enabled(wrong[i], 1) == TT_ERROR_HANDLE);
        CHECK(tt_set_key(wrong[i], 'x', 0) == TT_ERROR_HANDLE);
        CHECK(tt_set_stop(wrong[i], 1) == TT_ERROR_HANDLE);
        CHECK(tt_set_font(wrong[i], "", 16) == TT_ERROR_HANDLE);
        CHECK(tt_about(wrong[i], "", "", "") == TT_ERROR_HANDLE);
    }
    CHECK(tt_button(button, "x") == TT_ERROR_HANDLE);
    CHECK(tt_button(menu, "x") == TT_ERROR_HANDLE);
    CHECK(tt_menu(grid, "x") == TT_ERROR_HANDLE);
    CHECK(tt_menu_item(window, "x") == TT_ERROR_HANDLE);
    CHECK(tt_menu_item(entry, "x") == TT_ERROR_HANDLE);
    CHECK(tt_span(display, 1, 1) == TT_ERROR_HANDLE); /* not in a grid */
    CHECK(tt_span(window, 1, 1) == TT_ERROR_HANDLE);
    CHECK(tt_set_text(grid, "x") == TT_ERROR_HANDLE);
    CHECK(tt_set_enabled(display, 1) == TT_ERROR_HANDLE);
    CHECK(tt_set_stop(entry, 1) == TT_ERROR_HANDLE);
    CHECK(tt_set_font(display, "", 16) == TT_ERROR_HANDLE);
    CHECK(tt_show(button) == TT_ERROR_HANDLE);
    CHECK(tt_close(button) == TT_ERROR_HANDLE);

    CHECK(tt_span(button, 0, 1) == TT_ERROR_VALUE);
    CHECK(tt_span(button, 5, 1) == TT_ERROR_VALUE);
    CHECK(tt_span(button, 1, 0) == TT_ERROR_VALUE);
    CHECK(tt_span(button, 1, 65) == TT_ERROR_VALUE);
    CHECK(tt_button(grid, NULL) == TT_ERROR_VALUE);
    CHECK(tt_set_text(button, NULL) == TT_ERROR_VALUE);
    if (long_text != NULL) {
        memset(long_text, 'm', TTI_TEXT_MOST + 1);
        long_text[TTI_TEXT_MOST + 1] = '\0';
        CHECK(tt_button(grid, long_text) == TT_ERROR_VALUE);
        CHECK(tt_set_text(button, long_text) == TT_ERROR_VALUE);
        CHECK(tt_set_text(window, long_text + TTI_TEXT_MOST - TTI_TITLE_MOST) == TT_ERROR_VALUE);
        CHECK(tt_set_text(button, long_text + 1) == 0);
        CHECK(tt_set_text(button, "Button") == 0);
    }
    CHECK(tt_set_key(button, -1, 0) == TT_ERROR_VALUE);
    CHECK(tt_set_key(button, 0, TT_CTRL) == TT_ERROR_VALUE);
    CHECK(tt_set_key(button, 'x', 8) == TT_ERROR_VALUE);
    CHECK(tt_set_key(button, TT_KEY_MENU + 1, 0) == TT_ERROR_VALUE);
    CHECK(tt_set_font(button, "", 17) == TT_ERROR_NOT_SUPPORTED);
    CHECK(tt_set_font(button, "sans", 7) == TT_ERROR_VALUE);
    CHECK(tt_set_font(button, "sans", 201) == TT_ERROR_VALUE);
    CHECK(tt_set_font(button, NULL, 16) == TT_ERROR_VALUE);
    check_system_font();
    CHECK(tt_set_font(button, "", 0) == TT_ERROR_VALUE);
    CHECK(tt_set_font(button, NULL, 16) == TT_ERROR_VALUE);
    for (int i = 0; i < TTI_KEYS_MOST; i++)
        CHECK(tt_set_key(button, 'a' + i, 0) == 0);
    CHECK(tt_set_key(button, 'A', 0) == 0); /* it has that one */
    CHECK(tt_set_key(button, 'z', 0) == TT_ERROR_FULL);
    CHECK(tt_set_key(button, 0, 0) == 0);
    CHECK(tt_set_key(button, 'z', 0) == 0);

    /* Grids in grids, up to a limit. */
    for (int i = 1; i < TTI_DEPTH_MOST; i++) {
        grid = tt_grid(grid, 1);
        CHECK(grid > 0);
    }
    CHECK(tt_grid(grid, 1) == TT_ERROR_FULL);

    /* A closed window takes its items with it, and only those. */
    CHECK(tt_close(window) == 0);
    CHECK(tt_set_text(button, "x") == TT_ERROR_HANDLE);
    CHECK(tt_menu_item(menu, "x") == TT_ERROR_HANDLE);
    CHECK(tt_set_text(other, "Still there") == 0);
    CHECK(tt_button(other, "x") > 0);
    CHECK(tt_set_text(button, "x") == TT_ERROR_HANDLE); /* its place is used again */
    tt_quit();
    free(long_text);
}

static void check_children(int parent)
{
    tti_rect around = tti_items[parent].rect;

    for (int i = tti_items[parent].first; i >= 0; i = tti_items[i].next) {
        const tti_item *a = &tti_items[i];
        CHECK(a->rect.x >= around.x && a->rect.y >= around.y);
        CHECK(a->rect.x + a->rect.width <= around.x + around.width);
        CHECK(a->rect.y + a->rect.height <= around.y + around.height);
        CHECK(a->rect.width >= a->need_width && a->rect.height >= a->need_height);
        for (int j = a->next; j >= 0; j = tti_items[j].next) {
            const tti_item *b = &tti_items[j];
            tti_rect common = tti_rect_common(tti_rect_grown(a->rect, TTI_GAP), b->rect);
            CHECK(common.width <= 0 || common.height <= 0);
            /* The same number of cells: the same size, but for a rest. */
            if (a->span_columns == b->span_columns)
                CHECK(abs(a->rect.width - b->rect.width) <= 1);
            if (a->span_rows == b->span_rows)
                CHECK(abs(a->rect.height - b->rect.height) <= 1);
        }
        if (a->kind == TTI_GRID)
            check_children(i);
    }
}

static void fill(int grid, int columns, int depth)
{
    static const char *const words[] = {"", "1", "Stop", "A longer label", "Žvirblis"};
    int count = 1 + next_number() % 8;

    for (int i = 0; i < count; i++) {
        int what = next_number() % 10;
        int item;
        if (what == 0 && depth < 3) {
            int inner = 1 + next_number() % 4;
            item = tt_grid(grid, inner);
            fill(item, inner, depth + 1);
        } else {
            item = what == 1 ? tt_display(grid, "1") : tt_button(grid, words[next_number() % 5]);
        }
        CHECK(tt_span(item, 1 + next_number() % columns, 1 + next_number() % 3) == 0);
    }
}

/* Grids with anything in them, in windows of the least size and larger. */
static void check_layout(void)
{
    int checked = 0;

    CHECK(tt_init(TT_API_1) == 0);
    for (int round = 0; round < 300; round++) {
        int columns = 1 + next_number() % 6;
        int window = tt_window("Layout", 2);
        int grid = tt_grid(window, columns);
        int place = place_of(window);
        int item = tti_item_find(grid);
        int width;
        int height;
        fill(grid, columns, 0);
        tti_layout_need(tti_items[item].parent, 0, 0, &width, &height);
        /* Beyond 10000 units, sizes are cut off. */
        for (int more = 0; width < 10000 && height < 10000 && more < 100; more += 33) {
            checked++;
            tti_layout_place(tti_items[item].parent, (tti_rect){0, 0, width + more, height + more});
            CHECK(tti_items[item].rect.width == width + more - 2 * TTI_MARGIN);
            CHECK(tti_items[item].rect.height == height + more - 2 * TTI_MARGIN);
            check_children(item);
        }
        /* Too small: ugly, but nothing worse. */
        tti_layout_place(tti_items[item].parent,
                         (tti_rect){0, 0, next_number() % 50, next_number() % 50});
        CHECK(place == place_of(window));
        CHECK(tt_close(window) == 0);
    }
    CHECK(checked > 600);
    tt_quit();
}

static void check_focus(void)
{
    int window;
    int grid;
    int b[6];

    CHECK(tt_init(TT_API_1) == 0);
    window = tt_window("Focus", 2);
    grid = tt_grid(window, 3); /* 0 1 2 / 3 4 5 */
    for (int i = 0; i < 6; i++)
        b[i] = tt_button(grid, "Button");
    CHECK(tt_set_enabled(b[1], 0) == 0);
    CHECK(tt_show(window) == 0);
    settle();

    for (int i = 0; i < 6; i++)
        CHECK(!has_frame(b[i])); /* nobody has used the keyboard */
    key(window, ' ', 0);
    CHECK(pressed() == 0);
    key(window, TT_KEY_TAB, 0);
    CHECK(has_frame(b[0]));
    key(window, TT_KEY_TAB, 0);
    CHECK(has_frame(b[2]) && !has_frame(b[0])); /* 1 is disabled */
    key(window, TT_KEY_TAB, TT_SHIFT);
    CHECK(has_frame(b[0]));
    key(window, TT_KEY_TAB, TT_SHIFT);
    CHECK(has_frame(b[5])); /* round and round */
    key(window, TT_KEY_TAB, 0);
    CHECK(has_frame(b[0]));
    key(window, TT_KEY_RIGHT, 0);
    CHECK(has_frame(b[2]));
    key(window, TT_KEY_RIGHT, 0);
    CHECK(has_frame(b[2])); /* arrows stop at the edge */
    key(window, TT_KEY_DOWN, 0);
    CHECK(has_frame(b[5]));
    key(window, TT_KEY_LEFT, 0);
    CHECK(has_frame(b[4]));
    key(window, TT_KEY_UP, 0); /* straight up is disabled, so beside it */
    CHECK(has_frame(b[0]) || has_frame(b[2]));
    key(window, TT_KEY_TAB, 0);

    /* It becomes disabled while it has the focus: it keeps the frame, does not
     * react, and the next Tab goes on from there. */
    while (!has_frame(b[3]))
        key(window, TT_KEY_TAB, 0);
    CHECK(tt_set_enabled(b[3], 0) == 0);
    CHECK(has_frame(b[3]));
    key(window, ' ', 0);
    CHECK(pressed() == 0);
    key(window, TT_KEY_TAB, 0);
    CHECK(has_frame(b[4]) && !has_frame(b[3]));
    key(window, TT_KEY_TAB, TT_SHIFT);
    CHECK(has_frame(b[2])); /* 3 is skipped now */

    /* Space and Enter press at once, and it looks pressed until they are let go. */
    tti_key(place_of(window), 1, 65, ' ', 0, "", 0);
    CHECK(pressed() == b[2]);
    CHECK((state(b[2]) & TTI_PRESSED) != 0);
    tti_key(place_of(window), 0, 65, ' ', 0, "", 0);
    CHECK((state(b[2]) & TTI_PRESSED) == 0);
    CHECK(pressed() == 0);
    key(window, TT_KEY_ENTER, 0);
    CHECK(pressed() == b[2]);
    /* An item that has Enter as its key goes first. */
    CHECK(tt_set_key(b[5], TT_KEY_ENTER, 0) == 0);
    key(window, TT_KEY_ENTER, 0);
    CHECK(pressed() == b[5]);

    /* A click hides the frame, and Tab goes on from there. */
    point(TTI_PRESS, b[4]);
    CHECK((state(b[4]) & TTI_PRESSED) != 0 && pressed() == 0);
    CHECK(!has_frame(b[2]) && !has_frame(b[4]));
    point(TTI_RELEASE, b[4]);
    CHECK(pressed() == b[4]);
    key(window, TT_KEY_TAB, 0);
    CHECK(has_frame(b[5]));

    /* Nothing can be pressed: Tab has nowhere to go. */
    for (int i = 0; i < 6; i++)
        tt_set_enabled(b[i], 0);
    key(window, TT_KEY_TAB, 0);
    key(window, TT_KEY_DOWN, 0);
    CHECK(has_frame(b[5]));
    tt_quit();
}

static void check_pointer(void)
{
    int window;
    int a;
    int b;
    int place;

    CHECK(tt_init(TT_API_1) == 0);
    window = tt_window("Pointer", 2);
    a = tt_button(window, "A");
    b = tt_button(window, "B");
    CHECK(tt_show(window) == 0);
    settle();
    place = place_of(window);

    /* Out, back in, and let go: pressed. Let go outside: not. */
    point(TTI_PRESS, a);
    point(TTI_MOVE, b);
    CHECK((state(a) & TTI_PRESSED) == 0 && (state(b) & TTI_PRESSED) == 0);
    point(TTI_MOVE, a);
    CHECK((state(a) & TTI_PRESSED) != 0);
    point(TTI_RELEASE, a);
    CHECK(pressed() == a);
    point(TTI_PRESS, a);
    point(TTI_RELEASE, b);
    CHECK(pressed() == 0);
    point(TTI_PRESS, a);
    tti_pointer(place, TTI_LEAVE, 0, 0, 0);
    CHECK((state(a) & TTI_PRESSED) == 0);
    point(TTI_RELEASE, a);
    CHECK(pressed() == 0);
    tti_pointer(place, TTI_PRESS, -5, -100000, 0);
    tti_pointer(place, TTI_RELEASE, 100000, 5, 0);

    /* Disabled while it is held down. */
    point(TTI_PRESS, a);
    tt_set_enabled(a, 0);
    point(TTI_RELEASE, a);
    CHECK(pressed() == 0);
    point(TTI_PRESS, a);
    CHECK((state(a) & TTI_PRESSED) == 0);
    point(TTI_RELEASE, a);
    CHECK(pressed() == 0);

    /* The window is closed while something is held, by pointer and by key. */
    point(TTI_PRESS, b);
    tti_key(place, 1, 40, TT_KEY_TAB, 0, "", 0);
    tti_key(place, 1, 41, ' ', 0, "", 0);
    CHECK(tt_close(window) == 0);
    CHECK(pressed() == 0); /* its events are forgotten */
    window = tt_window("Pointer", 2);
    a = tt_button(window, "A");
    CHECK(state(a) == 0);
    tt_quit();
}

/* The window of the open menu, or -1. */
static int open_menu_window(void)
{
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (tti_windows[i].kind == TTI_MENU)
            return i;
    return -1;
}

/* A spot of the owner, seen from the menu, as the servers report it. */
static void point_in_menu(int what, int x, int y)
{
    const tti_window *w = &tti_windows[open_menu_window()];

    tti_pointer(open_menu_window(), what, x - w->placed_x, y - w->placed_y, 0);
}

static void check_menus(void)
{
    int window;
    int file;
    int empty;
    int help;
    int button;
    int entries[3];

    CHECK(tt_init(TT_API_1) == 0);
    window = tt_window("Menus", 2);
    file = tt_menu(window, "File");
    empty = tt_menu(window, "Empty");
    help = tt_menu(window, "Žinynas");
    for (int i = 0; i < 3; i++)
        entries[i] = tt_menu_item(file, "Entry");
    CHECK(tt_menu_item(help, "About") > 0);
    button = tt_button(window, "Button");
    CHECK(tt_show(window) == 0);
    settle();

    /* An entry is chosen by keys, but not if it was disabled meanwhile. */
    key(window, TT_KEY_F1 + 9, 0);
    CHECK(open_menu_window() >= 0);
    key(window, TT_KEY_DOWN, 0);
    CHECK((state(entries[1]) & TTI_PRESSED) != 0);
    CHECK(tt_set_enabled(entries[1], 0) == 0);
    key(window, TT_KEY_ENTER, 0);
    CHECK(pressed() == 0 && open_menu_window() >= 0);
    key(window, TT_KEY_DOWN, 0);
    key(window, TT_KEY_ENTER, 0);
    CHECK(pressed() == entries[2] && open_menu_window() < 0);

    /* Added while the menu is open: it grows, and the choice stays. */
    key(window, TT_KEY_F1 + 9, 0);
    settle();
    {
        int before = tti_windows[open_menu_window()].least_height;
        int added = tt_menu_item(file, "A longer entry");
        settle();
        CHECK(open_menu_window() >= 0);
        CHECK(tti_windows[open_menu_window()].least_height == before + TTI_MENU_ENTRY_HEIGHT);
        CHECK(tti_items[tti_item_find(added)].rect.width > 8 * 14);
        CHECK((state(entries[0]) & TTI_PRESSED) != 0);
        key(window, TT_KEY_UP, 0);
        CHECK((state(added) & TTI_PRESSED) != 0);
        CHECK(tt_set_text(added, "An entry that is much longer than before") == 0);
        settle();
        CHECK(tti_items[tti_item_find(added)].rect.width > 8 * 40);
    }

    /* The pointer passes a title without entries: the menu stays. */
    point(TTI_MOVE, empty);
    CHECK(open_menu_window() >= 0 && (state(file) & TTI_PRESSED) != 0);
    point(TTI_MOVE, help);
    CHECK((state(help) & TTI_PRESSED) != 0);
    key(window, TT_KEY_ESCAPE, 0);
    CHECK(open_menu_window() < 0);
    key(window, 0x17E, TT_ALT); /* a small ž */
    CHECK((state(help) & TTI_PRESSED) != 0);
    key(window, TT_KEY_ESCAPE, 0);

    /* A button that was held when the menu opened is let go. */
    point(TTI_PRESS, button);
    key(window, TT_KEY_F1 + 9, 0);
    CHECK((state(button) & TTI_PRESSED) == 0);
    point(TTI_RELEASE, button);
    key(window, TT_KEY_ESCAPE, 0);
    point(TTI_MOVE, button);
    CHECK((state(button) & TTI_PRESSED) == 0 && pressed() == 0);
    /* The same with the About box. */
    point(TTI_PRESS, button);
    CHECK(tt_about(window, "A", "1", "") > 0);
    point(TTI_RELEASE, button);
    key(window, TT_KEY_ESCAPE, 0);
    point(TTI_MOVE, button);
    CHECK((state(button) & TTI_PRESSED) == 0 && pressed() == 0);
    tt_quit();
}

/* So many entries that the menu can only lie on top of its own title. The click
 * that opens it does not choose one of them. */
static void check_huge_menu(void)
{
    int window;
    int file;
    int x;
    int y;

    CHECK(tt_init(TT_API_1) == 0);
    window = tt_window("Huge", 2);
    file = tt_menu(window, "File");
    for (int i = 0; i < 30; i++)
        CHECK(tt_menu_item(file, "Entry") > 0);
    CHECK(tt_show(window) == 0);
    settle();
    x = tti_items[tti_item_find(file)].rect.x + 5;
    y = tti_items[tti_item_find(file)].rect.y + 5;
    tti_pointer(place_of(window), TTI_PRESS, x, y, 0);
    settle();
    CHECK(open_menu_window() >= 0);
    point_in_menu(TTI_MOVE, x + 1, y);
    point_in_menu(TTI_RELEASE, x + 1, y);
    CHECK(pressed() == 0 && open_menu_window() >= 0);
    /* The next click does. */
    point_in_menu(TTI_PRESS, x + 1, 100);
    point_in_menu(TTI_RELEASE, x + 1, 100);
    CHECK(pressed() != 0 && open_menu_window() < 0);
    tt_quit();
}

/* A word without end is cut, and nothing gets wider than the box. */
static void check_about(void)
{
    char word[301];
    int window;
    int about;

    memset(word, 'M', 300);
    word[300] = '\0';
    CHECK(tt_init(TT_API_1) == 0);
    window = tt_window("About", 2);
    CHECK(tt_show(window) == 0);
    about = tt_about(window, word, word, "Short\n");
    CHECK(about > 0);
    settle();
    CHECK(tti_windows[tti_items[tti_item_find(about)].window].least_width <=
          TTI_LABEL_WIDTH_MOST + 2 * TTI_MARGIN + 2 * TTI_BORDER);
    CHECK(tt_button(about, "x") == TT_ERROR_HANDLE);
    CHECK(tt_close(about) == 0);
    tt_quit();
}

static void check_keys(void)
{
    int window;
    int save;
    int save_as;
    int plus;
    int f5;

    CHECK(tt_init(TT_API_1) == 0);
    window = tt_window("Keys", 2);
    save = tt_menu_item(tt_menu(window, "File"), "Save");
    save_as = tt_button(window, "Save as");
    plus = tt_button(window, "+");
    f5 = tt_button(window, "F5");
    CHECK(tt_set_key(save, 'S', TT_CTRL) == 0);
    CHECK(tt_set_key(save_as, 's', TT_CTRL | TT_SHIFT) == 0);
    CHECK(tt_set_key(plus, '+', 0) == 0);
    CHECK(tt_set_key(f5, TT_KEY_F1 + 4, TT_SHIFT) == 0);
    CHECK(tt_show(window) == 0);
    settle();
    key(window, 's', TT_CTRL);
    CHECK(pressed() == save); /* although the menu is closed */
    key(window, 'S', TT_CTRL); /* Caps Lock */
    CHECK(pressed() == save);
    key(window, 'S', TT_CTRL | TT_SHIFT);
    CHECK(pressed() == save_as);
    key(window, 's', 0);
    CHECK(pressed() == 0);
    key(window, '+', TT_SHIFT);
    CHECK(pressed() == plus);
    key(window, '+', 0);
    CHECK(pressed() == plus);
    key(window, TT_KEY_F1 + 4, 0);
    CHECK(pressed() == 0);
    key(window, TT_KEY_F1 + 4, TT_SHIFT);
    CHECK(pressed() == f5);
    CHECK(tt_set_enabled(save, 0) == 0);
    key(window, 's', TT_CTRL);
    CHECK(pressed() == 0);
    CHECK(tt_set_key(plus, 0, 0) == 0);
    key(window, '+', 0);
    CHECK(pressed() == 0);
    CHECK(tt_set_key(plus, 0x17D, TT_CTRL) == 0); /* a capital Ž */
    key(window, 0x17E, TT_CTRL);
    CHECK(pressed() == plus);
    CHECK(tti_key_from_keysym(0x1B1) == 0x105); /* ą on X */
    {
        char shortcut[TTI_SHORTCUT_SIZE];
        tti_shortcut_text(&tti_items[tti_item_find(plus)], shortcut);
        CHECK(strcmp(shortcut, "Ctrl+Ž") == 0);
    }
    /* What nobody uses goes to the program, as it was typed. */
    key(window, 'S', TT_SHIFT);
    CHECK(tt_wait(&event, 0) == 1 && event.type == TT_EVENT_KEY && event.key == 'S' &&
          event.modifiers == TT_SHIFT && event.window == window);
    tt_quit();
}

/* No server should send such places, but nothing may depend on that. */
static void check_far_pointer(void)
{
    static const int far[] = {INT32_MIN, INT32_MIN + 1, -1, 0, INT32_MAX - 1, INT32_MAX};
    int window, menu, place;

    CHECK(tt_init(TT_API_1) == 0);
    window = tt_window("Far", 2);
    menu = tt_menu(window, "Menu");
    place = place_of(window);
    tt_menu_item(menu, "Entry");
    tt_button(tt_scroll(window, ""), "Button");
    CHECK(tt_show(window) == 0);
    settle();
    for (int what = TTI_MOVE; what <= TTI_LEAVE; what++) {
        for (int x = 0; x < 6; x++) {
            for (int y = 0; y < 6; y++) {
                tti_pointer(place, what, far[x], far[y], 0);
                /* And with a menu that was opened just now, there and in its window. */
                while (tti_menu_window() >= 0)
                    key(window, TT_KEY_ESCAPE, 0);
                point(TTI_PRESS, menu);
                CHECK(tt_wait(&event, 0) >= 0); /* draws it */
                CHECK(tti_menu_window() >= 0);
                if (tti_menu_window() >= 0)
                    tti_pointer(tti_menu_window(), what, far[x], far[y], 0);
                tti_pointer(place, what, far[x], far[y], 0);
                tti_wheel(place, far[x], far[y], far[y], 0);
            }
        }
    }
    tt_quit();
}

int main(void)
{
    setenv("TT_SCALE", "1", 1);
    random_state = 1;
    check_wrong_calls();
    check_layout();
    check_focus();
    check_pointer();
    check_menus();
    check_huge_menu();
    check_about();
    check_keys();
    check_far_pointer();
    return CHECK_RESULT();
}
