/* Checkboxes, options, drop-down lists, sliders and progress bars. */
#include "menu.h"
#include "user.h"

static const tti_item *item_of(int handle) { return &tti_items[tti_item_find(handle)]; }

static int value_of(int item)
{
    int value = -99;

    CHECK(tt_value(item, &value) == 0);
    return value;
}

/* The last item that the user changed, or 0. count says how many events there were. */
static int changes;
static int changed(void)
{
    int item = 0;

    changes = 0;
    while (tt_wait(&event, 0) > 0) {
        if (event.type == TT_EVENT_CHANGE) {
            item = event.item;
            changes++;
        }
    }
    return item;
}

static void pointer(int place, int what, int x, int y) { tti_pointer(place, what, x, y, 0); }

static void click(int place, int x, int y)
{
    pointer(place, TTI_PRESS, x, y);
    pointer(place, TTI_RELEASE, x, y);
}

static int middle_x(tti_rect rect) { return rect.x + rect.width / 2; }
static int middle_y(tti_rect rect) { return rect.y + rect.height / 2; }

static void check_wrong_calls(void)
{
    int window, options, list, slider, progress, check, label, value;

    CHECK(tt_check(1, "a") == TT_ERROR_NOT_STARTED && tt_options(1, 1) == TT_ERROR_NOT_STARTED);
    CHECK(tt_dropdown(1) == TT_ERROR_NOT_STARTED && tt_slider(1) == TT_ERROR_NOT_STARTED);
    CHECK(tt_progress(1) == TT_ERROR_NOT_STARTED && tt_add(1, "a") == TT_ERROR_NOT_STARTED);
    CHECK(tt_clear(1) == TT_ERROR_NOT_STARTED);
    CHECK(tt_set_entry_enabled(1, 0, 0) == TT_ERROR_NOT_STARTED);
    CHECK(tt_set_range(1, 0, 1, 1) == TT_ERROR_NOT_STARTED);
    CHECK(tt_init(TT_API_1) == 0);
    window = tt_window("Wrong", 2);
    check = tt_check(window, "Check");
    options = tt_options(window, 2);
    list = tt_dropdown(window);
    slider = tt_slider(window);
    progress = tt_progress(window);
    label = tt_label(window, "Label");
    CHECK(check > 0 && options > 0 && list > 0 && slider > 0 && progress > 0);
    CHECK(tt_options(window, 0) == TT_ERROR_VALUE && tt_options(window, 65) == TT_ERROR_VALUE);
    CHECK(tt_options(check, 1) == TT_ERROR_HANDLE && tt_dropdown(list) == TT_ERROR_HANDLE);
    CHECK(tt_check(window, NULL) == TT_ERROR_VALUE);
    CHECK(tt_add(check, "a") == TT_ERROR_HANDLE && tt_add(window, "a") == TT_ERROR_HANDLE);
    CHECK(tt_add(list, NULL) == TT_ERROR_VALUE && tt_clear(slider) == TT_ERROR_HANDLE);
    CHECK(value_of(list) == -1 && value_of(options) == -1 && value_of(check) == 0);
    CHECK(tt_set_value(list, 0) == TT_ERROR_VALUE); /* it is empty */
    CHECK(tt_add(list, "a") == 0 && tt_add(list, "") == 1 && tt_add(options, "x") == 0);
    CHECK(tt_set_value(list, 1) == 0 && tt_set_value(list, 2) == TT_ERROR_VALUE);
    CHECK(tt_set_value(list, -1) == 0 && tt_set_value(list, -2) == TT_ERROR_VALUE);
    CHECK(tt_set_value(check, 2) == TT_ERROR_VALUE && tt_set_value(check, -1) == TT_ERROR_VALUE);
    CHECK(tt_set_value(label, 0) == TT_ERROR_HANDLE && tt_value(label, &value) == TT_ERROR_HANDLE);
    CHECK(tt_set_entry_enabled(list, 2, 0) == TT_ERROR_VALUE);
    CHECK(tt_set_entry_enabled(list, -1, 0) == TT_ERROR_VALUE);
    CHECK(tt_set_entry_enabled(slider, 0, 0) == TT_ERROR_HANDLE);
    CHECK(tt_set_text(list, "a") == TT_ERROR_HANDLE && tt_set_text(slider, "") == TT_ERROR_HANDLE);
    CHECK(tt_set_text(check, "Other") == 0);
    CHECK(tt_set_range(slider, 2, 1, 1) == TT_ERROR_VALUE);
    CHECK(tt_set_range(slider, 0, 1, 0) == TT_ERROR_VALUE);
    CHECK(tt_set_range(progress, 1, 5, 1) == TT_ERROR_VALUE);
    CHECK(tt_set_range(list, 0, 5, 1) == TT_ERROR_HANDLE);
    CHECK(value_of(slider) == 0 && tt_set_value(slider, 101) == TT_ERROR_VALUE);
    CHECK(tt_set_range(slider, INT32_MIN, INT32_MAX, INT32_MAX) == 0);
    CHECK(tt_set_value(slider, INT32_MIN) == 0 && tt_set_value(slider, INT32_MAX) == 0);
    CHECK(tt_set_range(slider, -5, 7, 3) == 0 && value_of(slider) == 7);
    CHECK(tt_set_value(progress, -1) == 0 && tt_set_value(progress, -2) == TT_ERROR_VALUE);
    CHECK(tt_set_enabled(progress, 0) == TT_ERROR_HANDLE);
    CHECK(tt_set_stop(check, 1) == TT_ERROR_HANDLE);
    CHECK(tt_clear(list) == 0 && value_of(list) == -1 && tt_add(list, "b") == 0);
    CHECK(changed() == 0); /* nothing of that was the user */
    CHECK(tt_close(window) == 0);
}

