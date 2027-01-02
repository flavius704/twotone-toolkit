/* Fields, numbers and text areas, as the user meets them. */
#include "event.h"
#include "redraw.h"
#include "area_rows.h"
#include "clipboard.h"
#include "field.h"
#include "menu.h"
#include "random.h"
#include "user.h"

#include <limits.h>

enum { ROOM = 200 };

static int window;

/* The text of an item, and nothing beyond its end. */
static int has(int item, const char *text)
{
    static char buffer[ROOM];
    int length = tt_text(item, buffer, ROOM);

    if (length == (int)strlen(text) && strcmp(buffer, text) == 0)
        return 1;
    fprintf(stderr, "\"%s\" and not \"%s\"\n", buffer, text);
    return 0;
}

static void type(const char *text)
{
    while (*text != '\0')
        key(window, tti_next_character(&text), 0);
}

/* The kind of the next event about this item, or 0. */
static int heard(int item)
{
    int type = 0;

    while (tt_wait(&event, 0) > 0)
        if (event.item == item && type == 0)
            type = event.type;
    return type;
}

static int64_t cursor(int item)
{
    return tti_items[tti_item_find(item)].field->editor.cursor;
}

static void click(int item, int x, int y, uint32_t time)
{
    tti_rect rect = tti_items[tti_item_find(item)].rect;

    tti_pointer(place_of(window), TTI_PRESS, rect.x + x, rect.y + y, time);
    tti_pointer(place_of(window), TTI_RELEASE, rect.x + x, rect.y + y, time);
}

static void check_calls(void)
{
    int field = tt_field(window, "a\xC4\x8D");
    int area = tt_area(window, "one\ntwo");
    int number = tt_number(window, 1);
    int label = tt_label(window, "Label");
    int value;
    char small[3] = "zz";

    CHECK(tt_field(window, NULL) == TT_ERROR_VALUE);
    /* What cannot be in a field does not get into it. */
    CHECK(has(tt_field(window, "two\nlines"), "two lines"));
    CHECK(has(tt_field(window, "\xFF""a\x01"), "?a"));
    CHECK(tt_field(-3, "") == TT_ERROR_HANDLE);
    CHECK(tt_field(field, "") < 0);
    CHECK(tt_number(window, -1) == TT_ERROR_VALUE && tt_number(window, 10) == TT_ERROR_VALUE);
    CHECK(tt_text(field, NULL, 0) == 3);
    CHECK(tt_text(field, NULL, 5) == TT_ERROR_VALUE);
    CHECK(tt_text(field, small, -1) == TT_ERROR_VALUE);
    CHECK(tt_text(field, small, 3) == 3 && strcmp(small, "a") == 0); /* no half letter */
    CHECK(tt_text(field, small, 1) == 3 && small[0] == '\0');
    CHECK(has(area, "one\ntwo") && has(label, "Label"));
    CHECK(tt_set_read_only(label, 1) == TT_ERROR_HANDLE);
    CHECK(tt_set_valid(area, 0) == TT_ERROR_HANDLE && tt_set_valid(number, 0) == TT_ERROR_HANDLE);
    CHECK(tt_set_hint(number, "x") == TT_ERROR_HANDLE);
    CHECK(tt_set_hint(field, "Name") == 0 && has(field, "a\xC4\x8D"));
    CHECK(tt_value(field, &value) < 0);
    CHECK(tt_set_text(number, "5") == TT_ERROR_HANDLE);
    CHECK(tt_set_text(field, NULL) == TT_ERROR_VALUE && has(field, "a\xC4\x8D"));
    CHECK(tt_set_range(number, 5, 4, 1) == TT_ERROR_VALUE);
    CHECK(tt_set_key(field, 'a', 0) == TT_ERROR_HANDLE);
}

static void check_field(void)
{
    int before = tt_button(window, "Before");
    int field = tt_field(window, "");
    int after = tt_button(window, "After");

    CHECK(tt_set_key(after, 'a', 0) == 0 && tt_set_key(before, 'q', TT_CTRL) == 0);
    settle();
    point(TTI_PRESS, field);
    point(TTI_RELEASE, field);
    CHECK(has_frame(field)); /* also after a click */
    CHECK(heard(field) == 0);
    type("la\xC4\x8D");
    CHECK(has(field, "la\xC4\x8D"));
    CHECK(pressed() == 0); /* the letter a went into the field */
    key(window, 'a', 0);
    CHECK(heard(field) == TT_EVENT_CHANGE);
    key(window, 'q', TT_CTRL);
    CHECK(pressed() == before);
    key(window, TT_KEY_BACKSPACE, 0);
    key(window, TT_KEY_BACKSPACE, 0);
    CHECK(has(field, "la"));
    settle();
    key(window, TT_KEY_ENTER, 0);
    CHECK(heard(field) == TT_EVENT_ACTIVATE);
    /* A button that has Enter gets it. */
    CHECK(tt_set_key(after, TT_KEY_ENTER, 0) == 0);
    key(window, TT_KEY_ENTER, 0);
    CHECK(pressed() == after);

    /* The clipboard, within the program. */
    CHECK(tt_set_text(field, "one two") == 0 && heard(field) == 0);
    key(window, TT_KEY_END, 0);
    key(window, TT_KEY_LEFT, TT_CTRL | TT_SHIFT);
    key(window, 'x', TT_CTRL);
    CHECK(has(field, "one "));
    key(window, TT_KEY_HOME, 0);
    key(window, 'v', TT_CTRL);
    CHECK(has(field, "twoone "));
    key(window, 'z', TT_CTRL);
    CHECK(has(field, "one "));
    key(window, 'z', TT_CTRL);
    CHECK(has(field, "one two"));
    key(window, 'y', TT_CTRL);
    CHECK(has(field, "one "));
    /* Lines become spaces in a field. */
    offer(TTI_CLIPBOARD, "a\r\nb\tc");
    key(window, 'a', TT_CTRL);
    key(window, 'v', TT_CTRL);
    CHECK(has(field, "a b c") || has(field, "a  b c"));

    /* Whoever cannot be changed can still be copied. */
    CHECK(tt_set_read_only(field, 1) == 0 && tt_set_text(field, "fixed") == 0);
    key(window, 'a', TT_CTRL);
    key(window, 'x', TT_CTRL);
    type("more");
    key(window, TT_KEY_DELETE, 0);
    key(window, 'v', TT_CTRL);
    CHECK(has(field, "fixed"));
    CHECK(pressed() == 0);
    CHECK(tt_set_read_only(field, 0) == 0);
    key(window, 'v', TT_CTRL);
    CHECK(has(field, "fixed"));

    /* Keys that move the focus. */
    key(window, TT_KEY_DOWN, 0);
    CHECK(has_frame(after));
    key(window, TT_KEY_TAB, TT_SHIFT);
    CHECK(has_frame(field));
    CHECK(tt_set_enabled(field, 0) == 0);
    key(window, 'x', 0);
    CHECK(has(field, "fixed"));
}

