/* Labels, panels, weights, pages, scrolled areas, dialogs and the age of events. */
#include "tabs.h"
#include "event.h"
#include "user.h"

static const tti_item *item_of(int handle) { return &tti_items[tti_item_find(handle)]; }
static tti_rect rect_of(int handle) { return item_of(handle)->rect; }

/* As if the server had given the window this size. */
static void resize(int window, int width, int height)
{
    tti_window_resized(place_of(window), width, height, 1);
    tti_windows_update();
}

static int changed(void)
{
    int item = 0;

    while (tt_wait(&event, 0) > 0)
        if (event.type == TT_EVENT_CHANGE)
            item = event.item;
    return item;
}

static void click(int window, int x, int y)
{
    tti_pointer(place_of(window), TTI_PRESS, x, y, 0);
    tti_pointer(place_of(window), TTI_RELEASE, x, y, 0);
}

static void check_wrong_calls(void)
{
    int window, grid, panel, pages, page, button, label, value = 7;

    CHECK(tt_label(1, "a") == TT_ERROR_NOT_STARTED);
    CHECK(tt_dialog(1, "a") == TT_ERROR_NOT_STARTED);
    CHECK(tt_tool_window(1, "a") == TT_ERROR_NOT_STARTED);
    CHECK(tt_value(1, &value) == TT_ERROR_NOT_STARTED);
    CHECK(tt_init(TT_API_1) == 0);
    window = tt_window("Wrong", 2);
    grid = tt_grid(window, 2);
    panel = tt_panel(window, "Panel");
    pages = tt_pages(panel);
    page = tt_page(pages, "Page");
    button = tt_button(page, "Button");
    label = tt_label(grid, "Label");
    CHECK(window > 0 && grid > 0 && panel > 0 && pages > 0 && page > 0 && button > 0);
    CHECK(tt_button(pages, "a") == TT_ERROR_HANDLE); /* only pages go there */
    CHECK(tt_page(panel, "a") == TT_ERROR_HANDLE);
    CHECK(tt_button(label, "a") == TT_ERROR_HANDLE);
    CHECK(tt_panel(window, NULL) == TT_ERROR_VALUE);
    CHECK(tt_label(window, NULL) == TT_ERROR_VALUE);
    CHECK(tt_weight(window, 1, 1) == TT_ERROR_HANDLE);
    CHECK(tt_weight(page, 1, 1) == TT_ERROR_HANDLE);
    CHECK(tt_weight(label, -1, 1) == TT_ERROR_VALUE);
    CHECK(tt_weight(label, 1, 101) == TT_ERROR_VALUE);
    CHECK(tt_set_size(label, -1, 0) == TT_ERROR_VALUE);
    CHECK(tt_set_size(label, 0, 10001) == TT_ERROR_VALUE);
    CHECK(tt_set_size(page, 1, 1) == TT_ERROR_HANDLE);
    CHECK(tt_set_value(pages, 1) == TT_ERROR_VALUE);
    CHECK(tt_set_value(pages, -1) == TT_ERROR_VALUE);
    CHECK(tt_set_value(button, 0) == TT_ERROR_HANDLE);
    CHECK(tt_value(pages, NULL) == TT_ERROR_VALUE);
    CHECK(tt_value(pages, &value) == 0 && value == 0);
    CHECK(tt_set_enabled(page, 0) == 0 && tt_set_enabled(panel, 0) == TT_ERROR_HANDLE);
    CHECK(tt_set_text(pages, "a") == TT_ERROR_HANDLE);
    CHECK(tt_set_text(panel, "Another") == 0);
    CHECK(tt_dialog(window, NULL) == TT_ERROR_VALUE);
    CHECK(tt_dialog(panel, "a") == TT_ERROR_HANDLE);
    for (int i = 0, inner = panel; i < 20; i++) {
        inner = tt_panel(inner, "");
        CHECK(i < 7 ? inner > 0 : inner == TT_ERROR_FULL);
        if (inner < 0)
            break;
    }
    CHECK(tt_close(window) == 0);
}