static void check_checkbox(void)
{
    int window = tt_window("Checkbox", 2);
    int check = tt_check(window, "Coolant");
    int off = tt_check(window, "Disabled");
    int place = place_of(window);
    tti_rect rect;

    CHECK(tt_set_enabled(off, 0) == 0 && tt_set_key(check, 'c', TT_CTRL) == 0);
    CHECK(tt_show(window) == 0);
    settle();
    point(TTI_PRESS, check);
    CHECK(state(check) & TTI_PRESSED);
    point(TTI_RELEASE, check);
    CHECK(pressed() == 0 && value_of(check) == 1); /* it changes, and is not pressed */
    CHECK(tt_set_value(check, 0) == 0);
    rect = item_of(check)->rect;
    click(place, rect.x + 60, rect.y + 5); /* the text counts, too */
    CHECK(value_of(check) == 1 && changed() == check && changes == 1);
    click(place, rect.x + 5, rect.y - 4); /* and the space around it */
    CHECK(value_of(check) == 0 && changed() == check);
    pointer(place, TTI_PRESS, rect.x + 5, rect.y + 5);
    CHECK(value_of(check) == 0);
    pointer(place, TTI_RELEASE, rect.x + 5, rect.y + 100); /* let go elsewhere */
    CHECK(value_of(check) == 0 && changed() == 0);
    rect = item_of(off)->rect;
    click(place, rect.x + 5, rect.y + 5);
    CHECK(value_of(off) == 0 && changed() == 0);
    key(window, 'c', TT_CTRL);
    CHECK(value_of(check) == 1 && changed() == check);
    key(window, TT_KEY_TAB, 0);
    key(window, ' ', 0);
    CHECK(value_of(check) == 0 && changed() == check);
    key(window, TT_KEY_TAB, 0);
    CHECK(has_frame(check)); /* the other one is passed over */
    CHECK(tt_close(window) == 0);
}

