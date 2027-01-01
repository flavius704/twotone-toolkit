/* What only goes wrong when several things come together: the program changes something
 * while the user holds it, or many keys arrive before anything is drawn. */
#include "event.h"
#include "field.h"
#include "menu.h"
#include "redraw.h"
#include "user.h"

#include <poll.h>
#include <stdio.h>
#include <unistd.h>

static int window;

static tti_item *item_of(int handle) { return &tti_items[tti_item_find(handle)]; }

static int value_of(int item)
{
    int value = -99;

    CHECK(tt_value(item, &value) == 0);
    return value;
}

static void pointer(int place, int what, int x, int y) { tti_pointer(place, what, x, y, 0); }

static int list_of(int parent, int count)
{
    int list = tt_dropdown(parent);

    for (int i = 0; i < count; i++)
        tt_add(list, "entry");
    return list;
}

/* The scroll bar of an open list, too. */
static void check_open_list(void)
{
    int list = list_of(window, 40);
    int popup;
    tti_rect bar;

    CHECK(tt_show(window) == 0);
    settle();
    point(TTI_PRESS, list);
    point(TTI_RELEASE, list);
    settle();
    popup = tti_menu_window();
    CHECK(popup >= 0 && is_drawn_completely());
    tti_wheel(popup, 10, 10, 200, 0);
    settle();
    CHECK(item_of(list)->offset > 0 && is_drawn_completely());
    bar = tti_layout_scroll_bar(item_of(list));
    pointer(popup, TTI_PRESS, bar.x + 5, bar.y + bar.height - 5);
    settle();
    CHECK(is_drawn_completely());
    pointer(popup, TTI_RELEASE, bar.x + 5, bar.y + bar.height - 5);
    settle();
    CHECK(is_drawn_completely());
    key(window, TT_KEY_END, 0);
    settle();
    CHECK(is_drawn_completely());
}

/* It hangs from its field, wherever that goes. */
static void check_list_follows(void)
{
    int above = tt_label(window, "Short");
    int row = tt_grid(window, 2);
    int beside = tt_label(row, "A longer text beside the list");
    int list = list_of(row, 40);
    int offset;
    int width;
    int y;

    CHECK(tt_weight(beside, 0, 0) == 0 && tt_weight(list, 1, 0) == 0);
    CHECK(tt_show(window) == 0);
    settle();
    point(TTI_PRESS, list);
    point(TTI_RELEASE, list);
    tti_wheel(tti_menu_window(), 10, 10, 200, 0);
    settle();
    offset = item_of(list)->offset;
    width = item_of(list)->rect.width;
    CHECK(tt_set_text(beside, "A") == 0);
    settle();
    CHECK(tti_menu_window() >= 0 && item_of(list)->rect.width > width);
    CHECK(tti_windows[tti_menu_window()].width == item_of(list)->rect.width + TTI_WINDOW_SHADOW);
    CHECK(offset > 0 && item_of(list)->offset == offset); /* and nothing jumps in it */
    y = item_of(list)->rect.y;
    CHECK(tt_set_text(above, "Now\nwith\nmore\nlines") == 0);
    settle();
    CHECK(tti_menu_window() >= 0 && item_of(list)->rect.y > y);
    CHECK(is_drawn_completely());
}

/* All of them, whatever is disabled. */
static void check_options_reached(void)
{
    for (int columns = 1; columns <= 4; columns++) {
        for (int disabled = 0; disabled < 64; disabled++) {
            int options = tt_options(window, columns);
            int reached = 0;
            int usable = 0;
            for (int i = 0; i < 6; i++) {
                tt_add(options, "One");
                tt_set_entry_enabled(options, i, !(disabled >> i & 1));
                if (!(disabled >> i & 1))
                    usable |= 1 << i;
            }
            if (usable == 0) {
                CHECK(tt_set_focus(options) == TT_ERROR_VALUE);
                continue;
            }
            CHECK(tt_set_focus(options) == 0);
            for (int i = 0; i < 6; i++) {
                if (has_frame(options))
                    reached |= 1 << item_of(options)->cursor;
                if (item_of(options)->cursor < 5)
                    key(window, TT_KEY_RIGHT, 0);
            }
            CHECK(reached == usable);
            CHECK(tt_set_enabled(options, 0) == 0);
        }
    }
}

static int is_in_sight(int item, int scroll)
{
    tti_rect room = tti_layout_inside(item_of(scroll));
    tti_rect rect = item_of(item)->rect;

    return rect.y >= room.y && rect.y + rect.height <= room.y + room.height;
}