/* The narrower, the higher; and the window asks for the height it needs. */
static void check_labels(void)
{
    int window = tt_window("Labels", 2);
    int one = tt_label(window, "Short");
    int many = tt_label(window, "This label has so many words that it does not fit on one "
                                "line of a window that is not very wide.");
    int lines = tt_label(window, "One\nTwo\n\nFour");
    int height;

    CHECK(tt_show(window) == 0);
    resize(window, 1000, 400);
    CHECK(rect_of(one).height == 16 + 2 * TTI_LABEL_PADDING);
    CHECK(rect_of(many).height == 16 + 2 * TTI_LABEL_PADDING);
    CHECK(rect_of(lines).height == 4 * 20 - 4 + 2 * TTI_LABEL_PADDING);
    height = tti_windows[place_of(window)].least_height;
    resize(window, 300, 400);
    CHECK(rect_of(many).height == 3 * 20 - 4 + 2 * TTI_LABEL_PADDING);
    CHECK(tti_windows[place_of(window)].least_height == height + 2 * 20);
    /* The least width does not depend on the present one. */
    CHECK(tti_windows[place_of(window)].least_width <= TTI_LABEL_WIDTH_LEAST + 2 * TTI_MARGIN);
    CHECK(tt_set_text(many, "Few") == 0);
    settle();
    CHECK(tti_windows[place_of(window)].least_height == height);
    CHECK(tt_close(window) == 0);
}

static void check_weights(void)
{
    int window = tt_window("Weights", 2);
    int grid = tt_grid(window, 3);
    int buttons[6];

    for (int i = 0; i < 6; i++)
        buttons[i] = tt_button(grid, i == 0 ? "A longer text" : "B");
    CHECK(tt_show(window) == 0);
    resize(window, 700, 300);
    CHECK(rect_of(buttons[0]).width == rect_of(buttons[1]).width);
    /* A weight of 0 is a weight: now nothing grows. */
    CHECK(tt_weight(buttons[0], 0, 0) == 0);
    tti_windows_update();
    CHECK(rect_of(buttons[0]).width == item_of(buttons[0])->need_width);
    CHECK(rect_of(buttons[1]).width == TTI_BUTTON_WIDTH_LEAST);
    CHECK(rect_of(buttons[3]).height == TTI_BUTTON_HEIGHT);
    CHECK(tt_weight(buttons[1], 2, 0) == 0 && tt_weight(buttons[2], 1, 0) == 0);
    tti_windows_update();
    {
        int second = rect_of(buttons[1]).width - TTI_BUTTON_WIDTH_LEAST;
        int third = rect_of(buttons[2]).width - TTI_BUTTON_WIDTH_LEAST;
        tti_rect last = rect_of(buttons[2]);
        CHECK(second >= 2 * third - 2 && second <= 2 * third + 2 && third > 50);
        CHECK(last.x + last.width == 700 - TTI_MARGIN); /* nothing is lost */
        CHECK(rect_of(buttons[4]).x == rect_of(buttons[1]).x);
    }
    CHECK(tt_close(window) == 0);

    window = tt_window("Span", 2);
    grid = tt_grid(window, 2);
    buttons[0] = tt_button(grid, "This one covers both columns");
    buttons[1] = tt_button(grid, "a");
    buttons[2] = tt_button(grid, "b");
    CHECK(tt_span(buttons[0], 2, 1) == 0);
    CHECK(tt_weight(buttons[1], 0, 0) == 0);
    CHECK(tt_show(window) == 0);
    settle();
    CHECK(rect_of(buttons[1]).width == TTI_BUTTON_WIDTH_LEAST);
    CHECK(rect_of(buttons[0]).width >= item_of(buttons[0])->need_width);
    CHECK(tt_close(window) == 0);
}