/* A program chooses where the keyboard is, and long texts show their beginning. */
static void check_focus(void)
{
    int dialog = tt_dialog(window, "Dialog");
    int first = tt_button(dialog, "First");
    int field = tt_field(dialog, "0123456789 0123456789 0123456789 0123456789 0123456789");
    int behind = tt_field(window, "");
    int pages = tt_pages(window);
    int hidden;

    tt_page(pages, "One");
    hidden = tt_button(tt_page(pages, "Two"), "Hidden");
    CHECK(tt_set_focus(field) == 0 && tt_show(dialog) == 0);
    settle();
    CHECK(has_frame(field));
    CHECK(tti_items[tti_item_find(field)].field->shift > 0); /* the cursor is at the end */
    key(window, TT_KEY_TAB, 0);
    CHECK(has_frame(first));
    CHECK(tti_items[tti_item_find(field)].field->shift == 0);
    key(window, TT_KEY_TAB, 0);
    key(window, 'x', 0);
    CHECK(has(field, "x")); /* what is typed replaces all */
    CHECK(tt_set_focus(hidden) == TT_ERROR_VALUE);
    /* The middle button does nothing behind a dialog. */
    offer(TTI_SELECTED, "y");
    tti_middle(place_of(window), tti_items[tti_item_find(behind)].rect.x + 20,
               tti_items[tti_item_find(behind)].rect.y + 10, 0);
    CHECK(has(behind, ""));
    CHECK(tt_set_focus(tt_label(dialog, "Label")) == TT_ERROR_VALUE);
    CHECK(tt_set_focus(12345) == TT_ERROR_HANDLE);
    CHECK(tt_set_enabled(first, 0) == 0 && tt_set_focus(first) == TT_ERROR_VALUE);
}

static void check_mouse(void)
{
    int field = tt_field(window, "one two three");

    settle();
    click(field, TTI_FIELD_PADDING + 8 * 5 + 2, 10, 1000);
    CHECK(cursor(field) == 5);
    click(field, TTI_FIELD_PADDING + 8 * 5 + 2, 10, 1100);
    key(window, 'c', TT_CTRL);
    type("2");
    CHECK(has(field, "one 2 three"));
    click(field, TTI_FIELD_PADDING, 10, 5000);
    click(field, TTI_FIELD_PADDING, 10, 5100);
    click(field, TTI_FIELD_PADDING, 10, 5200);
    type("all");
    CHECK(has(field, "all"));
    /* The middle button puts in what was selected, and leaves the clipboard alone. */
    click(field, TTI_FIELD_PADDING, 10, 9000);
    click(field, TTI_FIELD_PADDING, 10, 9100);
    tti_middle(place_of(window), tti_items[tti_item_find(field)].rect.x + TTI_FIELD_PADDING + 24,
               tti_items[tti_item_find(field)].rect.y + 10, 9900);
    CHECK(has(field, "allall"));
    key(window, 'a', TT_CTRL);
    key(window, 'v', TT_CTRL);
    CHECK(has(field, "two"));
}

static void check_password(void)
{
    int field = tt_password(window);

    settle();
    point(TTI_PRESS, field);
    point(TTI_RELEASE, field);
    offer(TTI_CLIPBOARD, "old");
    offer(TTI_SELECTED, "older");
    type("secret");
    CHECK(has(field, "secret"));
    key(window, 'a', TT_CTRL);
    key(window, 'c', TT_CTRL);
    key(window, 'x', TT_CTRL);
    CHECK(is_offered(TTI_CLIPBOARD, "old"));
    CHECK(is_offered(TTI_SELECTED, "older"));
    CHECK(has(field, "secret"));
}

static int value_of(int item)
{
    int value = INT_MIN;

    CHECK(tt_value(item, &value) == 0);
    return value;
}

static void check_number(void)
{
    int number = tt_number(window, 1);
    int button = tt_button(window, "OK");
    tti_rect rect;

    CHECK(tt_set_range(number, 100, 2000, 5) == 0 && value_of(number) == 100);
    CHECK(tt_set_value(number, 195) == 0 && value_of(number) == 195);
    CHECK(has(number, "19.5") || has(number, "19,5"));
    CHECK(tt_set_value(number, 99) < 0 && value_of(number) == 195);
    CHECK(tt_set_key(button, TT_KEY_ENTER, 0) == 0);
    settle();
    point(TTI_PRESS, number);
    point(TTI_RELEASE, number);
    /* While it is typed, it does not count. */
    key(window, 'a', TT_CTRL);
    type("20,5");
    CHECK(heard(number) == 0 && value_of(number) == 195);
    key(window, TT_KEY_ENTER, 0);
    CHECK(tt_wait(&event, 0) == 1 && event.type == TT_EVENT_CHANGE && event.item == number);
    CHECK(value_of(number) == 205);
    CHECK(tt_wait(&event, 0) == 1 && event.type == TT_EVENT_PRESS && event.item == button);
    /* Out of the limits: Enter does nothing at all. */
    key(window, 'a', TT_CTRL);
    type("5");
    key(window, TT_KEY_ENTER, 0);
    CHECK(tt_wait(&event, 0) == 0 && value_of(number) == 205);
    key(window, TT_KEY_ESCAPE, 0);
    CHECK(has(number, "20.5") || has(number, "20,5"));
    /* Another button is told the new number, not the old one. */
    key(window, 'a', TT_CTRL);
    type("30");
    point(TTI_PRESS, button);
    point(TTI_RELEASE, button);
    CHECK(tt_wait(&event, 0) == 1 && event.item == number && value_of(number) == 300);
    CHECK(tt_wait(&event, 0) == 1 && event.item == button);
    /* Nonsense goes when the user goes. */
    point(TTI_PRESS, number);
    point(TTI_RELEASE, number);
    type("x");
    key(window, TT_KEY_TAB, 0);
    CHECK(value_of(number) == 300 && heard(number) == 0);
    CHECK(has(number, "30.0") || has(number, "30,0"));
    /* Steps. */
    rect = tti_items[tti_item_find(number)].rect;
    click(number, rect.width - 5, 5, 0);
    CHECK(value_of(number) == 305 && heard(number) == TT_EVENT_CHANGE);
    click(number, rect.width - TTI_SMALL_BUTTON - TTI_SMALL_GAP - 5, 5, 0);
    key(window, TT_KEY_DOWN, TT_CTRL);
    CHECK(value_of(number) == 295);
    key(window, TT_KEY_LEFT, 0);
    CHECK(value_of(number) == 295); /* an arrow alone changes nothing */
}