/* The program was busy, and all keys arrive at once. */
static void check_many_keys(void)
{
    int scroll = tt_scroll(window, "");
    int buttons[40];
    int slider;

    for (int i = 0; i < 40; i++)
        buttons[i] = tt_button(scroll, "Button");
    slider = tt_slider(scroll);
    CHECK(tt_set_size(scroll, 200, 200) == 0 && tt_show(window) == 0);
    settle();
    for (int keys = 1; keys < 39; keys++) {
        CHECK(tt_set_focus(buttons[0]) == 0);
        settle();
        for (int i = 0; i < keys; i++)
            key(window, TT_KEY_TAB, 0);
        settle();
        CHECK(has_frame(buttons[keys]) && is_in_sight(buttons[keys], scroll));
    }
    tti_wheel(place_of(window), 60, 60, -5000, 0);
    key(window, TT_KEY_TAB, 0);
    settle();
    CHECK(has_frame(buttons[39]) && is_in_sight(buttons[39], scroll));
    /* Nothing changes out of sight, and a smaller window hides nothing. */
    CHECK(tt_set_focus(slider) == 0);
    settle();
    tti_wheel(place_of(window), 60, 60, -5000, 0);
    settle();
    CHECK(!is_in_sight(slider, scroll));
    key(window, TT_KEY_RIGHT, 0);
    settle();
    CHECK(value_of(slider) == 1 && is_in_sight(slider, scroll));
    resize_to(window, tti_windows[place_of(window)].width,
              tti_windows[place_of(window)].height + 200);
    resize_to(window, tti_windows[place_of(window)].width,
              tti_windows[place_of(window)].height - 200);
    CHECK(is_in_sight(slider, scroll));
}

/* Taking a slider is not moving it, also if it has more steps than pixels. */
static void check_touched_slider(void)
{
    int slider = tt_slider(window);

    CHECK(tt_set_range(slider, 0, 1000, 1) == 0 && tt_show(window) == 0);
    settle();
    for (int value = 0; value <= 1000; value += 7) {
        tti_rect handle;
        int x, y;
        CHECK(tt_set_value(slider, value) == 0);
        handle = tti_slider_handle(item_of(slider)->rect, (tti_measure){0, 1000, value});
        x = handle.x + 3;
        y = handle.y + 3;
        pointer(place_of(window), TTI_PRESS, x, y);
        pointer(place_of(window), TTI_MOVE, x, y + 1);
        CHECK(value_of(slider) == value);
        pointer(place_of(window), TTI_MOVE, x + 1, y);
        CHECK(value_of(slider) >= value && value_of(slider) <= value + 30);
        pointer(place_of(window), TTI_MOVE, x, y); /* and back where it was */
        pointer(place_of(window), TTI_RELEASE, x, y);
        CHECK(value_of(slider) == value);
    }
}

/* Between the press and letting go, the program disables it. */
static void check_disabled_while_held(void)
{
    int options = tt_options(window, 1);
    tti_rect rect;

    tt_add(options, "a");
    tt_add(options, "b");
    CHECK(tt_show(window) == 0);
    settle();
    rect = tti_layout_option(item_of(options), 1);
    /* A finger is not exact: the space around an option belongs to it. */
    pointer(place_of(window), TTI_PRESS, rect.x + 3, rect.y + rect.height + 2);
    pointer(place_of(window), TTI_RELEASE, rect.x + 3, rect.y + rect.height + 2);
    CHECK(value_of(options) == 1 && tt_set_value(options, -1) == 0);
    pointer(place_of(window), TTI_PRESS, rect.x + 3, rect.y + 3);
    CHECK(tt_set_entry_enabled(options, 1, 0) == 0);
    pointer(place_of(window), TTI_RELEASE, rect.x + 3, rect.y + 3);
    CHECK(value_of(options) == -1);
}

/* Page Down goes on in the outer area, as the wheel does. */
static void check_areas_in_each_other(void)
{
    int outer = tt_scroll(window, "");
    int inner = tt_scroll(outer, "");
    int button = tt_button(inner, "Button");

    for (int i = 0; i < 20; i++) {
        tt_label(inner, "inside");
        tt_label(outer, "outside");
    }
    CHECK(tt_set_size(inner, 100, 100) == 0 && tt_set_size(outer, 200, 200) == 0);
    CHECK(tt_set_focus(button) == 0 && tt_show(window) == 0);
    settle();
    for (int i = 0; i < 60; i++) {
        key(window, TT_KEY_PAGE_DOWN, 0);
        settle();
    }
    CHECK(item_of(inner)->offset == item_of(inner)->content - item_of(inner)->seen);
    CHECK(item_of(outer)->offset == item_of(outer)->content - item_of(outer)->seen);
    CHECK(item_of(outer)->offset > 0);
    for (int i = 0; i < 60; i++) {
        tti_wheel(place_of(window), item_of(inner)->rect.x + 20, item_of(inner)->rect.y + 40, -60, 0);
        settle();
    }
    CHECK(item_of(outer)->offset > 0); /* the pointer is over nothing any more */
    for (int i = 0; i < 60; i++) {
        tti_wheel(place_of(window), 40, 60, -60, 0);
        settle();
    }
    CHECK(item_of(inner)->offset == 0 && item_of(outer)->offset == 0);
}