/* In a window, panels and grids share the height unless somebody has a weight. */
static void check_stack(void)
{
    int window = tt_window("Stack", 2);
    int first = tt_panel(window, "First");
    int second = tt_panel(window, "Second");
    int button = tt_button(second, "Button");
    int needed;

    tt_label(first, "Text");
    CHECK(tt_show(window) == 0);
    settle();
    needed = tti_windows[place_of(window)].least_height;
    resize(window, 400, needed + 100);
    CHECK(rect_of(first).height == item_of(first)->need_height + 50);
    CHECK(rect_of(button).height == TTI_BUTTON_HEIGHT);
    CHECK(tti_layout_on_ground(tti_item_find(window)));
    CHECK(tt_weight(second, 0, 1) == 0);
    tti_windows_update();
    CHECK(rect_of(first).height == item_of(first)->need_height);
    CHECK(rect_of(second).height == item_of(second)->need_height + 100);
    /* Smaller than it should be: nothing sticks out of its panel. */
    resize(window, 60, 40);
    CHECK(rect_of(button).width >= 0 && rect_of(first).height >= 0);
    tt_label(window, "Text on dots could not be read");
    CHECK(!tti_layout_on_ground(tti_item_find(window)));
    CHECK(tt_close(window) == 0);
}

static void check_pages(void)
{
    int window = tt_window("Pages", 2);
    int pages = tt_pages(window);
    int page[4];
    int button[4];
    int value;
    tti_rect tab;

    for (int i = 0; i < 4; i++) {
        page[i] = tt_page(pages, "Page");
        button[i] = tt_button(page[i], i == 3 ? "A button with a long text" : "Button");
    }
    CHECK(tt_set_enabled(page[1], 0) == 0);
    CHECK(tt_set_key(button[2], 'q', 0) == 0);
    CHECK(tt_show(window) == 0);
    settle();
    CHECK(rect_of(page[0]).width == rect_of(page[3]).width);
    CHECK(rect_of(page[3]).width >= item_of(button[3])->need_width);
    CHECK(item_of(button[0])->view.width > 0 && item_of(button[2])->view.width == 0);

    /* The program does it: no event. */
    CHECK(tt_set_value(pages, 2) == 0);
    CHECK(tt_value(pages, &value) == 0 && value == 2 && changed() == 0);
    CHECK(tt_set_value(pages, 0) == 0);
    /* What is on another page does not hear keys or clicks. */
    key(window, 'q', 0);
    CHECK(pressed() == 0);
    point(TTI_PRESS, button[2]); /* the same place as button[0] */
    point(TTI_RELEASE, button[2]);
    CHECK(pressed() == button[0]);

    /* The user does it. */
    tti_windows_update();
    tab = tti_tab_rect(tti_item_find(page[2]));
    click(window, tab.x + 10, tab.y + 10);
    CHECK(changed() == pages && tt_value(pages, &value) == 0 && value == 2);
    click(window, tab.x + 10, tab.y + 10);
    CHECK(changed() == 0); /* it is open already */
    tab = tti_tab_rect(tti_item_find(page[1]));
    click(window, tab.x + 10, tab.y + 10);
    CHECK(changed() == 0); /* disabled */
    key(window, 'q', 0);
    CHECK(pressed() == button[2]);

    /* The keyboard. The focus starts on the tabs, and leaves pages that close. */
    CHECK(tt_set_value(pages, 0) == 0);
    key(window, TT_KEY_TAB, 0);
    if (!has_frame(pages))
        key(window, TT_KEY_TAB, 0);
    CHECK(has_frame(pages));
    key(window, TT_KEY_LEFT, 0);
    CHECK(changed() == 0);
    key(window, TT_KEY_RIGHT, 0); /* over the disabled one */
    CHECK(changed() == pages && tt_value(pages, &value) == 0 && value == 2);
    tti_windows_update();
    key(window, TT_KEY_DOWN, 0);
    CHECK(has_frame(button[2]));
    key(window, TT_KEY_PAGE_DOWN, TT_CTRL);
    CHECK(changed() == pages && tt_value(pages, &value) == 0 && value == 3);
    CHECK(has_frame(pages));
    key(window, TT_KEY_PAGE_DOWN, TT_CTRL);
    CHECK(changed() == 0);
    /* A held button on a page that the program closes. */
    tti_windows_update();
    point(TTI_PRESS, button[3]);
    CHECK(tt_set_value(pages, 0) == 0);
    point(TTI_RELEASE, button[3]);
    CHECK(pressed() == 0);
    CHECK(tt_close(window) == 0);
}

