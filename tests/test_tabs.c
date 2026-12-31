/* Tabs that come and go: for documents. */
#include "area.h"
#include "redraw.h"
#include "tabs.h"
#include "user.h"

static int window;
static int pages;

static int find(int item) { return tti_item_find(item); }
static tti_item *it(int item) { return &tti_items[find(item)]; }

static int value(void)
{
    int result = -100;

    CHECK(tt_value(pages, &result) == 0);
    return result;
}

/* The item of the last event of this kind, or 0. Others are forgotten. */
static int last(int type)
{
    int item = 0;

    while (tt_wait(&event, 0) > 0)
        if (event.type == type)
            item = event.item;
    return item;
}

/* The page that the next change of pages names, or 0. */
static int next_page(void)
{
    while (tt_wait(&event, 0) > 0)
        if (event.type == TT_EVENT_CHANGE && event.item == pages)
            return event.value;
    return 0;
}

/* A place in the row where this part is. */
static tti_rect spot(int part, int page)
{
    tti_rect row = it(pages)->rect;
    int from = page == 0 ? 0 : tti_tab_rect(find(page)).x - row.x;
    int is_right = part == TTI_TABS_RIGHT || part == TTI_TAB_NEW;

    /* With a hundred tabs, each question takes a while. So the search begins where the tab is,
     * and at the right end for the buttons that are there. */
    for (int i = from < 0 ? 0 : from; i < row.width; i += 4) {
        int x = is_right ? row.x + row.width - 1 - i : row.x + i;
        int found;
        if (tti_tabs_at(find(pages), x, row.y + 20, &found) == part &&
            (page == 0 || found == find(page)))
            return (tti_rect){x, row.y + 20, 1, 1};
    }
    return (tti_rect){-100, -100, 0, 0};
}

static int is_there(int part, int page) { return spot(part, page).x >= 0; }

static void at(int what, int part, int page)
{
    tti_rect place = spot(part, page);

    CHECK(place.x >= 0);
    tti_pointer(place_of(window), what, place.x, place.y, 0);
}

static void click(int part, int page)
{
    at(TTI_PRESS, part, page);
    at(TTI_RELEASE, part, page);
}

static void check_calls(void)
{
    int page = tt_page(pages, "One");

    CHECK(tt_set_tabs(pages, 8) == TT_ERROR_VALUE && tt_set_tabs(pages, -1) == TT_ERROR_VALUE);
    CHECK(tt_set_tabs(page, 0) == TT_ERROR_HANDLE && tt_set_tabs(window, 0) == TT_ERROR_HANDLE);
    CHECK(tt_remove_page(pages) == TT_ERROR_HANDLE && tt_remove_page(0) == TT_ERROR_HANDLE);
    CHECK(tt_remove_page(page) == 0 && tt_remove_page(page) == TT_ERROR_HANDLE);
    settle();
    CHECK(value() == 0 && it(pages)->first < 0 && is_drawn_completely());
}

/* Ordinary pages can go, too. */
static void check_removing(void)
{
    int page[4];
    int button[4];
    int menu;
    int entry;

    for (int i = 0; i < 4; i++) {
        page[i] = tt_page(pages, "Page");
        button[i] = tt_button(page[i], "Button");
    }
    menu = tt_context_menu(button[1]);
    entry = tt_menu_item(menu, "Entry");
    CHECK(tt_set_key(button[1], 'k', TT_CTRL) == 0);
    CHECK(tt_set_value(pages, 1) == 0 && tt_set_focus(button[1]) == 0);
    settle();
    /* What it has told is not true any more, and everything of it is gone. */
    key(window, 'k', TT_CTRL);
    point(TTI_PRESS, button[1]);
    CHECK(tt_remove_page(page[1]) == 0);
    CHECK(pressed() == 0 && tti_windows[place_of(window)].focus < 0);
    CHECK(tt_set_text(button[1], "x") == TT_ERROR_HANDLE);
    CHECK(tt_set_text(entry, "x") == TT_ERROR_HANDLE && tt_line(menu) == TT_ERROR_HANDLE);
    settle();
    CHECK(value() == 1 && tti_item_page(find(pages), 1) == find(page[2]));
    CHECK(is_drawn_completely());
    /* One before the open one, and then the open one, which is the last. */
    CHECK(tt_set_value(pages, 2) == 0 && tt_remove_page(page[0]) == 0 && value() == 1);
    CHECK(tti_item_page(find(pages), 1) == find(page[3]));
    CHECK(tt_remove_page(page[3]) == 0 && value() == 0);
    CHECK(tti_item_page(find(pages), 0) == find(page[2]));
    settle();
    CHECK(is_drawn_completely() && tt_set_focus(button[2]) == 0);
}