static void check_options(void)
{
    int window = tt_window("Options", 2);
    int button = tt_button(window, "Before");
    int options = tt_options(window, 2);
    int after = tt_button(window, "After");
    int place = place_of(window);
    tti_rect rect;

    for (int i = 0; i < 6; i++)
        CHECK(tt_add(options, "One of them") == i);
    CHECK(tt_set_entry_enabled(options, 2, 0) == 0);
    CHECK(tt_show(window) == 0);
    settle();
    rect = tti_layout_option(item_of(options), 3);
    CHECK(rect.x > tti_layout_option(item_of(options), 2).x && rect.y > item_of(options)->rect.y);
    click(place, rect.x + 3, rect.y + 3);
    CHECK(value_of(options) == 3 && changed() == options && changes == 1);
    click(place, rect.x + 3, rect.y + 3); /* it is chosen already */
    CHECK(value_of(options) == 3 && changed() == 0);
    rect = tti_layout_option(item_of(options), 2);
    click(place, rect.x + 3, rect.y + 3);
    CHECK(value_of(options) == 3 && changed() == 0);
    /* Pressed on one and let go over another one. */
    pointer(place, TTI_PRESS, rect.x + 3, tti_layout_option(item_of(options), 4).y + 3);
    pointer(place, TTI_RELEASE, rect.x + 3, tti_layout_option(item_of(options), 0).y + 3);
    CHECK(value_of(options) == 3 && changed() == 0);

    /* The keyboard comes to the chosen one, passes the disabled one, and changes
     * nothing on its way. */
    key(window, TT_KEY_TAB, 0);
    key(window, TT_KEY_TAB, 1);
    CHECK(has_frame(options) && item_of(options)->cursor == 3);
    key(window, TT_KEY_LEFT, 0);
    CHECK(has_frame(options) && item_of(options)->cursor == 1); /* on to the row above */
    CHECK(tt_set_value(options, 4) == 0);
    key(window, TT_KEY_TAB, 1);
    while (!has_frame(options))
        key(window, TT_KEY_TAB, 0);
    CHECK(item_of(options)->cursor == 4);
    key(window, TT_KEY_UP, 0);
    CHECK(item_of(options)->cursor == 0 && value_of(options) == 4);
    key(window, TT_KEY_RIGHT, 0);
    CHECK(item_of(options)->cursor == 1);
    CHECK(changed() == 0 && value_of(options) == 4);
    key(window, ' ', 0);
    CHECK(value_of(options) == 1 && changed() == options);
    key(window, TT_KEY_UP, 0);
    CHECK(has_frame(button) && value_of(options) == 1);
    CHECK(tt_set_value(options, 5) == 0);
    key(window, TT_KEY_DOWN, 0);
    CHECK(has_frame(options) && item_of(options)->cursor == 5);
    key(window, TT_KEY_DOWN, 0);
    CHECK(has_frame(after));

    for (int i = 0; i < 6; i++)
        CHECK(tt_set_entry_enabled(options, i, 0) == 0);
    key(window, TT_KEY_UP, 0);
    CHECK(has_frame(button)); /* nothing left to choose */
    /* The one that is held goes away. The next one has come to its place. */
    for (int i = 0; i < 6; i++)
        CHECK(tt_set_entry_enabled(options, i, 1) == 0);
    rect = tti_layout_option(item_of(options), 0);
    changed();
    pointer(place, TTI_PRESS, rect.x + 3, rect.y + 3);
    CHECK(tt_remove(options, 0) == 0);
    pointer(place, TTI_RELEASE, rect.x + 3, rect.y + 3);
    CHECK(value_of(options) == 4 && changed() == 0);
    CHECK(tt_clear(options) == 0);
    settle();
    CHECK(value_of(options) == -1);
    CHECK(tt_close(window) == 0);
}

static int selected_row(int list)
{
    for (int i = 0; i < item_of(list)->entries->count; i++)
        if (tti_menu_row_state(i) & TTI_PRESSED)
            return i;
    return -1;
}

static void open_with_keyboard(int window, int list)
{
    while (!has_frame(list))
        key(window, TT_KEY_TAB, 0);
    key(window, ' ', 0);
    settle();
    CHECK(tti_menu_window() >= 0);
}