static void check_scrolling(void)
{
    enum { ROWS = 40 };
    int window = tt_window("Scroll", 2);
    int scroll = tt_scroll(window, "Many");
    int rows[ROWS];
    const tti_item *it;
    tti_rect bar;
    tti_rect handle;
    int most;

    for (int i = 0; i < ROWS; i++)
        rows[i] = tt_button(scroll, "Row");
    CHECK(tt_show(window) == 0);
    settle();
    it = item_of(scroll);
    CHECK(it->has_bar && it->offset == 0);
    CHECK(tti_windows[place_of(window)].least_height < 300);
    resize(window, 300, 300);
    it = item_of(scroll);
    most = it->content - it->seen;
    CHECK(it->content == ROWS * TTI_BUTTON_HEIGHT + (ROWS - 1) * TTI_GAP);

    tti_wheel(place_of(window), 50, 100, 60, 0);
    CHECK(item_of(scroll)->offset == 60);
    tti_wheel(place_of(window), 50, 100, -1000000, 0);
    CHECK(item_of(scroll)->offset == 0);
    tti_wheel(place_of(window), 50, 100, 1000000, 0);
    CHECK(item_of(scroll)->offset == most);
    tti_windows_update();
    /* The last row stands at the end, the first is out of sight. */
    CHECK(rect_of(rows[ROWS - 1]).y + TTI_BUTTON_HEIGHT < 300);
    CHECK(rect_of(rows[0]).y < 0);
    click(window, rect_of(rows[0]).x + 5, rect_of(rows[0]).y + 5);
    CHECK(pressed() == 0);
    point(TTI_PRESS, rows[ROWS - 1]);
    point(TTI_RELEASE, rows[ROWS - 1]);
    CHECK(pressed() == rows[ROWS - 1]);
    /* A row that is under the title bar of the panel cannot be hit there. */
    tti_wheel(place_of(window), 50, 100, -1000000, 0);
    tti_wheel(place_of(window), 50, 100, 30, 0);
    tti_windows_update();
    click(window, rect_of(rows[0]).x + 5, rect_of(scroll).y + 10);
    CHECK(pressed() == 0);

    /* The scroll bar: arrows, the way, the handle. */
    bar = tti_layout_scroll_bar(item_of(scroll));
    tti_wheel(place_of(window), 50, 100, -1000000, 0);
    tti_windows_update();
    click(window, bar.x + 10, bar.y + bar.height - 5);
    CHECK(item_of(scroll)->offset == TTI_SCROLL_STEP);
    click(window, bar.x + 10, bar.y + 5);
    CHECK(item_of(scroll)->offset == 0);
    click(window, bar.x + 10, bar.y + bar.height - 30);
    CHECK(item_of(scroll)->offset == item_of(scroll)->seen - TTI_SCROLL_STEP);
    tti_wheel(place_of(window), 50, 100, -1000000, 0);
    it = item_of(scroll);
    handle = tti_scroll_handle(bar, (tti_scrolled){it->offset, it->seen, it->content, 0});
    tti_pointer(place_of(window), TTI_PRESS, handle.x + 5, handle.y + 5, 0);
    CHECK(tti_input_scroll_part(tti_item_find(scroll)) == TTI_HANDLE);
    tti_pointer(place_of(window), TTI_MOVE, handle.x + 5, handle.y + 6, 0);
    CHECK(item_of(scroll)->offset > 0 && item_of(scroll)->offset < 60);
    tti_pointer(place_of(window), TTI_MOVE, 0, 100000, 0); /* far outside */
    CHECK(item_of(scroll)->offset == most);
    tti_pointer(place_of(window), TTI_MOVE, 0, -100000, 0);
    CHECK(item_of(scroll)->offset == 0);
    tti_pointer(place_of(window), TTI_RELEASE, 0, 0, 0);
    tti_pointer(place_of(window), TTI_MOVE, 0, 1000, 0);
    CHECK(item_of(scroll)->offset == 0);

    /* The keyboard: what has the focus is always seen. */
    for (int i = 0; i < ROWS; i++) {
        tti_rect room;
        key(window, TT_KEY_TAB, 0);
        tti_windows_update();
        CHECK(has_frame(rows[i]));
        room = tti_layout_inside(item_of(scroll));
        CHECK(rect_of(rows[i]).y - TTI_REACH >= room.y);
        CHECK(rect_of(rows[i]).y + TTI_BUTTON_HEIGHT + TTI_REACH <= room.y + room.height);
    }
    key(window, TT_KEY_TAB, 0);
    CHECK(has_frame(rows[0]) && item_of(scroll)->offset <= TTI_MARGIN);
    key(window, TT_KEY_PAGE_DOWN, 0);
    CHECK(item_of(scroll)->offset >= item_of(scroll)->seen);
    CHECK(changed() == 0);

    /* Large enough: no bar any more, and nothing to scroll. */
    resize(window, 300, ROWS * 60);
    CHECK(!item_of(scroll)->has_bar && item_of(scroll)->offset == 0);
    CHECK(rect_of(rows[0]).width > 300 - 2 * (TTI_MARGIN + TTI_BORDER + TTI_MARGIN) - 10);
    tti_wheel(place_of(window), 50, 100, 60, 0);
    CHECK(item_of(scroll)->offset == 0);
    CHECK(tt_close(window) == 0);

    /* Only text in it: then the area itself takes the keyboard. */
    window = tt_window("Text", 2);
    scroll = tt_scroll(window, "");
    for (int i = 0; i < 30; i++)
        tt_label(scroll, "Line");
    CHECK(tt_show(window) == 0);
    settle();
    key(window, TT_KEY_TAB, 0);
    CHECK(has_frame(scroll));
    key(window, TT_KEY_DOWN, 0);
    CHECK(item_of(scroll)->offset == TTI_SCROLL_STEP);
    key(window, TT_KEY_UP, 0);
    CHECK(item_of(scroll)->offset == 0);
    CHECK(tt_close(window) == 0);
}