/* As a program for texts has it: all of the window. */
static void check_documents(void)
{
    int page[3];
    int area[3];
    tti_rect rect;

    CHECK(tt_set_tabs(pages, TT_TABS_CLOSE | TT_TABS_NEW | TT_TABS_HIDE_ONE) == 0);
    tt_menu_item(tt_menu(window, "File"), "New");
    page[0] = tt_page(pages, "Untitled");
    area[0] = tt_area(page[0], "");
    settle();
    /* With one, there is only the area. */
    rect = tti_window_inside(&tti_windows[place_of(window)]);
    CHECK(tti_tabs_height(find(pages)) == 0 && !is_there(TTI_TAB_NEW, 0));
    CHECK(it(area[0])->rect.x == rect.x && it(area[0])->rect.width == rect.width);
    CHECK(it(area[0])->rect.y + it(area[0])->rect.height == rect.y + rect.height);
    CHECK(is_drawn_completely());
    for (int i = 1; i < 3; i++) {
        page[i] = tt_page(pages, "text.txt");
        area[i] = tt_area(page[i], "");
    }
    settle();
    CHECK(it(area[0])->rect.y == it(pages)->rect.y + TTI_TAB_HEIGHT + TTI_BORDER);
    CHECK(is_drawn_completely() && !is_there(TTI_TABS_LEFT, 0));
    /* The tab opens the page, the cross and the + only tell. */
    click(TTI_TAB, page[2]);
    CHECK(last(TT_EVENT_CHANGE) == pages && value() == 2);
    CHECK(tt_count(pages) == 3 && tt_page_at(pages, 2) == page[2]);
    CHECK(tt_page_at(pages, 3) == TT_ERROR_VALUE && tt_page_at(pages, -1) == TT_ERROR_VALUE);
    CHECK(tt_page_at(window, 0) == TT_ERROR_HANDLE && tt_count(page[0]) == TT_ERROR_HANDLE);
    /* The keyboard is in the text at once, also with the keys that change to another page. */
    CHECK(tti_windows[place_of(window)].focus == find(area[2]));
    key(window, TT_KEY_TAB, TT_CTRL | TT_SHIFT);
    CHECK(last(TT_EVENT_CHANGE) == pages && value() == 1);
    CHECK(tti_windows[place_of(window)].focus == find(area[1]));
    key(window, TT_KEY_TAB, TT_CTRL);
    CHECK(last(TT_EVENT_CHANGE) == pages && value() == 2);
    key(window, '1', TT_ALT);
    CHECK(last(TT_EVENT_CHANGE) == pages && value() == 0);
    CHECK(tti_windows[place_of(window)].focus == find(area[0]));
    key(window, '1', TT_ALT); /* it is open, so nothing has changed */
    key(window, '4', TT_ALT); /* there are three */
    key(window, '3', TT_ALT | TT_CTRL);
    CHECK(last(TT_EVENT_CHANGE) == 0 && value() == 0);
    key(window, '2', TT_ALT | TT_SHIFT); /* a keyboard where digits need Shift */
    CHECK(last(TT_EVENT_CHANGE) == pages && value() == 1);
    key(window, '3', TT_ALT);
    CHECK(last(TT_EVENT_CHANGE) == pages && value() == 2);
    /* Each event says which page it was, also when the next one is open already. */
    key(window, '1', TT_ALT);
    key(window, TT_KEY_F1 + 4, 0); /* or the two changes would be one */
    key(window, '2', TT_ALT);
    CHECK(next_page() == page[0] && value() == 1 && next_page() == page[1]);
    key(window, '3', TT_ALT);
    CHECK(next_page() == page[2]);
    click(TTI_TAB_CROSS, page[1]);
    CHECK(last(TT_EVENT_TAB_CLOSE) == page[1] && value() == 2);
    click(TTI_TAB_NEW, 0);
    CHECK(last(TT_EVENT_TAB_NEW) == pages);
    /* It looks pressed, and lets go elsewhere without effect. */
    at(TTI_PRESS, TTI_TAB_CROSS, page[1]);
    settle();
    CHECK(is_drawn_completely());
    at(TTI_MOVE, TTI_TAB_CROSS, page[0]);
    at(TTI_RELEASE, TTI_TAB_CROSS, page[0]);
    CHECK(last(TT_EVENT_TAB_CLOSE) == 0);
    /* The middle button. */
    rect = spot(TTI_TAB, page[0]);
    tti_middle(place_of(window), rect.x, rect.y, 0);
    CHECK(last(TT_EVENT_TAB_CLOSE) == page[0]);
    /* Another name makes the tab wider, a very long one is shortened. */
    rect = tti_tab_rect(find(page[0]));
    CHECK(tt_set_text(page[0], "Untitled *") == 0);
    settle();
    CHECK(tti_tab_rect(find(page[0])).width == rect.width + 2 * tti_font_bold.width);
    CHECK(tt_set_text(page[0], "A name that is much longer than anybody wants to see it") == 0);
    settle();
    CHECK(tti_tab_rect(find(page[0])).width == TTI_TAB_LETTERS_MOST * tti_font_bold.width +
                                                   TTI_TAB_PADDING + TTI_TAB_CROSS_WIDTH);
    CHECK(is_drawn_completely());
    CHECK(tt_remove_page(page[0]) == 0 && tt_remove_page(page[2]) == 0);
    CHECK(tti_windows[place_of(window)].focus == find(area[1]));
    settle();
    CHECK(tti_tabs_height(find(pages)) == 0 && value() == 0 && is_drawn_completely());
}