/* With a unit, and without the buttons. */
static void check_plain_number(void)
{
    int number = tt_number(window, 0);
    int field = tt_field(window, "");
    tti_rect rect;

    CHECK(tt_set_unit(field, "%") == TT_ERROR_HANDLE && tt_set_unit(number, NULL) < 0);
    CHECK(tt_set_number_buttons(field, 0) == TT_ERROR_HANDLE);
    CHECK(tt_set_range(number, 10, 400, 1) == 0 && tt_set_value(number, 100) == 0);
    settle();
    CHECK(tti_items[tti_item_find(number)].need_width ==
          TTI_NUMBER_WIDTH + 2 * (TTI_SMALL_BUTTON + TTI_SMALL_GAP));
    CHECK(tt_set_unit(number, "%") == 0 && tt_set_number_buttons(number, 0) == 0);
    settle();
    CHECK(has(number, "100")); /* only the number */
    CHECK(tti_items[tti_item_find(number)].need_width == TTI_NUMBER_WIDTH);
    /* Where the button was. */
    rect = tti_items[tti_item_find(number)].rect;
    click(number, rect.width - 5, 5, 0);
    CHECK(value_of(number) == 100 && heard(number) == 0);
    key(window, TT_KEY_UP, TT_CTRL);
    CHECK(value_of(number) == 101 && heard(number) == TT_EVENT_CHANGE);
    /* The wheel: up is more, and two fingers move it when they have done as much as a notch. */
    tti_wheel(place_of(window), rect.x + 5, rect.y + 5, -2 * TTI_WHEEL_STEP, 0);
    CHECK(value_of(number) == 103 && heard(number) == TT_EVENT_CHANGE);
    for (int i = 0; i < TTI_WHEEL_STEP; i++) {
        CHECK(value_of(number) == 103);
        tti_wheel(place_of(window), rect.x + 5, rect.y + 5, 1, 0);
    }
    CHECK(value_of(number) == 102 && heard(number) == TT_EVENT_CHANGE);
    tti_wheel(place_of(window), rect.x + 5, rect.y + 5, 1000000, 0);
    CHECK(value_of(number) == 92 && heard(number) == TT_EVENT_CHANGE);
    /* Not from elsewhere, and not without the keyboard. */
    tti_wheel(place_of(window), rect.x + 5, rect.y + rect.height + 200, TTI_WHEEL_STEP, 0);
    CHECK(tt_set_focus(field) == 0);
    tti_wheel(place_of(window), rect.x + 5, rect.y + 5, TTI_WHEEL_STEP, 0);
    CHECK(value_of(number) == 92 && heard(number) == 0);
    CHECK(tt_set_focus(number) == 0);
    for (const char *const *good = (const char *const[]){"50", "50%", " 50 % ", NULL};
         *good != NULL; good++) {
        CHECK(tt_set_value(number, 101) == 0);
        key(window, 'a', TT_CTRL);
        type(*good);
        key(window, TT_KEY_ENTER, 0);
        CHECK(value_of(number) == 50 && heard(number) == TT_EVENT_CHANGE && has(number, "50"));
    }
    for (const char *const *bad = (const char *const[]){"%", "60%%", "60 mm", "500%", "6%0", NULL};
         *bad != NULL; bad++) {
        key(window, 'a', TT_CTRL);
        type(*bad);
        key(window, TT_KEY_ENTER, 0);
        CHECK(value_of(number) == 50 && heard(number) == 0);
        key(window, TT_KEY_ESCAPE, 0);
    }
    CHECK(tt_set_unit(number, "") == 0 && tt_set_number_buttons(number, 1) == 0);
    settle();
    rect = tti_items[tti_item_find(number)].rect;
    click(number, rect.width - 5, 5, 0);
    CHECK(value_of(number) == 51);
}

static void check_reading(void)
{
    char text[TTI_NUMBER_SIZE];
    int value = 0;

    CHECK(tti_number_read("19,5", 1, &value) && value == 195);
    CHECK(tti_number_read(" -19.5 ", 2, &value) && value == -1950);
    CHECK(tti_number_read("+7", 0, &value) && value == 7);
    CHECK(tti_number_read(",5", 1, &value) && value == 5);
    CHECK(tti_number_read("-2147483648", 0, &value) && value == INT_MIN);
    CHECK(tti_number_read("2147483647", 0, &value) && value == INT_MAX);
    CHECK(!tti_number_read("2147483648", 0, &value));
    CHECK(!tti_number_read("99999999999999999999999", 0, &value));
    CHECK(!tti_number_read("214748364.8", 2, &value));
    for (const char *const *bad = (const char *const[]){"", " ", "-", ",", "1,2,3", "1 2", "0x1",
                                                        "1,55", "1e5", "--1", NULL};
         *bad != NULL; bad++)
        CHECK(!tti_number_read(*bad, 1, &value));
    for (int i = 0; i < 6; i++) {
        static const int numbers[] = {0, 1, -1, INT_MAX, INT_MIN, -90};
        for (int places = 0; places <= TTI_PLACES_MOST; places++) {
            tti_number_write(numbers[i], places, text);
            CHECK(strlen(text) < sizeof text);
            CHECK(tti_number_read(text, places, &value) && value == numbers[i]);
        }
    }
}

static void check_area(void)
{
    int area = tt_area(window, "one\ntwo\nthree");

    CHECK(tt_button(window, "Next") > 0);
    settle();
    point(TTI_PRESS, area);
    point(TTI_RELEASE, area);
    key(window, TT_KEY_END, TT_CTRL);
    key(window, TT_KEY_ENTER, 0);
    type("four");
    CHECK(has(area, "one\ntwo\nthree\nfour"));
    CHECK(heard(area) == TT_EVENT_CHANGE);
    key(window, TT_KEY_UP, 0);
    CHECK(cursor(area) == 12); /* the same column */
    key(window, TT_KEY_UP, 0);
    CHECK(cursor(area) == 7); /* two is shorter */
    key(window, TT_KEY_DOWN, 0);
    CHECK(cursor(area) == 12); /* but the column is not forgotten */
    key(window, TT_KEY_HOME, 0);
    CHECK(cursor(area) == 8);
    key(window, TT_KEY_TAB, 0);
    CHECK(!has_frame(area) && has(area, "one\ntwo\nthree\nfour"));
}