/* All that a page holds: no second frame, the bar stands at the edge, and other pages keep
 * their place. */
static void check_page_scroll(void)
{
    int window = tt_window("Pages", 2);
    int pages = tt_pages(window);
    int first = tt_page(pages, "First");
    int scroll = tt_scroll(first, "");
    int row = tt_button(scroll, "Row");
    int second = tt_page(pages, "Second");
    int button = tt_button(second, "Row");
    tti_rect inside, room, bar;

    for (int i = 0; i < 20; i++)
        tt_button(scroll, "Row");
    CHECK(tt_show(window) == 0);
    settle();
    CHECK(tti_windows[place_of(window)].least_height < 300);
    resize(window, 300, 300);
    inside = tti_layout_inside(item_of(pages));
    room = tti_layout_inside(item_of(scroll));
    bar = tti_layout_scroll_bar(item_of(scroll));
    CHECK(item_of(scroll)->has_bar);
    CHECK(room.x == inside.x && room.y == inside.y && room.height == inside.height);
    CHECK(bar.x + bar.width == inside.x + inside.width && bar.height == inside.height);
    CHECK(rect_of(row).x == inside.x + TTI_MARGIN && rect_of(row).y == inside.y + TTI_MARGIN);
    CHECK(rect_of(button).x == rect_of(row).x && rect_of(button).y == rect_of(row).y);
    CHECK(rect_of(button).width == rect_of(row).width + TTI_SCROLL_WIDTH);
    tti_wheel(place_of(window), 50, 150, 1000000, 0);
    CHECK(item_of(scroll)->offset == item_of(scroll)->content - item_of(scroll)->seen);
    resize(window, 300, 1400);
    CHECK(!item_of(scroll)->has_bar && rect_of(button).width == rect_of(row).width);
    /* With something beside it, or a title, it is a part like any other. */
    CHECK(tt_label(first, "Below") > 0);
    settle();
    CHECK(rect_of(scroll).x == rect_of(button).x && rect_of(row).x > rect_of(scroll).x);
    CHECK(tt_close(window) == 0);
}