static void check_dropdown_keys(int window, int list)
{
    open_with_keyboard(window, list);
    CHECK(selected_row(list) == 0); /* nothing was chosen before */
    key(window, TT_KEY_DOWN, 0);
    CHECK(selected_row(list) == 2 && value_of(list) == -1); /* 1 is disabled */
    key(window, TT_KEY_ESCAPE, 0);
    settle();
    CHECK(tti_menu_window() < 0 && value_of(list) == -1 && has_frame(list));

    open_with_keyboard(window, list);
    key(window, 'S', TT_SHIFT); /* "seven" */
    CHECK(selected_row(list) == 7);
    key(window, 's', 0);
    CHECK(selected_row(list) == 7);
    key(window, TT_KEY_END, 0);
    settle();
    CHECK(selected_row(list) == 24);
    CHECK(item_of(list)->offset == 15 * TTI_ROW_HEIGHT); /* so that it can be seen */
    key(window, TT_KEY_PAGE_UP, 0);
    CHECK(selected_row(list) == 15);
    key(window, TT_KEY_ENTER, 0);
    CHECK(tti_menu_window() < 0 && value_of(list) == 15 && changed() == list && changes == 1);

    open_with_keyboard(window, list);
    CHECK(selected_row(list) == 15); /* starts with the chosen one */
    key(window, TT_KEY_PAGE_DOWN, 0);
    key(window, TT_KEY_PAGE_DOWN, 0);
    CHECK(selected_row(list) == 24); /* stops there */
    key(window, TT_KEY_HOME, 0);
    settle();
    CHECK(selected_row(list) == 0 && item_of(list)->offset == 0);
    key(window, TT_KEY_LEFT, 0); /* means nothing in a list */
    CHECK(tti_menu_window() >= 0 && selected_row(list) == 0);
    key(window, TT_KEY_ESCAPE, 0);
}

static void check_dropdown_pointer(int window, int list)
{
    int place = place_of(window);
    tti_rect field = item_of(list)->rect;
    tti_rect bar, row;
    int popup;

    click(place, field.x + 5, field.y + 5);
    settle();
    popup = tti_menu_window();
    CHECK(popup >= 0 && value_of(list) == 15 && selected_row(list) == 15);
    CHECK(tti_windows[popup].width == field.width + TTI_WINDOW_SHADOW);
    CHECK(tti_windows[popup].height == TTI_ROWS_MOST * TTI_ROW_HEIGHT + 7);
    /* The handle goes to the upper end, and nothing is chosen by that. */
    bar = tti_layout_scroll_bar(item_of(list));
    row = tti_scroll_handle(
        bar, (tti_scrolled){item_of(list)->offset, item_of(list)->seen, item_of(list)->content, 0});
    pointer(popup, TTI_PRESS, middle_x(row), middle_y(row));
    pointer(popup, TTI_MOVE, middle_x(row) - 100, -500);
    pointer(popup, TTI_RELEASE, middle_x(row) - 100, 20);
    CHECK(tti_menu_window() == popup && item_of(list)->offset == 0 && value_of(list) == 15);
    tti_wheel(popup, 10, 10, 2 * TTI_ROW_HEIGHT, 0);
    settle();
    CHECK(item_of(list)->offset == 2 * TTI_ROW_HEIGHT);
    row = tti_layout_row(item_of(list), 3);
    pointer(popup, TTI_MOVE, middle_x(row), middle_y(row));
    CHECK(selected_row(list) == 3);
    click(popup, middle_x(row), middle_y(row));
    CHECK(tti_menu_window() < 0 && value_of(list) == 3 && changed() == list);

    /* A disabled row, the field again, and somewhere else. */
    click(place, field.x + 5, field.y + 5);
    popup = tti_menu_window();
    CHECK(popup >= 0);
    tti_wheel(popup, 10, 10, -10000, 0);
    settle();
    row = tti_layout_row(item_of(list), 1);
    click(popup, middle_x(row), middle_y(row));
    CHECK(tti_menu_window() == popup && value_of(list) == 3);
    click(place, field.x + 5, field.y + 5);
    CHECK(tti_menu_window() < 0 && value_of(list) == 3 && changed() == 0);
    click(place, field.x + 5, field.y + 5);
    click(place, 1, tti_windows[place].height - 1);
    CHECK(tti_menu_window() < 0 && value_of(list) == 3);
}

/* Black pixels in this part of the open list. */
static int ink_in(int popup, tti_rect rect)
{
    const tti_picture *picture = &tti_windows[popup].picture;
    tti_rect pixels = tti_picture_pixels(picture, rect);
    int count = 0;

    for (int y = pixels.y; y < pixels.y + pixels.height; y++)
        for (int x = pixels.x; x < pixels.x + pixels.width; x++)
            count += picture->bits[(size_t)y * (size_t)picture->stride + (size_t)x / 8] >>
                         (x % 8) & 1;
    return count;
}