static int is_seen(int page)
{
    tti_rect tab = tti_tab_rect(find(page));
    tti_rect room = tti_tabs_room(find(pages));

    return tab.x >= room.x && tab.x + tab.width <= room.x + room.width;
}

static void check_many(void)
{
    static int page[100];
    int64_t before;

    CHECK(tt_set_tabs(pages, TT_TABS_CLOSE | TT_TABS_NEW) == 0);
    for (int i = 0; i < 100; i++) {
        char name[24];
        snprintf(name, sizeof name, "text %d.txt", i);
        page[i] = tt_page(pages, name);
        CHECK(page[i] > 0);
    }
    settle();
    /* The window stays as it was. */
    CHECK(tti_windows[place_of(window)].least_width < 400);
    CHECK(is_there(TTI_TABS_LEFT, 0) && is_there(TTI_TABS_RIGHT, 0) && is_there(TTI_TAB_NEW, 0));
    CHECK(is_seen(page[0]) && !is_seen(page[99]) && is_drawn_completely());
    click(TTI_TABS_LEFT, 0); /* nothing is there */
    CHECK(it(pages)->offset == 0);
    /* An arrow shows one more tab each time, and does not open it. */
    for (int i = 0; i < 100; i++)
        if (!is_seen(page[i])) {
            click(TTI_TABS_RIGHT, 0);
            CHECK(is_seen(page[i]) && value() == 0);
        }
    CHECK(is_drawn_completely());
    before = it(pages)->offset;
    click(TTI_TABS_RIGHT, 0);
    CHECK(it(pages)->offset == before);
    for (int i = 99; i >= 0; i--)
        if (!is_seen(page[i])) {
            click(TTI_TABS_LEFT, 0);
            CHECK(is_seen(page[i]));
        }
    /* The wheel, too. */
    tti_wheel(place_of(window), it(pages)->rect.x + 100, it(pages)->rect.y + 20, 50, 0);
    CHECK(it(pages)->offset == 50);
    /* Whichever opens can be seen, and stays there when another one goes or gets a name. */
    for (int i = 33; i < 100; i += 33) {
        CHECK(tt_set_value(pages, i) == 0);
        settle();
        CHECK(is_seen(page[i]));
        CHECK(is_drawn_completely());
    }
    CHECK(tt_set_focus(pages) == 0);
    key(window, TT_KEY_LEFT, 0);
    settle();
    CHECK(value() == 98 && is_seen(page[98]) && last(TT_EVENT_CHANGE) == 0);
    tti_tabs_move(find(pages), -100000);
    before = it(pages)->offset;
    CHECK(before == 0 && tt_set_text(page[5], "other") == 0);
    settle();
    CHECK(it(pages)->offset == 0); /* the user looks there */
    resize_to(window, 900, 300);
    CHECK(is_seen(page[98]) && is_drawn_completely());
    /* No gap behind the last one. */
    CHECK(tt_set_value(pages, 99) == 0);
    settle();
    for (int i = 99; i >= 3; i--)
        CHECK(tt_remove_page(page[i]) == 0);
    settle();
    CHECK(it(pages)->offset == 0 && !is_there(TTI_TABS_LEFT, 0) && value() == 2);
    CHECK(is_drawn_completely());
}

int main(void)
{
    static void (*const checks[])(void) = {check_calls, check_removing, check_documents,
                                           check_many};

    setenv("TT_SCALE", "1", 1);
    for (size_t i = 0; i < sizeof checks / sizeof *checks; i++) {
        CHECK(tt_init(TT_API_1) == 0);
        window = tt_window("Tabs", 2);
        pages = tt_pages(window);
        CHECK(tt_set_size(window, 600, 300) == 0 && tt_show(window) == 0);
        settle();
        checks[i]();
        tt_quit();
    }
    return CHECK_RESULT();
}