static void press_many_keys(unsigned seed)
{
    int area = tt_area(window, "one\ntwo\nthree\nfour");

    random_state = seed;
    settle();
    point(TTI_PRESS, area);
    point(TTI_RELEASE, area);
    for (int i = 0; i < 1500; i++) {
        static const int keys[] = {'a', 'b', ' ', ' ', TT_KEY_ENTER, 0x10D, TT_KEY_BACKSPACE,
                                   TT_KEY_DELETE, TT_KEY_LEFT, TT_KEY_UP, TT_KEY_DOWN, 'v'};
        int symbol = keys[next_number() % 12];
        /* The lines near a change are broken again, the others are kept. That has to give
         * the same as breaking all of them. */
        if (i % 100 == 0)
            offer(TTI_CLIPBOARD, "many words and\na second line, too");
        key(window, symbol, symbol == 'v' ? TT_CTRL : next_number() % 9 == 0 ? TT_SHIFT : 0);
        CHECK(is_broken_right(tti_item_find(area)));
    }
}

/* Two checks, because they take long and can run side by side. */
static void check_many_keys(void)
{
    press_many_keys(6);
}

static void check_more_keys(void)
{
    press_many_keys(7);
}

/* A key that is held. */
static void check_repeats(void)
{
    int field = tt_field(window, "");
    int other = tt_field(window, "");
    int button = tt_button(window, "Go");
    int place = place_of(window);

    CHECK(tt_set_key(button, TT_KEY_F1, 0) == 0);
    settle();
    point(TTI_PRESS, field);
    point(TTI_RELEASE, field);
    CHECK(tti_key(place, TTI_KEY_DOWN, 38, 'a', 0, "a", 0) == 1);
    CHECK(tti_key(place, TTI_KEY_AGAIN, 38, 'a', 0, "a", 0) == 1);
    CHECK(has(field, "aa"));
    CHECK(tti_key(place, TTI_KEY_UP, 38, 'a', 0, "", 0) == 0);
    CHECK(tti_key(place, TTI_KEY_AGAIN, 38, 'a', 0, "a", 0) == 0);
    CHECK(has(field, "aa"));
    settle();
    /* A button is pressed once, however long the key is held. */
    CHECK(tti_key(place, TTI_KEY_DOWN, 67, TT_KEY_F1, 0, "", 0) == 0);
    CHECK(pressed() == button);
    tti_key(place, TTI_KEY_AGAIN, 67, TT_KEY_F1, 0, "", 0);
    CHECK(pressed() == 0);
    tti_key(place, TTI_KEY_UP, 67, TT_KEY_F1, 0, "", 0);
    /* A key that was pressed elsewhere writes nothing here. */
    CHECK(tt_set_focus(other) == 0);
    tti_key(place, TTI_KEY_DOWN, 39, 's', 0, "s", 0);
    CHECK(tt_set_focus(field) == 0);
    tti_key(place, TTI_KEY_AGAIN, 39, 's', 0, "s", 0);
    CHECK(has(field, "aa") && has(other, "s"));
}

/* In a menu: down the rows it goes on, but not round and round through the menus. */
static void check_repeats_in_menu(void)
{
    int file = tt_menu(window, "File");
    int edit = tt_menu(window, "Edit");
    int view = tt_menu(window, "View");
    int place = place_of(window);

    tt_menu_item(file, "Quit");
    tt_menu_item(edit, "Cut");
    tt_menu_item(edit, "Copy");
    tt_menu_item(edit, "Paste");
    tt_menu_item(view, "All");
    settle();
    key(window, TT_KEY_F1 + 9, 0);
    CHECK(tti_key(place, TTI_KEY_DOWN, 114, TT_KEY_RIGHT, 0, "", 0) == 0);
    tti_key(place, TTI_KEY_AGAIN, 114, TT_KEY_RIGHT, 0, "", 0);
    tti_key(place, TTI_KEY_UP, 114, TT_KEY_RIGHT, 0, "", 0);
    CHECK(tti_menu_window() >= 0 &&
          tti_windows[tti_menu_window()].item == tti_item_find(edit));
    CHECK(tti_key(place, TTI_KEY_DOWN, 116, TT_KEY_DOWN, 0, "", 0) == 1);
    tti_key(place, TTI_KEY_AGAIN, 116, TT_KEY_DOWN, 0, "", 0);
    CHECK(strcmp(tti_items[tti_menu_selected()].text, "Paste") == 0);
    tti_key(place, TTI_KEY_UP, 116, TT_KEY_DOWN, 0, "", 0);
    tti_menu_close();
}

/* Alt alone opens the menu when it is let go, but not if the mouse did something. */
static void check_alt_and_mouse(void)
{
    int field = tt_field(window, "");
    int place = place_of(window);
    const tti_item *it = &tti_items[tti_item_find(field)];

    tt_menu_item(tt_menu(window, "File"), "Quit");
    tt_menu_item(tt_context_menu(field), "Clear");
    CHECK(tt_set_focus(field) == 0);
    settle();
    for (int what = 0; what < 5; what++) {
        int x = it->rect.x + 5;
        int y = it->rect.y + 5;
        CHECK(tti_menu_window() < 0);
        tti_key(place, TTI_KEY_DOWN, 64, TTI_KEY_ALT, 0, "", 0);
        switch (what) {
        case 0: break;
        case 1: tti_wheel(place, x, y, 1, 0); break;
        case 2: tti_middle(place, x, y, 0); break;
        case 3: point(TTI_PRESS, field); point(TTI_RELEASE, field); break;
        default: tti_right(place, x, y, 0); break;
        }
        tti_key(place, TTI_KEY_UP, 64, TTI_KEY_ALT, TT_ALT, "", 0);
        CHECK((tti_menu_window() >= 0) == (what == 0 || what == 4));
        tti_menu_close();
    }
}

/* The entry with this text in the open menu, or -1. */
static int entry_of(const char *text)
{
    int menu = tti_menu_window() < 0 ? -1 : tti_windows[tti_menu_window()].item;

    for (int i = menu < 0 ? -1 : tti_items[menu].first; i >= 0; i = tti_items[i].next)
        if (strcmp(tti_items[i].text, text) == 0)
            return i;
    return -1;
}

static int can_choose(const char *text)
{
    return entry_of(text) >= 0 && !tti_items[entry_of(text)].disabled;
}