/* A text at the right of an entry, and a line above one. */
static void check_dropdown_groups(void)
{
    int window = tt_window("Groups", 2);
    int list = tt_dropdown(window);
    int options = tt_options(window, 1);
    char text[20];
    tti_rect rows[3];
    int popup;

    for (int i = 0; i < 3; i++)
        CHECK(tt_add(list, "entry") == i);
    CHECK(tt_add(options, "one") == 0);
    CHECK(tt_set_cell(list, 1, 1, "usual") == 0 && tt_set_cell(list, 1, 2, "x") == TT_ERROR_VALUE);
    CHECK(tt_cell(list, 1, 1, text, sizeof text) == 5 && strcmp(text, "usual") == 0);
    CHECK(tt_set_cell(options, 0, 1, "x") == TT_ERROR_VALUE);
    CHECK(tt_set_entry_line(list, 2, 1) == 0 && tt_set_entry_line(list, 3, 1) == TT_ERROR_VALUE);
    CHECK(tt_set_entry_line(options, 0, 1) == TT_ERROR_HANDLE);
    CHECK(tt_show(window) == 0);
    settle();
    open_with_keyboard(window, list);
    settle();
    popup = tti_menu_window();
    CHECK(popup >= 0);
    for (int i = 0; i < 3; i++) {
        rows[i] = tti_layout_row(item_of(list), i);
        rows[i].x += rows[i].width / 2;
        rows[i].width /= 2;
    }
    if (popup >= 0) {
        CHECK(ink_in(popup, rows[1]) > 50);
        rows[2].height = TTI_BORDER;
        CHECK(ink_in(popup, rows[2]) >= rows[2].width / 2);
        rows[1].height = TTI_BORDER;
        CHECK(ink_in(popup, rows[1]) == 0);
    }
    CHECK(tt_close(window) == 0);
}

static int middle_of(tti_rect rect) { return rect.y + rect.height / 2; }

static int end_of(tti_rect rect) { return rect.x + rect.width; }

/* "( ) At [22:30]" */
static void check_item_behind_option(void)
{
    int window = tt_window("Behind", 2);
    int options = tt_options(window, 2);
    int field = tt_field(window, "22:30");
    int below = tt_label(window, "below");
    int row = tt_options(window, 3);
    int number = tt_number(window, 0);
    int grid = tt_grid(window, 2);
    int far = tt_field(grid, "");
    const char *const texts[] = {"Now", "Tonight, after 18:00", "At", "At the weekend", "Then"};
    tti_rect first, place, next;

    for (int i = 0; i < 5; i++)
        CHECK(tt_add(options, texts[i]) == i);
    for (int i = 0; i < 3; i++)
        CHECK(tt_add(row, texts[2 * i]) == i);
    CHECK(tt_set_entry_item(options, 4, field) == 0 && tt_set_entry_item(row, 1, number) == 0);
    CHECK(tt_set_entry_item(options, 5, field) == TT_ERROR_VALUE);
    CHECK(tt_set_entry_item(options, 0, below) == TT_ERROR_HANDLE);
    CHECK(tt_set_entry_item(field, 0, number) == TT_ERROR_HANDLE);
    CHECK(tt_set_entry_item(options, 0, far) == TT_ERROR_VALUE);
    CHECK(tt_show(window) == 0);
    settle();

    /* In columns: all are as wide as the widest, and the last row is higher. */
    first = tti_layout_option(item_of(options), 0);
    next = tti_layout_option(item_of(options), 1);
    CHECK(next.x == end_of(first) + 2 * TTI_GAP && next.y == first.y);
    next = tti_layout_option(item_of(options), 4);
    place = item_of(field)->rect;
    CHECK(place.x == end_of(next) + TTI_GAP && next.width < first.width);
    CHECK(middle_of(place) == middle_of(next) && place.height == TTI_FIELD_HEIGHT);
    CHECK(place.y >= tti_layout_option(item_of(options), 3).y + TTI_CHECK_HEIGHT);
    CHECK(place.y + place.height + TTI_GAP == item_of(below)->rect.y);

    /* In one row, each is as wide as it is, and nothing lies over the next one. */
    first = tti_layout_option(item_of(row), 1);
    next = tti_layout_option(item_of(row), 2);
    place = item_of(number)->rect;
    CHECK(place.x == end_of(first) + TTI_GAP && next.x == end_of(place) + 2 * TTI_GAP);
    CHECK(end_of(next) <= end_of(item_of(row)->rect));

    /* A click into the field does not choose the option, and one on its text does. */
    place = item_of(field)->rect;
    click(place_of(window), place.x + 20, middle_of(place));
    CHECK(value_of(options) == -1 && changed() == 0);
    next = tti_layout_option(item_of(options), 4);
    click(place_of(window), end_of(next) - 2, middle_of(next));
    CHECK(value_of(options) == 4 && changed() == options);

    /* In another place, and then behind other options: these are as high as before. */
    CHECK(tt_set_entry_item(options, 0, field) == 0);
    settle();
    CHECK(middle_of(item_of(field)->rect) == middle_of(tti_layout_option(item_of(options), 0)));
    CHECK(tti_layout_option(item_of(options), 1).x >= end_of(item_of(field)->rect) + 2 * TTI_GAP);
    CHECK(tt_set_entry_item(row, 0, field) == 0);
    settle();
    CHECK(item_of(options)->rect.height == 3 * TTI_CHECK_HEIGHT + 2 * TTI_GAP);
    CHECK(item_of(number)->rect.width > item_of(number)->need_width); /* a cell of its own */

    /* Their entry is gone, and then all are. */
    CHECK(tt_remove(row, 2) == 0 && tt_remove(row, 1) == 0 && tt_remove(row, 0) == 0);
    settle();
    CHECK(item_of(field)->rect.x == item_of(row)->rect.x && item_of(field)->rect.width > 0);
    CHECK(tt_close(window) == 0);
}