/* A program can be content with a lower scrolled area, but not with one that is of no use. */
static void check_low_scroll(void)
{
    static const int wished[] = {0, 120, 1, 400};
    int height[4];

    for (int k = 0; k < 4; k++) {
        int window = tt_window("Low", 2);
        int scroll = tt_scroll(window, "");
        for (int i = 0; i < 30; i++)
            tt_label(scroll, "Line");
        CHECK(tt_set_size(scroll, 0, wished[k]) == 0 && tt_show(window) == 0);
        settle();
        height[k] = rect_of(scroll).height;
        CHECK(tt_close(window) == 0);
    }
    CHECK(height[1] == 120 && height[3] == 400);
    CHECK(height[0] > TTI_SCROLL_LEAST && height[2] > TTI_SCROLL_LEAST / 2 && height[2] < 120);
}

/* How many rows can be seen completely before the chosen one, or -1 if it cannot itself. */
static int rows_before(int list)
{
    const tti_item *item = item_of(list);
    int64_t top = (int64_t)item->value * TTI_ROW_HEIGHT - item->offset;

    return top >= 0 && top + TTI_ROW_HEIGHT <= item->seen ? (int)(top / TTI_ROW_HEIGHT) : -1;
}

static void check_chosen_row(void)
{
    int window = tt_window("Rows", 2);
    int list = tt_list(window);

    for (int i = 0; i < 40; i++)
        tt_add(list, "Row");
    CHECK(tt_weight(list, 1, 1) == 0 && tt_set_value(list, 20) == 0 && tt_show(window) == 0);
    settle();
    resize(window, 300, 7 * TTI_ROW_HEIGHT + 2 * TTI_MARGIN + 10);
    CHECK(rows_before(list) == 3);
    /* One that is in view stays where it is. */
    CHECK(tt_set_value(list, 22) == 0 && rows_before(list) == 5);
    CHECK(tt_set_value(list, 23) == 0 && rows_before(list) == 6);
    for (int height = 7 * TTI_ROW_HEIGHT; height > TTI_ROW_HEIGHT; height -= 7) {
        resize(window, 300, height + 2 * TTI_MARGIN + 10);
        CHECK(rows_before(list) >= 0);
    }
    resize(window, 300, 5 * TTI_ROW_HEIGHT + 2 * TTI_MARGIN + 10);
    CHECK(tt_set_value(list, 10) == 0 && rows_before(list) == 2);
    CHECK(tt_set_value(list, 39) == 0 && rows_before(list) == 4);
    CHECK(tt_set_value(list, 0) == 0 && rows_before(list) == 0);
    CHECK(tt_set_value(list, 4) == 0 && rows_before(list) == 4); /* also at the top */
    CHECK(item_of(list)->offset == 0);
    /* Who has scrolled away is left there. */
    tti_input_scroll_to(tti_item_find(list), 20 * TTI_ROW_HEIGHT);
    resize(window, 300, 3 * TTI_ROW_HEIGHT + 2 * TTI_MARGIN + 10);
    CHECK(item_of(list)->offset == 20 * TTI_ROW_HEIGHT);
    CHECK(tt_close(window) == 0);
}

static void check_sizes(void)
{
    int window = tt_window("Sizes", 2);
    int scroll = tt_scroll(window, "");

    for (int i = 0; i < 30; i++)
        tt_button(scroll, "Row");
    CHECK(tt_set_size(scroll, 400, 260) == 0);
    CHECK(tt_set_size(window, 640, 480) == 0);
    CHECK(tt_show(window) == 0);
    settle();
    CHECK(tti_windows[place_of(window)].least_width == 400 + 2 * TTI_MARGIN);
    CHECK(tti_windows[place_of(window)].least_height == 260 + 2 * TTI_MARGIN);
    /* Without a window manager, X gives what we ask for. Sway makes windows as
     * large as it wants. */
    if (getenv("WAYLAND_DISPLAY") == NULL) {
        CHECK(tti_windows[place_of(window)].width == 640);
        CHECK(tti_windows[place_of(window)].height == 480);
    }
    CHECK(tt_close(window) == 0);
}