static void choose(const char *text)
{
    int entry = entry_of(text);

    CHECK(can_choose(text));
    if (entry < 0)
        return;
    settle();
    tti_pointer(tti_menu_window(), TTI_PRESS, tti_items[entry].rect.x + 5,
                tti_items[entry].rect.y + 5, 0);
    tti_pointer(tti_menu_window(), TTI_RELEASE, tti_items[entry].rect.x + 5,
                tti_items[entry].rect.y + 5, 0);
    CHECK(tti_menu_window() < 0);
}

/* The menu that every field has by itself. */
static void check_own_menu(void)
{
    int field = tt_field(window, "");
    int area = tt_area(window, "");
    int password = tt_password(window);
    int button = tt_button(window, "Button");
    int log = tt_log(window, 10);
    int place = place_of(window);
    const tti_editor *editor;
    tti_rect rect;

    CHECK(tt_set_text(field, "one two") == 0 && tt_set_text(area, "a\nb\nc") == 0);
    CHECK(tt_set_text(password, "secret") == 0 && tt_add(log, "a line") == 0);
    settle();
    rect = tti_items[tti_item_find(field)].rect;
    editor = &tti_items[tti_item_find(field)].field->editor;
    /* Behind the text: the cursor goes there, and nothing is selected. */
    tti_right(place, rect.x + rect.width - 5, rect.y + 5, 0);
    CHECK(!can_choose("Undo") && !can_choose("Cut") && !can_choose("Copy"));
    CHECK(!can_choose("Delete") && can_choose("Paste") && editor->cursor == 7);
    choose("Select All");
    CHECK(editor->mark == 0 && editor->cursor == 7);
    /* On the selected text: it stays selected. */
    tti_right(place, rect.x + 20, rect.y + 5, 0);
    CHECK(can_choose("Cut") && can_choose("Copy") && editor->cursor - editor->mark == 7);
    choose("Delete");
    CHECK(editor->text.length == 0);
    while (tt_wait(&event, 0) > 0 && event.type != TT_EVENT_CHANGE)
        ;
    CHECK(event.type == TT_EVENT_CHANGE && event.item == field); /* the program hears of it */
    tti_right(place, rect.x + 20, rect.y + 5, 0);
    CHECK(!can_choose("Select All"));
    choose("Undo");
    CHECK(tti_pieces_equal(&editor->text, "one two", 7));
    /* The entries have no keys of their own: this is one of the button now. */
    CHECK(tt_set_focus(button) == 0 && tt_set_key(button, 'z', TT_CTRL) == 0);
    settle();
    key(window, 'z', TT_CTRL);
    CHECK(pressed() == button);

    /* With the keyboard: below the cursor. */
    CHECK(tt_set_focus(area) == 0);
    key(window, TT_KEY_HOME, TT_CTRL);
    key(window, TT_KEY_DOWN, 0);
    key(window, TT_KEY_MENU, 0);
    CHECK(can_choose("Select All") && tti_menu_selected() == entry_of("Paste"));
    rect = tti_items[tti_item_find(area)].rect;
    CHECK(tti_windows[tti_menu_window()].placed_y < rect.y + 3 * TTI_AREA_LINE);
    tti_menu_close();
    /* A password shows nothing to others, and a log cannot be changed. */
    rect = tti_items[tti_item_find(password)].rect;
    CHECK(tt_set_focus(password) == 0);
    key(window, 'a', TT_CTRL);
    tti_right(place, rect.x + 10, rect.y + 5, 0);
    CHECK(!can_choose("Copy") && !can_choose("Cut") && can_choose("Delete"));
    rect = tti_items[tti_item_find(log)].rect;
    tti_right(place, rect.x + 10, rect.y + 10, 0);
    CHECK(!can_choose("Paste") && !can_choose("Undo") && can_choose("Select All"));
    tti_menu_close();

    /* The innermost menu wins: the window's is for the button only, that of a field for it. */
    CHECK(tt_menu_item(tt_context_menu(window), "About") > 0);
    rect = tti_items[tti_item_find(field)].rect;
    tti_right(place, rect.x + 5, rect.y + 5, 0);
    CHECK(can_choose("Select All") && entry_of("About") < 0);
    tti_right(place, tti_items[tti_item_find(button)].rect.x + 5,
              tti_items[tti_item_find(button)].rect.y + 5, 0);
    CHECK(can_choose("About"));
    CHECK(tt_menu_item(tt_context_menu(field), "Clear") > 0);
    tti_right(place, rect.x + 5, rect.y + 5, 0);
    CHECK(can_choose("Clear") && entry_of("Select All") < 0);
    tti_menu_close();
    /* A field that is disabled has none. */
    CHECK(tt_set_enabled(area, 0) == 0);
    rect = tti_items[tti_item_find(area)].rect;
    tti_right(place, rect.x + 5, rect.y + 5, 0);
    CHECK(can_choose("About"));
    tti_menu_close();
}

/* An input method can send a whole sentence. It is one change, and one undo. */
static void check_sentence(void)
{
    int area = tt_area(window, "");
    char sentence[600];
    char text[1300];

    for (int i = 0; i < 200; i++)
        strcpy(text + 6 * i, "short\n");
    for (int i = 0; i < 299; i++)
        strcpy(sentence + 2 * i, i % 9 ? "\xC4\x85" : " x");
    CHECK(tt_set_text(area, text) == 0 && tt_set_focus(area) == 0);
    settle();
    key(window, TT_KEY_HOME, TT_CTRL);
    tti_key(place_of(window), TTI_KEY_DOWN, 50, 0, 0, sentence, 0);
    settle();
    CHECK(tt_text(area, NULL, 0) == 1200 + 598 && is_broken_right(tti_item_find(area)));
    /* The same instead of a selection. */
    key(window, TT_KEY_END, TT_CTRL | TT_SHIFT);
    tti_key(place_of(window), TTI_KEY_DOWN, 50, 0, 0, sentence, 0);
    CHECK(tt_text(area, NULL, 0) == 598 + 598 && is_broken_right(tti_item_find(area)));
    key(window, 'z', TT_CTRL);
    CHECK(tt_text(area, NULL, 0) == 1200 + 598 && is_broken_right(tti_item_find(area)));
    key(window, 'z', TT_CTRL);
    CHECK(tt_text(area, sentence, sizeof sentence) == 1200 && is_broken_right(tti_item_find(area)));
    CHECK(strncmp(sentence, text, sizeof sentence - 1) == 0);
}

/* What the user is typing into a number counts before the program hears of anything else,
 * whatever it is. */