/* In a dialog, Enter presses what has the frame, and otherwise OK. */
static void check_enter_in_dialog(void)
{
    int dialog, cancel, ok, field;

    CHECK(tt_show(window) == 0);
    dialog = tt_dialog(window, "Dialog");
    field = tt_field(dialog, "");
    cancel = tt_button(dialog, "Cancel");
    ok = tt_button(dialog, "OK");
    CHECK(tt_set_key(ok, TT_KEY_ENTER, 0) == 0);
    CHECK(tt_set_focus(field) == 0 && tt_show(dialog) == 0);
    settle();
    key(dialog, TT_KEY_ENTER, 0);
    CHECK(pressed() == ok);
    key(dialog, TT_KEY_TAB, 0);
    CHECK(has_frame(cancel));
    key(dialog, TT_KEY_ENTER, 0);
    CHECK(pressed() == cancel);
    /* The wheel and the keys do not reach the window behind it. */
    key(window, TT_KEY_TAB, 0);
    CHECK(has_frame(ok));
}

/* Changes of one item become one event, but never those of different ones. */
static void check_no_event_lost(void)
{
    int a = tt_check(window, "a");
    int b = tt_check(window, "b");
    int wanted[] = {0, 0, 0};

    wanted[0] = wanted[2] = a;
    wanted[1] = b;
    CHECK(tt_set_key(a, 'a', 0) == 0 && tt_set_key(b, 'b', 0) == 0 && tt_show(window) == 0);
    settle();
    key(window, 'a', 0);
    key(window, 'b', 0);
    key(window, 'a', 0);
    key(window, 'a', 0);
    for (int i = 0; i < 3; i++)
        CHECK(tt_wait(&event, 0) == 1 && event.type == TT_EVENT_CHANGE &&
              event.item == wanted[i]);
    CHECK(tt_wait(&event, 0) == 0);
}

/* A key that is held on a page which closes is not held any more. */
static void check_page_closes(void)
{
    int pages = tt_pages(window);
    int button = tt_button(tt_page(pages, "One"), "Go");
    int scroll;

    tt_page(pages, "Two");
    CHECK(tt_set_focus(button) == 0 && tt_show(window) == 0);
    settle();
    tti_key(place_of(window), TTI_KEY_DOWN, 65, ' ', 0, " ", 0);
    CHECK(state(button) & TTI_PRESSED);
    CHECK(tt_set_value(pages, 1) == 0);
    CHECK(!(state(button) & TTI_PRESSED));
    settle();
    /* A dialog closes an open list and gets the wheel. */
    scroll = tt_scroll(window, "");
    for (int i = 0; i < 30; i++)
        tt_label(scroll, "text");
    CHECK(tt_set_size(scroll, 100, 100) == 0);
    button = list_of(window, 5);
    settle();
    point(TTI_PRESS, button);
    point(TTI_RELEASE, button);
    CHECK(tti_menu_window() >= 0);
    key(window, TT_KEY_ESCAPE, 0);
    settle();
    for (int down = 60; down >= -60; down -= 120) {
        tti_wheel(place_of(window), item_of(scroll)->rect.x + 20, item_of(scroll)->rect.y + 40,
                  down, 0);
        settle();
        CHECK((item_of(scroll)->offset > 0) == (down > 0));
    }
    point(TTI_PRESS, button);
    point(TTI_RELEASE, button);
    CHECK(tti_menu_window() >= 0);
    CHECK(tt_show(tt_dialog(window, "Dialog")) == 0);
    CHECK(tti_menu_window() < 0);
    settle();
    tti_wheel(place_of(window), item_of(scroll)->rect.x + 20, item_of(scroll)->rect.y + 40, 60, 0);
    settle();
    CHECK(item_of(scroll)->offset == 0);
}