/* A window is exactly as high as its text needs in the width it opens with. */
static void check_first_size(void)
{
    int window = tt_window("Owner", 2);
    int dialog = tt_dialog(window, "Dialog");
    int label = tt_label(dialog, "Belongs to a main window and stays in front of it.");

    tt_button(dialog, "OK");
    CHECK(tt_show(window) == 0 && tt_show(dialog) == 0);
    settle();
    CHECK(tti_windows[place_of(dialog)].height == tti_windows[place_of(dialog)].least_height);
    CHECK(rect_of(label).height == item_of(label)->need_height);
    CHECK(rect_of(label).width <= TTI_LABEL_WIDTH_MOST);
    CHECK(tt_close(window) == 0);
}

static void check_dialogs(void)
{
    int window = tt_window("Owner", 2);
    int below = tt_button(window, "Below");
    int dialog = tt_dialog(window, "Dialog");
    int inside = tt_button(dialog, "Inside");
    int second;
    int closes = 0;

    CHECK(tt_show(dialog) == TT_ERROR_VALUE); /* its owner is not there yet */
    CHECK(tt_show(window) == 0);
    settle();
    /* Not shown yet, so it is not in the way. */
    point(TTI_PRESS, below);
    CHECK(state(below) & TTI_PRESSED);
    CHECK(tt_show(dialog) == 0); /* and what was held is let go */
    CHECK(!(state(below) & TTI_PRESSED));
    settle();
    point(TTI_PRESS, below);
    point(TTI_RELEASE, below);
    CHECK(pressed() == 0);
    point(TTI_PRESS, inside);
    point(TTI_RELEASE, inside);
    CHECK(pressed() == inside); /* it does not close by itself */
    /* A dialog of the dialog gets the keys now. */
    second = tt_dialog(dialog, "Second");
    CHECK(tt_show(second) == 0);
    settle();
    key(window, 'x', 0);
    CHECK(tt_wait(&event, 0) == 1 && event.type == TT_EVENT_KEY && event.window == second);
    key(window, TT_KEY_ESCAPE, 0);
    CHECK(tt_wait(&event, 0) == 1 && event.type == TT_EVENT_CLOSE && event.window == second);
    CHECK(tt_close(second) == 0);
    /* The About box of a dialog, which leaves the dialog alone. */
    second = tt_about(window, "Product", "1", "Notice");
    CHECK(second > 0 && tt_button(second, "a") == TT_ERROR_HANDLE);
    CHECK(tt_set_text(dialog, "Still here") == 0);
    settle();
    key(window, TT_KEY_ESCAPE, 0); /* the newest one is closed, and says nothing */
    CHECK(tt_set_text(second, "a") == TT_ERROR_HANDLE);
    while (tt_wait(&event, 0) > 0)
        closes += event.type == TT_EVENT_CLOSE;
    CHECK(closes == 0);
    CHECK(tt_close(window) == 0);
    CHECK(tt_set_text(dialog, "a") == TT_ERROR_HANDLE);
}