static void check_number_first(void)
{
    int number = tt_number(window, 0);
    int check = tt_check(window, "Check");
    int pages = tt_pages(window);
    int button = tt_button(tt_page(pages, "One"), "Button");
    int other = tt_window("Other", 2);
    int elsewhere = tt_button(other, "Elsewhere");
    int item = tti_item_find(number);

    tt_page(pages, "Two");
    CHECK(tt_set_range(number, 0, 1000, 1) == 0 && tt_set_key(check, TT_KEY_F1, 0) == 0);
    CHECK(tt_show(other) == 0 && button > 0);
    settle();
    for (int how = 0; how < 5; how++) {
        int is_first = 0;
        CHECK(tt_set_value(number, 5) == 0 && tt_set_focus(number) == 0);
        settle();
        key(window, '1', 0);
        key(window, '9', 0);
        CHECK(value_of(number) == 5);
        switch (how) {
        case 0: key(window, TT_KEY_F1 + 4, 0); break;
        case 1: key(window, TT_KEY_F1, 0); break;
        case 2: key(window, TT_KEY_PAGE_DOWN, TT_CTRL); break;
        case 3:
            point(TTI_PRESS, elsewhere);
            point(TTI_RELEASE, elsewhere);
            break;
        default: tti_input_close(place_of(window)); break;
        }
        CHECK(value_of(number) == 19);
        while (tt_wait(&event, 0) > 0)
            if (!is_first) {
                CHECK(event.type == TT_EVENT_CHANGE && event.item == number);
                is_first = 1;
            }
        CHECK(is_first);
    }

    /* Another size of a window is nothing that the user says. */
    CHECK(tt_set_value(number, 5) == 0);
    key(window, 'a', TT_CTRL);
    key(window, '1', 0);
    tti_input_tell(TT_EVENT_SIZE, item);
    CHECK(value_of(number) == 5);
    /* A program that shows its state again and again does not disturb. */
    CHECK(tt_set_value(number, 5) == 0 && tt_set_range(number, 0, 500, 1) == 0);
    key(window, '7', 0);
    CHECK(has(number, "17"));
    /* Another value is meant: then what was typed goes. */
    CHECK(tt_set_value(number, 6) == 0 && has(number, "6"));
    key(window, 'a', TT_CTRL);
    key(window, '3', 0);
    CHECK(tt_set_enabled(number, 0) == 0 && has(number, "6"));
    settle();
    key(window, TT_KEY_TAB, 0);
    CHECK(!heard(number) && value_of(number) == 6);
}

static int is_ink(int x, int y)
{
    const tti_picture *picture = &tti_windows[place_of(window)].picture;

    return picture->bits[y * picture->stride + x / 8] >> (x % 8) & 1;
}

/* The cursor after the last letter is a line as high as a selection. */
static int sees_cursor(int item)
{
    const tti_item *it = &tti_items[tti_item_find(item)];
    int top = it->rect.y + (it->rect.height - TTI_SELECTION_HEIGHT) / 2;
    int height = 0;

    for (int x = it->rect.x + 12; x < it->rect.x + it->rect.width - TTI_BORDER; x++) {
        for (height = 0; height < TTI_SELECTION_HEIGHT && is_ink(x, top + height); height++)
            ;
        /* A black mark is higher. */
        if (height == TTI_SELECTION_HEIGHT && !is_ink(x, top - 1))
            return 1;
    }
    return 0;
}

static void check_cursor_at_end(void)
{
    int items[3];

    items[0] = tt_field(window, "");
    items[1] = tt_password(window);
    items[2] = tt_field(window, "");
    CHECK(tt_set_valid(items[2], 0) == 0);
    settle();
    for (int i = 0; i < 3; i++) {
        CHECK(tt_set_focus(items[i]) == 0);
        for (int letters = 0; letters < 60; letters++) {
            key(window, 'n', 0);
            settle();
            CHECK(sees_cursor(items[i]));
        }
        key(window, TT_KEY_HOME, 0);
        settle();
        CHECK(sees_cursor(items[i]));
    }
}

/* Another program was asked for its text, and has not answered yet. If the user does
 * something else in the meantime, the answer comes too late. */
static void check_late_answer(void)
{
    static const int keys[][2] = {{TT_KEY_LEFT, 0}, {TT_KEY_END, 0}, {'x', TT_CTRL},
                                  {'z', TT_CTRL}, {'n', 0}, {TT_KEY_BACKSPACE, 0}};
    int field = tt_field(window, "text");
    int other;
    char before[20];
    char after[20];

    CHECK(tt_set_focus(field) == 0);
    settle();
    for (int i = 0; i < 6; i++) {
        key(window, 'v', TT_CTRL);
        key(window, keys[i][0], keys[i][1]);
        tt_text(field, before, sizeof before);
        CHECK(tti_clipboard_part("late", 4) == 0);
        tti_clipboard_end(1);
        tt_text(field, after, sizeof after);
        CHECK(strcmp(before, after) == 0);
        settle();
    }
    /* Nor does it follow the user to another field, or stay behind in the old one. */
    tt_set_text(field, "text");
    other = tt_field(window, "other");
    key(window, 'v', TT_CTRL);
    CHECK(tt_set_focus(other) == 0);
    tti_clipboard_part("late", 4);
    tti_clipboard_end(1);
    CHECK(tt_text(field, after, sizeof after) == 4 && strcmp(after, "text") == 0);
    CHECK(tt_text(other, after, sizeof after) == 5 && strcmp(after, "other") == 0);
    /* But a field that never had the keyboard gets what the program asked for. Under Wayland
     * nobody is asked here, because nobody has anything. */
    settle();
    if (strcmp(tti_server->name, "x") != 0)
        return;
    tt_edit(field, TT_EDIT_PASTE);
    tti_clipboard_part("late", 4);
    tti_clipboard_end(1);
    CHECK(tt_text(field, after, sizeof after) == 8);
}

/* The library's own message in front of the window, or -1. Closes it. */
static int said_something(void)
{
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (tti_windows[i].kind != 0 && tti_windows[i].ours) {
            settle();
            tti_key(i, TTI_KEY_DOWN, 1, TT_KEY_ESCAPE, 0, "", 0);
            tti_key(i, TTI_KEY_UP, 1, TT_KEY_ESCAPE, 0, "", 0);
            settle();
            return 1;
        }
    return 0;
}