/* Much more than a window can hold. */
static void check_high_area(void)
{
    int scroll = tt_scroll(window, "");
    int button = 0;

    for (int i = 0; i < 3000; i++)
        button = tt_button(scroll, "Button");
    CHECK(tt_set_size(scroll, 200, 200) == 0 && tt_show(window) == 0);
    settle();
    CHECK(tt_set_focus(button) == 0);
    settle();
    CHECK(item_of(scroll)->offset > 100000 && is_in_sight(button, scroll));
}

/* A long name asks for room. What is still cut says so. */
static void check_long_words(void)
{
    int row = tt_grid(window, 2);
    int name = tt_label(row, "/home/user/gcode/part-17-roughing.nc");
    int width;

    tt_field(row, "");
    CHECK(tt_weight(name, 0, 0) == 0 && tt_show(window) == 0);
    settle();
    width = item_of(name)->rect.width;
    CHECK(width == 36 * tti_font_normal.width);
}

static int is_ink(int place, int x, int y)
{
    const tti_picture *picture = &tti_windows[place].picture;

    return picture->bits[y * picture->stride + x / 8] >> (x % 8) & 1;
}

/* Rows that are half scrolled away do not cover the frame. */
static void check_frame_of_list(void)
{
    int list = list_of(window, 40);
    int popup;

    CHECK(tt_show(window) == 0);
    settle();
    point(TTI_PRESS, list);
    point(TTI_RELEASE, list);
    popup = tti_menu_window();
    settle();
    tti_wheel(popup, 10, 10, TTI_ROW_HEIGHT / 2, 0);
    settle();
    CHECK(item_of(list)->offset == TTI_ROW_HEIGHT / 2);
    for (int x = 1; x < 60; x++) {
        CHECK(is_ink(popup, x, 0) && is_ink(popup, x, 1));
        CHECK(is_ink(popup, x, tti_windows[popup].height - TTI_WINDOW_SHADOW - 1));
        CHECK(is_ink(popup, x, tti_windows[popup].height - TTI_WINDOW_SHADOW - 2));
    }
}

/* A field can be wider than the screen. Its list is not, and its scroll bar and the ends of its
 * rows can be seen. */
static void check_list_wider_than_screen(void)
{
    int list = list_of(window, 40);
    int popup;
    tti_rect row, bar;

    CHECK(tt_set_size(list, 1500, 0) == 0 && tt_show(window) == 0);
    settle();
    /* Sway makes the whole window narrower, unless there are more screens. */
    CHECK(getenv("WAYLAND_DISPLAY") != NULL || item_of(list)->rect.width >= 1500);
    point(TTI_PRESS, list);
    point(TTI_RELEASE, list);
    settle();
    popup = tti_menu_window();
    CHECK(popup >= 0);
    if (popup < 0)
        return;
    CHECK(tti_windows[popup].width <= 1280);
    row = tti_layout_row(item_of(list), 0);
    bar = tti_layout_scroll_bar(item_of(list));
    CHECK(bar.width > 0 && bar.x == row.x + row.width);
    CHECK(bar.x + bar.width == tti_windows[popup].width - TTI_WINDOW_SHADOW - TTI_BORDER);
}

/* What the size of something depends on. */
static void check_sizes(void)
{
    int pages = tt_pages(window);
    int low = tt_page(pages, "Low");
    int high = tt_page(pages, "High");
    int below_them = tt_button(window, "Below");
    int row = tt_grid(window, 2);
    int list = tt_dropdown(row);
    int scroll = tt_scroll(window, "");
    int place = place_of(window);
    int y, width;

    tt_label(low, "one");
    for (int i = 0; i < 6; i++)
        tt_label(high, "many");
    tt_field(row, "");
    CHECK(tt_weight(list, 0, 0) == 0 && tt_weight(scroll, 0, 1) == 0);
    tt_add(list, "a very long entry of a list");
    for (int i = 0; i < 30; i++)
        tt_label(scroll, "text");
    CHECK(tt_set_size(scroll, 100, 100) == 0 && tt_show(window) == 0);
    settle();
    /* The highest page decides, so nothing jumps when another one opens. */
    y = item_of(below_them)->rect.y;
    CHECK(tt_set_value(pages, 1) == 0);
    settle();
    CHECK(item_of(below_them)->rect.y == y);
    /* An entry that is gone needs no room. */
    width = item_of(list)->rect.width;
    CHECK(tt_clear(list) == 0 && tt_add(list, "a") == 0);
    settle();
    CHECK(item_of(list)->rect.width < width);
    /* At the end of an area that grows, no empty room appears. */
    tti_wheel(place, item_of(scroll)->rect.x + 20, item_of(scroll)->rect.y + 40, 100000, 0);
    settle();
    CHECK(item_of(scroll)->offset > 0);
    resize_to(window, tti_windows[place].width, tti_windows[place].height + 150);
    CHECK(item_of(scroll)->offset == item_of(scroll)->content - item_of(scroll)->seen);
}