static void check_dropdown(void)
{
    int window = tt_window("Drop-down", 2);
    int list = tt_dropdown(window);
    int pages, first;

    for (int i = 0; i < 25; i++)
        CHECK(tt_add(list, i == 7 ? "seven" : "entry") == i);
    CHECK(tt_set_entry_enabled(list, 1, 0) == 0);
    CHECK(tt_show(window) == 0);
    settle();
    check_dropdown_keys(window, list);
    check_dropdown_pointer(window, list);

    /* The program changes it while it is open. */
    open_with_keyboard(window, list);
    CHECK(tt_add(list, "a much longer entry than all the others") == 25);
    settle();
    CHECK(tti_menu_window() >= 0);
    CHECK(tt_clear(list) == 0);
    settle();
    CHECK(tti_menu_window() < 0 && value_of(list) == -1);
    key(window, ' ', 0);
    CHECK(tti_menu_window() < 0); /* there is nothing to open */
    CHECK(tt_add(list, "one") == 0);
    open_with_keyboard(window, list);
    CHECK(tt_set_enabled(list, 0) == 0);
    CHECK(tti_menu_window() < 0);

    pages = tt_pages(window);
    first = tt_page(pages, "First");
    tt_page(pages, "Second");
    list = tt_dropdown(first);
    CHECK(tt_add(list, "one") == 0);
    settle();
    open_with_keyboard(window, list);
    CHECK(tt_set_value(pages, 1) == 0); /* it goes away under the open list */
    CHECK(tti_menu_window() < 0);
    CHECK(tt_set_value(pages, 0) == 0);
    settle();
    open_with_keyboard(window, list);
    CHECK(tt_close(window) == 0);
    CHECK(tti_menu_window() < 0);
}