/* A text that has no room is not cut: nothing is pasted, and the user is told. */
static void check_too_long(void)
{
    static char text[TTI_TEXT_MOST + 1];
    char now[20];
    int area;
    int field = tt_field(window, "12345");
    int length = TTI_TEXT_MOST - 5;

    memset(text, 'n', TTI_TEXT_MOST);
    area = tt_area(window, text);
    CHECK(tt_set_focus(area) == 0);
    settle();
    key(window, 'a', TT_CTRL);
    key(window, 'c', TT_CTRL);
    /* From this program. */
    CHECK(tt_set_focus(field) == 0);
    key(window, TT_KEY_END, 0); /* nothing is selected now */
    key(window, 'v', TT_CTRL);
    CHECK(said_something());
    CHECK(tt_text(field, now, sizeof now) == 5 && strcmp(now, "12345") == 0);
    CHECK(tti_windows[tti_window_find(window)].focus == tti_item_find(field));
    /* What is selected makes room. */
    key(window, 'a', TT_CTRL);
    key(window, 'v', TT_CTRL);
    CHECK(!said_something() && tt_text(field, NULL, 0) == TTI_TEXT_MOST);
    tti_clipboard_lost(TTI_CLIPBOARD);
    if (strcmp(tti_server->name, "x") != 0)
        return; /* the server knows that nobody has anything, so nobody is asked */
    /* From another program, in parts: one letter too many, and just enough. */
    for (int more = 1; more >= 0; more--) {
        CHECK(tt_set_text(field, "12345") == 0);
        key(window, TT_KEY_END, 0);
        key(window, 'v', TT_CTRL);
        CHECK(tti_clipboard_part(text, length) == 1);
        CHECK(more == 0 || tti_clipboard_part(text, more) == 1);
        tti_clipboard_end(1);
        CHECK(said_something() == more);
        CHECK(tt_text(field, NULL, 0) == (more ? 5 : TTI_TEXT_MOST));
    }
    /* So much that the rest of it is not even read. */
    CHECK(tt_set_text(field, "12345") == 0);
    key(window, 'v', TT_CTRL);
    for (int i = 0; i < 4; i++)
        CHECK(tti_clipboard_part(text, TTI_TEXT_MOST) == 1);
    CHECK(tti_clipboard_part(text, TTI_TEXT_MOST) == 0);
    tti_clipboard_end(1);
    CHECK(said_something() && tt_text(field, NULL, 0) == 5);
    /* An area takes all of it. */
    CHECK(tt_set_focus(area) == 0);
    key(window, 'v', TT_CTRL);
    for (int i = 0; i < 20; i++)
        CHECK(tti_clipboard_part(text, TTI_TEXT_MOST) == 1);
    tti_clipboard_end(1);
    CHECK(!said_something() && tt_text(area, NULL, 0) == 20 * TTI_TEXT_MOST);
}

/* What the program copies itself. */
static void check_copying(void)
{
    static const unsigned char bits[] = {0x80, 0x01};
    int field = tt_field(window, "");
    char *large = malloc(1000001);
    const tti_pieces *content;

    CHECK(tt_set_focus(field) == 0 && large != NULL);
    if (large == NULL)
        return;
    memset(large, 'a', 1000000);
    large[1000000] = '\0';
    settle();
    offer(TTI_SELECTED, "selected");
    CHECK(tt_copy_text("a name.png") == 0 && is_offered(TTI_CLIPBOARD, "a name.png"));
    key(window, 'v', TT_CTRL);
    CHECK(has(field, "a name.png"));
    CHECK(tt_copy_text(large) == 0 && is_offered(TTI_CLIPBOARD, large));
    free(large);
    /* What is wrong leaves the last one there. */
    CHECK(tt_copy_text("last") == 0);
    CHECK(tt_copy_text("") == TT_ERROR_VALUE && tt_copy_text(NULL) == TT_ERROR_VALUE);
    CHECK(tt_copy_picture(TT_PICTURE_BITS, 8, 2, 1, NULL) == TT_ERROR_VALUE);
    CHECK(tt_copy_picture(0, 8, 2, 1, bits) == TT_ERROR_VALUE);
    CHECK(tt_copy_picture(4, 8, 2, 1, bits) == TT_ERROR_VALUE);
    CHECK(tt_copy_picture(TT_PICTURE_BITS, 0, 2, 1, bits) == TT_ERROR_VALUE);
    CHECK(tt_copy_picture(TT_PICTURE_BITS, 8, 40000, 1, bits) == TT_ERROR_VALUE);
    CHECK(tt_copy_picture(TT_PICTURE_BITS, 9, 1, 1, bits) == TT_ERROR_VALUE);
    CHECK(tt_copy_picture(TT_PICTURE_RGB, 1, 1, 2, bits) == TT_ERROR_VALUE);
    CHECK(is_offered(TTI_CLIPBOARD, "last") && !tti_clipboard_is_picture(TTI_CLIPBOARD));
    /* A picture is nothing for a field, and replaces the text. */
    CHECK(tt_copy_picture(TT_PICTURE_BITS, 8, 2, 1, bits) == 0);
    content = tti_clipboard_content(TTI_CLIPBOARD);
    CHECK(content != NULL && tti_clipboard_is_picture(TTI_CLIPBOARD) &&
          tti_pieces_find(content, 0, content->length, 'P') == 1);
    key(window, 'v', TT_CTRL);
    settle();
    CHECK(has(field, "a name.png") && !said_something());
    CHECK(is_offered(TTI_SELECTED, "selected")); /* that is another one */
    /* One that is only promised is none either, and has no content here. */
    CHECK(tt_offer_picture() == 0 && tti_clipboard_is_promised(TTI_CLIPBOARD));
    CHECK(tti_clipboard_content(TTI_CLIPBOARD) == NULL);
    key(window, 'v', TT_CTRL);
    settle();
    CHECK(has(field, "a name.png") && !said_something());
    CHECK(tt_copy_text("after") == 0);
    CHECK(!tti_clipboard_is_promised(TTI_CLIPBOARD) && !tti_clipboard_is_picture(TTI_CLIPBOARD));
    key(window, 'a', TT_CTRL);
    key(window, 'v', TT_CTRL);
    CHECK(has(field, "after"));
}

/* Scrolling selects nothing, so the middle button of other programs still puts in what
 * was selected last. */