/* A tiling window manager can make a window smaller than it wants to be. */
static void check_too_small(void)
{
    int row = tt_grid(window, 2);
    int pages = tt_pages(row);
    int check = tt_check(tt_panel(row, "Panel"), "Check");
    int options = tt_options(window, 3);

    for (int i = 0; i < 5; i++)
        tt_page(pages, "A page");
    for (int i = 0; i < 5; i++)
        tt_add(options, "An option");
    CHECK(tt_show(window) == 0);
    settle();
    for (int size = 400; size > 20; size -= 20) {
        resize_to(window, size, size * 2 / 3);
        CHECK(tt_set_value(check, size % 40 == 0) == 0);
        settle();
        CHECK(is_drawn_completely());
        CHECK(tt_set_value(pages, size / 20 % 5) == 0 &&
              tt_set_value(options, size / 20 % 5) == 0);
        settle();
        CHECK(is_drawn_completely());
        CHECK(tt_set_focus(size % 40 == 0 ? pages : options) == 0);
        settle();
        CHECK(is_drawn_completely());
    }
}

/* An area with nothing in it to press has the frame itself. */
static void check_frame_of_area(void)
{
    int scroll = tt_scroll(window, "");
    tti_rect inside;

    for (int i = 0; i < 30; i++)
        tt_label(scroll, "text");
    CHECK(tt_set_size(scroll, 100, 100) == 0 && tt_show(window) == 0);
    settle();
    inside = tti_rect_grown(tti_layout_inside(item_of(scroll)), -TTI_FOCUS_GAP);
    CHECK(!is_ink(place_of(window), inside.x, inside.y + 20));
    CHECK(tt_set_focus(scroll) == 0);
    settle();
    CHECK(is_ink(place_of(window), inside.x, inside.y + 20) && is_drawn_completely());
    key(window, TT_KEY_DOWN, 0);
    settle();
    CHECK(item_of(scroll)->offset > 0);
}

/* Something in an area in an area is brought into sight in both. */
static void check_sight_in_both(void)
{
    int outer = tt_scroll(window, "");
    int inner, last = 0;

    for (int i = 0; i < 20; i++)
        tt_label(outer, "outside");
    inner = tt_scroll(outer, "");
    for (int i = 0; i < 20; i++)
        last = tt_button(inner, "Button");
    for (int i = 0; i < 20; i++)
        tt_label(outer, "outside");
    CHECK(tt_set_size(inner, 100, 200) == 0 && tt_set_size(outer, 200, 160) == 0);
    CHECK(tt_show(window) == 0);
    settle();
    CHECK(tt_set_focus(last) == 0);
    settle();
    CHECK(is_in_sight(last, inner) && is_in_sight(last, outer));
}

/* No picture can be as wide as this menu. The program is told so or not, but it does not hang,
 * and the next menu opens as always. */
static void check_menu_too_wide(void)
{
    static char text[TTI_TEXT_MOST + 1];
    int wide = tt_menu(window, "Wide");
    int menu = tt_menu(window, "Menu");
    int item;

    memset(text, 'W', sizeof text - 1);
    item = tt_menu_item(wide, text);
    tt_menu_item(menu, "Item");
    tt_show(window);
    settle();
    alarm(10); /* a fault would never end */
    key(window, TT_KEY_F1 + 9, 0);
    for (int i = 0; i < 5; i++)
        tt_wait(&event, 50);
    CHECK(tt_wait(&event, 50) == 0);
    /* It is there, no wider than the screen, and its rows end inside of it. */
    CHECK(tti_menu_window() >= 0);
    if (tti_menu_window() >= 0) {
        const tti_window *open = &tti_windows[tti_menu_window()];
        tti_rect row = tti_items[tti_items[open->item].first].rect;
        CHECK(open->picture.bits != NULL && open->width > 500 && open->width < 700);
        CHECK(row.x + row.width < open->width);
    }
    CHECK(tt_set_text(item, "Short") == 0);
    key(window, TT_KEY_ESCAPE, 0);
    settle();
    key(window, TT_KEY_F1 + 9, 0);
    settle();
    key(window, TT_KEY_ENTER, 0);
    CHECK(pressed() == item);
    alarm(0);
}