static void check_slider(void)
{
    int window = tt_window("Slider", 2);
    int slider = tt_slider(window);
    int button = tt_button(window, "Button");
    int place = place_of(window);
    tti_rect rect, handle;
    int y;

    CHECK(tt_set_range(slider, 10, 200, 5) == 0 && value_of(slider) == 10);
    CHECK(tt_set_size(slider, 400, 0) == 0);
    CHECK(tt_show(window) == 0);
    settle();
    rect = item_of(slider)->rect;
    y = middle_y(rect);
    CHECK(rect.width >= 400 && rect.height == TTI_FIELD_HEIGHT);
    /* A click far away does not jump there. */
    click(place, rect.x + rect.width - 1, y);
    CHECK(value_of(slider) == 30 && changed() == slider);
    click(place, rect.x + rect.width - 1, y);
    CHECK(value_of(slider) == 50);
    click(place, rect.x, y);
    CHECK(value_of(slider) == 30);
    CHECK(tt_set_value(slider, 100) == 0);
    (void)changed();
    /* The handle does not move when it is only touched, also beside its middle. */
    handle = tti_slider_handle(rect, (tti_measure){10, 200, 100});
    pointer(place, TTI_PRESS, handle.x + 2, y);
    pointer(place, TTI_MOVE, handle.x + 2, y + 3);
    CHECK(value_of(slider) == 100 && changed() == 0);
    for (int x = handle.x; x < rect.x + rect.width + 100; x += 7)
        pointer(place, TTI_MOVE, x, y - 200);
    CHECK(value_of(slider) == 200 && changed() == slider && changes == 1);
    pointer(place, TTI_MOVE, handle.x - 20, y);
    CHECK(value_of(slider) < 100 && value_of(slider) > 80 && value_of(slider) % 5 == 0);
    pointer(place, TTI_RELEASE, handle.x - 20, y);
    pointer(place, TTI_MOVE, rect.x, y);
    CHECK(value_of(slider) > 80);
    /* Taken away while it is held. */
    handle = tti_slider_handle(rect, (tti_measure){10, 200, value_of(slider)});
    pointer(place, TTI_PRESS, middle_x(handle), y);
    CHECK(tt_set_enabled(slider, 0) == 0);
    pointer(place, TTI_MOVE, rect.x, y);
    CHECK(value_of(slider) > 80);
    CHECK(tt_set_enabled(slider, 1) == 0);
    tti_wheel(place, middle_x(handle), y, 600, 0);
    CHECK(value_of(slider) > 80);
    (void)changed();

    CHECK(tt_set_value(slider, 100) == 0);
    key(window, TT_KEY_RIGHT, 0); /* the first key only shows where the focus is */
    while (!has_frame(slider))
        key(window, TT_KEY_TAB, 0);
    CHECK(tt_set_value(slider, 100) == 0);
    key(window, TT_KEY_RIGHT, 0);
    CHECK(value_of(slider) == 105 && changed() == slider);
    key(window, TT_KEY_LEFT, 0);
    key(window, TT_KEY_LEFT, 0);
    CHECK(value_of(slider) == 95);
    key(window, TT_KEY_END, 0);
    key(window, TT_KEY_RIGHT, 0);
    CHECK(value_of(slider) == 200);
    key(window, TT_KEY_HOME, 0);
    CHECK(value_of(slider) == 10);
    key(window, TT_KEY_DOWN, 0);
    CHECK(has_frame(button) && value_of(slider) == 10);
    /* The widest range there is. */
    CHECK(tt_set_range(slider, INT32_MIN, INT32_MAX, 1) == 0 && tt_set_value(slider, 0) == 0);
    settle();
    click(place, rect.x + rect.width - 1, y);
    CHECK(value_of(slider) == 429496729);
    CHECK(tt_close(window) == 0);
}

/* What is drawn: a bar that grows, and a block that moves only when it is told to. */
static void check_progress(void)
{
    int window = tt_window("Progress", 2);
    int progress = tt_progress(window);
    int before;

    CHECK(tt_set_range(progress, 0, 7000000, 1) == 0 && tt_set_value(progress, 6999999) == 0);
    CHECK(tt_show(window) == 0);
    settle();
    CHECK(tti_windows_waiting() == 0);
    CHECK(tt_set_value(progress, 6999999) == 0 && tti_windows_waiting() == 0);
    CHECK(tt_set_value(progress, -1) == 0 && tti_windows_waiting() == 1);
    before = item_of(progress)->block;
    settle();
    CHECK(item_of(progress)->block == before);
    CHECK(tt_set_value(progress, -1) == 0 && item_of(progress)->block == before + 1);
    CHECK(tt_close(window) == 0);
}

int main(void)
{
    check_wrong_calls();
    check_checkbox();
    check_options();
    check_dropdown();
    check_dropdown_groups();
    check_item_behind_option();
    check_slider();
    check_progress();
    tt_quit();
    return CHECK_RESULT();
}