/* A window that stays in front of its owner and stops nothing. */
static void check_tools(void)
{
    int window = tt_window("Owner", 2);
    int below = tt_button(window, "Below");
    int tool = tt_tool_window(window, "Find");
    int inside = tt_button(tool, "Next");
    int dialog;
    int button;

    CHECK(tt_tool_window(window, NULL) == TT_ERROR_VALUE);
    CHECK(tt_tool_window(below, "a") == TT_ERROR_HANDLE);
    CHECK(tt_show(tool) == TT_ERROR_VALUE); /* its owner is not there yet */
    CHECK(tt_show(window) == 0);
    settle();
    /* What the user holds down stays held when it appears. */
    point(TTI_PRESS, below);
    CHECK(tt_show(tool) == 0 && (state(below) & TTI_PRESSED));
    settle();
    point(TTI_RELEASE, below);
    CHECK(pressed() == below);
    point(TTI_PRESS, inside);
    point(TTI_RELEASE, inside);
    CHECK(pressed() == inside);
    /* Each has its own keys. */
    key(window, 'x', 0);
    CHECK(tt_wait(&event, 0) == 1 && event.type == TT_EVENT_KEY && event.window == window);
    key(tool, 'x', 0);
    CHECK(tt_wait(&event, 0) == 1 && event.type == TT_EVENT_KEY && event.window == tool);
    key(window, TT_KEY_ESCAPE, 0);
    CHECK(tt_wait(&event, 0) == 1 && event.type == TT_EVENT_KEY && event.window == window);
    key(tool, TT_KEY_ESCAPE, 0);
    CHECK(tt_wait(&event, 0) == 1 && event.type == TT_EVENT_CLOSE && event.window == tool);
    /* A dialog of the owner stops both, and lets go what is held in either. */
    point(TTI_PRESS, inside);
    dialog = tt_dialog(window, "Dialog");
    button = tt_button(dialog, "OK");
    CHECK(tt_show(dialog) == 0 && !(state(inside) & TTI_PRESSED));
    settle();
    point(TTI_PRESS, inside);
    point(TTI_RELEASE, inside);
    point(TTI_PRESS, below);
    point(TTI_RELEASE, below);
    CHECK(pressed() == 0);
    key(tool, 'x', 0);
    CHECK(tt_wait(&event, 0) == 1 && event.type == TT_EVENT_KEY && event.window == dialog);
    point(TTI_PRESS, button);
    point(TTI_RELEASE, button);
    CHECK(pressed() == button && tt_close(dialog) == 0);
    /* A dialog of the tool stops only the tool. */
    dialog = tt_dialog(tool, "Dialog");
    CHECK(tt_show(dialog) == 0);
    settle();
    point(TTI_PRESS, inside);
    point(TTI_RELEASE, inside);
    CHECK(pressed() == 0);
    point(TTI_PRESS, below);
    point(TTI_RELEASE, below);
    CHECK(pressed() == below);
    CHECK(tt_close(window) == 0);
    CHECK(tt_set_text(tool, "a") == TT_ERROR_HANDLE);
    CHECK(tt_set_text(dialog, "a") == TT_ERROR_HANDLE);
}

static void check_ages(void)
{
    int window = tt_window("Ages", 2);

    CHECK(tti_event_age(5000, 4000) == 1000);
    CHECK(tti_event_age(5000, 5000) == 0);
    CHECK(tti_event_age(5000, 5002) == 0);  /* read a moment earlier */
    CHECK(tti_event_age(5000, 6000) == -1); /* another clock */
    CHECK(tti_event_age(5000, 0) == -1);
    CHECK(tti_event_age(500, UINT32_MAX - 499) == 1000); /* they start again at 0 */
    CHECK(tti_event_age(4000000000u, 5000) == -1);
    CHECK(tt_show(window) == 0);
    settle();
    tti_key(place_of(window), 1, 50, 'x', 0, "", 0);
    CHECK(tt_wait(&event, 0) == 1 && event.type == TT_EVENT_KEY && event.age == -1);
    CHECK(tt_close(window) == 0);
}

/* Many items in one grid must not take a time that grows with their square. */
static void check_many(void)
{
    int window = tt_window("Many", 2);
    int grid = tt_grid(tt_scroll(window, ""), 5);

    for (int i = 0; i < 5000; i++)
        CHECK(tt_label(grid, "Cell") > 0);
    CHECK(tt_weight(tt_label(grid, "Last"), 1, 0) == 0);
    CHECK(tt_show(window) == 0);
    for (int i = 0; i < 100; i++) {
        tti_wheel(place_of(window), 60, 60, 30, 0);
        tti_window_arrange(place_of(window));
        tti_windows_update();
    }
    CHECK(tt_close(window) == 0);
}

int main(void)
{
    setenv("TT_SCALE", "1", 1);
    check_wrong_calls();
    check_labels();
    check_weights();
    check_stack();
    check_pages();
    check_scrolling();
    check_sizes();
    check_page_scroll();
    check_low_scroll();
    check_chosen_row();
    check_first_size();
    check_dialogs();
    check_tools();
    check_ages();
    check_many();
    tt_quit();
    return CHECK_RESULT();
}