/* What is seen of a menu whose second row has this text and a shortcut, or none. */
static tti_picture picture_of(int item, const char *text, int has_shortcut)
{
    tti_picture copy = {0};
    const tti_window *open;

    CHECK(tt_set_text(item, text) == 0);
    CHECK(tt_set_key(item, 0, 0) == 0);
    if (has_shortcut)
        CHECK(tt_set_key(item, 's', TT_CTRL) == 0);
    settle();
    key(window, TT_KEY_F1 + 9, 0);
    settle();
    CHECK(tti_menu_window() >= 0);
    if (tti_menu_window() < 0)
        return copy;
    open = &tti_windows[tti_menu_window()];
    CHECK(open->picture.width <= 1280);
    CHECK(tti_picture_resize(&copy, open->picture.width, open->picture.height,
                             open->picture.scale) == 0);
    memcpy(copy.bits, open->picture.bits, (size_t)copy.stride * (size_t)copy.height);
    key(window, TT_KEY_ESCAPE, 0);
    settle();
    return copy;
}

static int picture_width_is(int item, const char *text, int width)
{
    tti_picture picture = picture_of(item, text, 1);
    int is_so = picture.width == width;

    tti_picture_free(&picture);
    return is_so;
}

/* A menu shows as much of a text as if somebody had written it so short by hand. */
static void check_cut(int item, const char *text, const char *seen, int has_shortcut)
{
    tti_picture cut = picture_of(item, text, has_shortcut);
    tti_picture by_hand = picture_of(item, seen, has_shortcut);

    CHECK(cut.bits != NULL && by_hand.bits != NULL);
    CHECK(cut.width == by_hand.width && cut.height == by_hand.height);
    if (cut.bits != NULL && by_hand.bits != NULL && cut.height == by_hand.height)
        CHECK(memcmp(cut.bits, by_hand.bits, (size_t)cut.stride * (size_t)cut.height) == 0);
    tti_picture_free(&cut);
    tti_picture_free(&by_hand);
}

#define DOTS "\xE2\x80\xA6"
#define W10 "WWWWWWWWWW"
#define W60 W10 W10 W10 W10 W10 W10
#define W70 W60 W10
static const char lithuanian[] =
    "Įrašyti žemėlapį į išorinę laikmeną, prieš ta"
    "i patikrinus, ar joje užtenka laisvos vietos ąčęėįšųūž";
#define LITHUANIAN_CUT \
    "Įrašyti žemėlapį į išorinę laikmeną, prieš ta" \
    "i patikrinus, ar joje užte" DOTS ""
#define LITHUANIAN_CUT_ALONE \
    "Įrašyti žemėlapį į išorinę laikmeną, prieš ta" \
    "i patikrinus, ar joje užtenka lais" DOTS ""

static void check_menu_cuts(void)
{
    static char text[4001];
    int menu = tt_menu(window, "Menu");
    int item;
    tti_picture fits, longer;

    tt_menu_item(menu, "Item");
    item = tt_menu_item(menu, "?");
    tt_show(window);
    settle();
    check_cut(item, lithuanian, LITHUANIAN_CUT, 1);
    check_cut(item, lithuanian, LITHUANIAN_CUT_ALONE, 0);
    memset(text, 'W', 4000);
    check_cut(item, text, W70 "W" DOTS, 1);
    /* 72 letters fit beside "Ctrl+S", and 80 without a shortcut. One more, and dots come.
     * That these two differ also proves that the comparison sees something. */
    for (int has_shortcut = 0; has_shortcut <= 1; has_shortcut++) {
        int letters = has_shortcut ? 72 : 80;
        text[letters] = '\0';
        fits = picture_of(item, text, has_shortcut);
        text[letters - 1] = 'M';
        longer = picture_of(item, text, has_shortcut); /* the last letter is really seen */
        CHECK(fits.width == longer.width);
        CHECK(memcmp(fits.bits, longer.bits, (size_t)fits.stride * (size_t)fits.height) != 0);
        tti_picture_free(&fits);
        tti_picture_free(&longer);
        memset(text, 'W', 4000);
        text[letters + 1] = '\0';
        check_cut(item, text, has_shortcut ? W70 "W" DOTS : W70 "WWWWWWWWW" DOTS, has_shortcut);
        memset(text, 'W', 4000);
    }
}

/* The same screen with twice the density has only 640 units, less than 80 letters need. */
static void check_menu_wider_than_screen(void)
{
    static char text[4001];
    int menu;
    int item;

    tt_quit();
    setenv("TT_SCALE", "2", 1);
    CHECK(tt_init(TT_API_1) == 0);
    window = tt_window("Together", 2);
    menu = tt_menu(window, "Menu");
    tt_menu_item(menu, "Item");
    item = tt_menu_item(menu, "?");
    tt_show(window);
    settle();
    memset(text, 'W', 4000);
    CHECK(picture_width_is(item, text, 1280));
    check_cut(item, text, W60 "WWWWWWW" DOTS, 1);
    setenv("TT_SCALE", "1", 1);
}