static void check_bar(void)
{
    int area = tt_area(window, "a\nb\nc\nd\ne\nf\ng\nh\ni\nj\nk\nl\nm\nn\no\np\nq\nr\ns\nt");
    tti_rect bar;

    CHECK(tt_set_focus(area) == 0);
    settle();
    key(window, 'a', TT_CTRL);
    offer(TTI_SELECTED, "other");
    bar = tti_layout_scroll_bar(&tti_items[tti_item_find(area)]);
    tti_pointer(place_of(window), TTI_PRESS, bar.x + 5, bar.y + bar.height - 5, 0);
    tti_pointer(place_of(window), TTI_RELEASE, bar.x + 5, bar.y + bar.height - 5, 0);
    CHECK(tti_items[tti_item_find(area)].offset > 0);
    CHECK(is_offered(TTI_SELECTED, "other"));
}

/* The eye shows the password until it is pressed again or the user goes elsewhere. */
static void check_eye(void)
{
    int secret = tt_password(window);
    int plain = tt_field(window, "");
    const tti_item *it = &tti_items[tti_item_find(secret)];

    CHECK(tt_set_focus(secret) == 0);
    settle();
    type("horse");
    for (int how = 0; how < 9; how++) {
        CHECK(!it->field->revealed && tt_set_focus(secret) == 0);
        tti_pointer(place_of(window), TTI_PRESS, it->rect.x + it->rect.width - 20,
                    it->rect.y + 20, 0);
        tti_pointer(place_of(window), TTI_RELEASE, it->rect.x + it->rect.width - 20,
                    it->rect.y + 20, 0);
        CHECK(it->field->revealed && has_frame(secret) && has(secret, "horse"));
        settle();
        CHECK(is_drawn_completely());
        /* It can be seen, but still not copied. */
        offer(TTI_CLIPBOARD, "old");
        key(window, 'a', TT_CTRL);
        key(window, 'c', TT_CTRL);
        CHECK(is_offered(TTI_CLIPBOARD, "old"));
        switch (how) {
        case 0: key(window, 'e', TT_CTRL); break;
        case 1: key(window, TT_KEY_TAB, 0); break;
        case 2: point(TTI_PRESS, plain); point(TTI_RELEASE, plain); break;
        case 3: CHECK(tt_set_enabled(secret, 0) == 0 && tt_set_enabled(secret, 1) == 0); break;
        case 4: CHECK(tt_set_read_only(secret, 1) == 0 && tt_set_read_only(secret, 0) == 0); break;
        case 5: tti_keyboard_left(place_of(window)); break; /* others may look now */
        case 6: /* into a menu */
            tt_menu_item(tt_menu(window, "File"), "Quit");
            settle();
            key(window, TT_KEY_F1 + 9, 0);
            CHECK(tti_menu_window() >= 0 && !it->field->revealed);
            tti_menu_close();
            break;
        case 7: tt_close(tt_ask(window, "Question", "Sure?", "Yes", NULL, NULL)); break;
        default: CHECK(tt_set_text(secret, "") == 0); break;
        }
        settle();
        CHECK(is_drawn_completely());
    }
    CHECK(!it->field->revealed);
    CHECK(tt_set_focus(secret) == 0);
    key(window, 'e', TT_CTRL);
    CHECK(it->field->revealed);
    /* In other fields, that key is for the program. */
    CHECK(tt_set_focus(plain) == 0);
    settle();
    key(window, 'e', TT_CTRL);
    CHECK(tt_wait(&event, 0) == 1 && event.type == TT_EVENT_KEY && event.key == 'e');
}

/* Nothing of a password stays in its memory. */
static void check_forgotten(void)
{
    int secret = tt_password(window);
    tti_editor *editor = &tti_items[tti_item_find(secret)].field->editor;
    tti_block *old[8];
    int count = 0;

    CHECK(tt_set_focus(secret) == 0);
    settle();
    /* The memory where it was before each change is not given back while we look. */
    for (const char *at = "corrEct"; *at != '\0'; at++) {
        key(window, *at, 0);
        old[count] = editor->text.pieces[0].block;
        old[count++]->users++;
        CHECK(editor->text.length == count && editor->text.spare == NULL);
    }
    CHECK(has(secret, "corrEct"));
    key(window, TT_KEY_BACKSPACE, 0);
    old[count] = editor->text.pieces[0].block;
    old[count++]->users++;
    key(window, TT_KEY_HOME, 0);
    key(window, TT_KEY_DELETE, 0);
    CHECK(has(secret, "orrEc"));
    for (int i = 0; i < count; i++) {
        for (int at = 0; at < old[i]->size; at++)
            CHECK(old[i]->bytes[at] == 0);
        CHECK(old[i]->users == 1);
        tti_block_leave(old[i]);
    }
}

/* The cursor stays in sight when the window gets narrower, but nothing moves for a reader. */
static void check_resized(void)
{
    int area = tt_area(window, "");
    char text[3000] = "";
    const tti_item *item;

    for (int i = 0; i < 40; i++)
        strcat(text, "Some words that need more than one line in a narrow window\n");
    CHECK(tt_set_text(area, text) == 0 && tt_set_focus(area) == 0);
    settle();
    item = &tti_items[tti_item_find(area)];
    resize_to(window, 700, 300);
    for (int i = 0; i < 31; i++)
        key(window, TT_KEY_DOWN, 0);
    resize_to(window, 250, 260);
    {
        int64_t line = tti_row_at(&item->field->breaks, &item->field->editor, cursor(area)).number;
        CHECK(line > 40 && line * TTI_AREA_LINE + TTI_AREA_ABOVE >= item->offset);
        CHECK((line + 1) * TTI_AREA_LINE + TTI_AREA_ABOVE <= item->offset + item->seen);
    }
    tti_input_scroll_to(tti_item_find(area), 0);
    resize_to(window, 500, 300);
    CHECK(item->offset == 0);
}

int main(int argc, char **argv)
{
    static void (*const checks[])(void) = {check_calls, check_field, check_focus, check_mouse,
                                           check_password, check_sentence, check_number_first,
                                           check_forgotten, check_resized,
                                           check_cursor_at_end, check_eye,
                                           check_late_answer, check_copying, check_bar,
                                           check_number, check_plain_number,
                                           check_area, check_many_keys, check_more_keys,
                                           check_repeats,
                                           check_repeats_in_menu, check_alt_and_mouse,
                                           check_own_menu, check_too_long};

    setenv("TT_SCALE", "1", 1);
    if (is_in_part(argc, argv, 0))
        check_reading();
    for (size_t i = 0; i < sizeof checks / sizeof *checks; i++) {
        if (!is_in_part(argc, argv, (int)i))
            continue;
        CHECK(tt_init(TT_API_1) == 0);
        window = tt_window("Text", 2);
        CHECK(tt_show(window) == 0);
        checks[i]();
        tt_quit();
    }
    return CHECK_RESULT();
}