/* A field holds 10,000 bytes, and its end can be seen, too. */
static void check_full_field(void)
{
    static char text[10001];
    int field;

    memset(text, 'a', 9990);
    field = tt_field(window, text);
    CHECK(tt_set_focus(field) == 0 && tt_show(window) == 0);
    settle();
    tti_key(place_of(window), TTI_KEY_DOWN, 10, TT_KEY_END, 0, "", 0);
    settle();
    CHECK(item_of(field)->field->shift + item_of(field)->rect.width >= 9990 * 8);
}

static int is_pressed(int item)
{
    tt_event event;
    int count = 0;

    while (tt_wait(&event, 50) > 0)
        count += event.type == TT_EVENT_PRESS && event.item == item;
    return count == 1;
}

/* Escape closes a menu and takes back what was typed into a number. The user who wants to
 * stop a machine must not have to press it twice. */
static void check_stop_comes_first(void)
{
    static const int keys[] = {TT_KEY_ESCAPE, 's', ' ', TT_KEY_ENTER};
    int menu = tt_menu(window, "File");
    int stop, number, list, value;

    /* It has the same key, and comes first. */
    CHECK(tt_set_key(tt_menu_item(menu, "Stop"), TT_KEY_ESCAPE, 0) == 0);
    stop = tt_button(window, "Stop");
    number = tt_number(window, 0);
    list = list_of(window, 5);
    CHECK(tt_set_stop(stop, 1) == 0 && tt_set_key(stop, TT_KEY_ESCAPE, 0) == 0);
    for (int i = 1; i < 4; i++)
        CHECK(tt_set_key(stop, keys[i], 0) == 0);
    CHECK(tt_set_focus(number) == 0 && tt_show(window) == 0);
    settle();

    tti_key(place_of(window), TTI_KEY_DOWN, 10, '7', 0, "7", 0);
    tti_key(place_of(window), TTI_KEY_DOWN, 9, TT_KEY_ESCAPE, 0, "", 0);
    CHECK(is_pressed(stop) && tt_value(number, &value) == 0 && value == 0);

    for (int i = 0; i < 4; i++) {
        CHECK(tti_menu_open_for(place_of(window), 0));
        settle();
        CHECK(tti_menu_window() >= 0);
        tti_key(place_of(window), TTI_KEY_DOWN, 9, keys[i], 0, "", 0);
        CHECK(tti_menu_window() < 0 && is_pressed(stop));
    }

    point(TTI_PRESS, list);
    point(TTI_RELEASE, list);
    settle();
    CHECK(tti_menu_window() >= 0);
    point(TTI_PRESS, stop);
    point(TTI_RELEASE, stop);
    CHECK(tti_menu_window() < 0 && is_pressed(stop));

    /* All other buttons still wait their turn. */
    CHECK(tt_set_stop(stop, 0) == 0 && tti_menu_open_for(place_of(window), 0));
    settle();
    tti_key(place_of(window), TTI_KEY_DOWN, 9, TT_KEY_ESCAPE, 0, "", 0);
    CHECK(tti_menu_window() < 0 && !is_pressed(stop));
}

static const tti_carrier *true_server;
static int restless; /* the window */
static int press_in; /* A button is pressed in so many looks at the server. 0: never */

static int receive_another_size(void)
{
    static int turn;
    int result = true_server->receive();

    turn = !turn;
    tti_window_resized(restless, 700, turn ? 600 : 660, 1);
    if (press_in > 0 && --press_in == 0)
        tti_event_add(&(tt_event){.type = TT_EVENT_PRESS, .window = window});
    return result;
}

/* A program with its own loop looks at the descriptors to know whether it is needed again. */
static int is_bell_ringing(void)
{
    struct pollfd found[8];
    int descriptors[8];
    int count = tt_descriptors(descriptors, 8);
    int rings = 0;

    for (int i = 0; i < count; i++)
        found[i] = (struct pollfd){descriptors[i], POLLIN, 0};
    CHECK(count > 0 && count <= 8 && poll(found, (nfds_t)count, 0) >= 0);
    for (int i = 0; i < count; i++)
        rings |= descriptors[i] != true_server->descriptor() && found[i].revents != 0;
    return rings;
}

/* Sway can ask for two sizes by turns, for ever. Then something is left to draw all the time,
 * and still a wait ends in time and hears what else happens. */
static void check_waits(void)
{
    int ends[2];

    CHECK(tt_wait(&event, 0) == 0);
    CHECK(is_bell_ringing());
    CHECK(tt_wait(&event, 30) == 0);
    CHECK(tt_wake() == 0);
    CHECK(tt_wait(&event, -1) == 1 && event.type == TT_EVENT_WAKE);
    CHECK(pipe(ends) == 0 && write(ends[1], "x", 1) == 1);
    CHECK(tt_watch(ends[0]) == 0);
    CHECK(tt_wait(&event, -1) == 1 && event.type == TT_EVENT_DESCRIPTOR);
    CHECK(tt_unwatch(ends[0]) == 0);
    close(ends[0]);
    close(ends[1]);
}

/* A file is read meanwhile, and whoever wakes the program need not wait for its end. */
static void check_file_comes(int area)
{
    static const char line[] = "some words in a line\n";
    FILE *file = tmpfile();

    CHECK(file != NULL);
    if (file == NULL)
        return;
    for (int i = 0; i < 200000; i++)
        CHECK(fputs(line, file) >= 0);
    CHECK(fflush(file) == 0 && fseek(file, 0, SEEK_SET) == 0);
    CHECK(tt_read_text(area, dup(fileno(file))) == 0);
    CHECK(tt_wake() == 0);
    while (tt_wait(&event, -1) == 1 && event.type != TT_EVENT_WAKE)
        CHECK(event.type != TT_EVENT_LOADED);
    while (tt_wait(&event, -1) == 1 && event.type != TT_EVENT_LOADED)
        ;
    CHECK(event.type == TT_EVENT_LOADED && event.item == area);
    fclose(file);
}

#ifdef TWOTONE_CUPS
/* The program takes a print back while the library has something to say about it. */
static void check_print_taken_back(const tti_carrier *carrier)
{
    int print = tt_print(window, "notes", 0);

    CHECK(print > 0);
    restless = place_of(print);
    tti_server = carrier;
    press_in = 9; /* so late that the print goes on in the same round */
    CHECK(tt_wait(&event, -1) == 1 && event.type == TT_EVENT_PRESS);
    tti_server = true_server;
    CHECK(tt_close(print) == 0);
    while (tt_wait(&event, 0) == 1)
        CHECK(event.item != print);
}

/* The same as for the program's own window, with the one for printing. */
static void check_print_window(const tti_carrier *carrier, int area)
{
    check_print_taken_back(carrier);
    check_file_comes(area);
    settle();
    restless = place_of(tt_print(window, "notes", 0));
    CHECK(restless >= 0);
    settle();
    tti_server = carrier;
    check_waits();
    tti_server = true_server;
}
#else
static void check_print_window(const tti_carrier *carrier, int area)
{
    (void)carrier;
    (void)area;
    CHECK(tt_print(window, "notes", 0) == TT_ERROR_NOT_SUPPORTED);
}
#endif

/* The preview in the window for printing hears of every new size. Those events are only for the
 * library: the program gets none of them. */
static void check_two_sizes_by_turns(void)
{
    int area = tt_area(window, "");
    tti_carrier carrier;

    CHECK(tt_show(window) == 0);
    settle();
    true_server = tti_server;
    carrier = *tti_server;
    carrier.receive = receive_another_size;
    alarm(60); /* it did not come back at all */
    restless = place_of(window);
    tti_server = &carrier;
    check_waits();
    check_file_comes(area);
    tti_server = true_server;
    settle();
    check_print_window(&carrier, area);
    alarm(0);
    settle();
    /* Sway, after so many sizes, can still be about to name others of its own. */
    if (getenv("TEST_WAYLAND") == NULL)
        CHECK(is_drawn_completely());
}

int main(void)
{
    static void (*const checks[])(void) = {
        check_open_list, check_list_follows, check_options_reached, check_many_keys,
        check_touched_slider, check_disabled_while_held, check_areas_in_each_other,
        check_enter_in_dialog, check_no_event_lost, check_page_closes, check_high_area,
        check_long_words, check_frame_of_list, check_list_wider_than_screen, check_sizes,
        check_sight_in_both, check_too_small, check_frame_of_area, check_menu_too_wide,
        check_menu_cuts, check_menu_wider_than_screen, check_stop_comes_first,
        check_full_field, check_two_sizes_by_turns};

    setenv("TT_SCALE", "1", 1);
    for (size_t i = 0; i < sizeof checks / sizeof *checks; i++) {
        CHECK(tt_init(TT_API_1) == 0);
        window = tt_window("Together", 2);
        checks[i]();
        tt_quit();
    }
    return CHECK_RESULT();
}
