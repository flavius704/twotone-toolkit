/* Fields, numbers and text areas, as the user meets them. */
#include "redraw.h"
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

static int cursor(int item) { return tti_items[tti_item_find(item)].field->editor.cursor; }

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
    tti_clipboard_offer(TTI_CLIPBOARD, "a\r\nb\tc", 6);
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
    tti_clipboard_offer(TTI_SELECTED, "y", 1);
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
    int length;

    settle();
    point(TTI_PRESS, field);
    point(TTI_RELEASE, field);
    tti_clipboard_offer(TTI_CLIPBOARD, "old", 3);
    tti_clipboard_offer(TTI_SELECTED, "older", 5);
    type("secret");
    CHECK(has(field, "secret"));
    key(window, 'a', TT_CTRL);
    key(window, 'c', TT_CTRL);
    key(window, 'x', TT_CTRL);
    CHECK(strcmp(tti_clipboard_text(TTI_CLIPBOARD, &length), "old") == 0);
    CHECK(strcmp(tti_clipboard_text(TTI_SELECTED, &length), "older") == 0);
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
    tti_field *field = tti_items[tti_item_find(area)].field;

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

    random_state = 6;
    point(TTI_PRESS, area);
    point(TTI_RELEASE, area);
    for (int i = 0; i < 3000; i++) {
        static const int keys[] = {'a', 'b', ' ', ' ', TT_KEY_ENTER, 0x10D, TT_KEY_BACKSPACE,
                                   TT_KEY_DELETE, TT_KEY_LEFT, TT_KEY_UP, TT_KEY_DOWN, 'v'};
        int symbol = keys[next_number() % 12];
        int count;
        int *kept;
        /* The lines near a change are broken again, the others are kept. That has to give
         * the same as breaking all of them. */
        if (i % 100 == 0)
            tti_clipboard_offer(TTI_CLIPBOARD, "many words and\na second line, too", 33);
        key(window, symbol, symbol == 'v' ? TT_CTRL : next_number() % 9 == 0 ? TT_SHIFT : 0);
        count = field->line_count;
        kept = malloc((size_t)count * sizeof *kept);
        CHECK(kept != NULL);
        memcpy(kept, field->lines, (size_t)count * sizeof *kept);
        field->width = -1; /* as if the window had another size now */
        tti_field_fit(tti_item_find(area));
        CHECK(field->line_count == count &&
              memcmp(kept, field->lines, (size_t)count * sizeof *kept) == 0);
        free(kept);
    }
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

/* Is the table of lines the same as after breaking everything? */
static int is_broken_right(int item)
{
    tti_field *field = tti_items[tti_item_find(item)].field;
    int count = field->line_count;
    int *lines = malloc((size_t)count * sizeof *lines);
    int width = field->width;
    int is_right;

    if (lines == NULL)
        return 0;
    memcpy(lines, field->lines, (size_t)count * sizeof *lines);
    field->width = -1;
    tti_field_fit(tti_item_find(item));
    is_right = field->width == width && field->line_count == count &&
               memcmp(lines, field->lines, (size_t)count * sizeof *lines) == 0;
    free(lines);
    return is_right;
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
    CHECK(tt_text(area, NULL, 0) == 1200 + 598 && is_broken_right(area));
    /* The same instead of a selection. */
    key(window, TT_KEY_END, TT_CTRL | TT_SHIFT);
    tti_key(place_of(window), TTI_KEY_DOWN, 50, 0, 0, sentence, 0);
    CHECK(tt_text(area, NULL, 0) == 598 + 598 && is_broken_right(area));
    key(window, 'z', TT_CTRL);
    CHECK(tt_text(area, NULL, 0) == 1200 + 598 && is_broken_right(area));
    key(window, 'z', TT_CTRL);
    CHECK(tt_text(area, sentence, sizeof sentence) == 1200 && is_broken_right(area));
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
}

/* Scrolling selects nothing, so the middle button of other programs still puts in what
 * was selected last. */
static void check_bar(void)
{
    int area = tt_area(window, "a\nb\nc\nd\ne\nf\ng\nh\ni\nj\nk\nl\nm\nn\no\np\nq\nr\ns\nt");
    tti_rect bar;
    int length;

    CHECK(tt_set_focus(area) == 0);
    settle();
    key(window, 'a', TT_CTRL);
    tti_clipboard_offer(TTI_SELECTED, "other", 5);
    bar = tti_layout_scroll_bar(&tti_items[tti_item_find(area)]);
    tti_pointer(place_of(window), TTI_PRESS, bar.x + 5, bar.y + bar.height - 5, 0);
    tti_pointer(place_of(window), TTI_RELEASE, bar.x + 5, bar.y + bar.height - 5, 0);
    CHECK(tti_items[tti_item_find(area)].offset > 0);
    CHECK(strcmp(tti_clipboard_text(TTI_SELECTED, &length), "other") == 0);
}

/* The eye shows the password until it is pressed again or the user goes elsewhere. */
static void check_eye(void)
{
    int secret = tt_password(window);
    int plain = tt_field(window, "");
    const tti_item *it = &tti_items[tti_item_find(secret)];
    int length;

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
        tti_clipboard_offer(TTI_CLIPBOARD, "old", 3);
        key(window, 'a', TT_CTRL);
        key(window, 'c', TT_CTRL);
        CHECK(strcmp(tti_clipboard_text(TTI_CLIPBOARD, &length), "old") == 0);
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

    CHECK(tt_set_focus(secret) == 0);
    settle();
    /* What was in fresh memory before is not ours. */
    key(window, 'c', 0);
    CHECK(editor->length == 1 && editor->room > 22);
    memset(editor->bytes + 1, 0, (size_t)editor->room - 1);
    for (const char *at = "orrect horse battery"; *at != '\0'; at++)
        key(window, *at, 0);
    CHECK(editor->length == 21);
    key(window, TT_KEY_BACKSPACE, 0);
    key(window, TT_KEY_HOME, 0);
    key(window, TT_KEY_DELETE, 0);
    CHECK(has(secret, "orrect horse batter"));
    for (int i = editor->length; i < editor->room; i++)
        CHECK(editor->bytes[i] == 0);
    key(window, 'a', TT_CTRL);
    key(window, TT_KEY_DELETE, 0);
    for (int i = 0; i < editor->room; i++)
        CHECK(editor->bytes[i] == 0);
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
    tti_window_resized(place_of(window), 700, 300, 1);
    settle();
    for (int i = 0; i < 31; i++)
        key(window, TT_KEY_DOWN, 0);
    tti_window_resized(place_of(window), 250, 260, 1);
    settle();
    {
        int line = 0;
        while (line + 1 < item->field->line_count && item->field->lines[line + 1] <= cursor(area))
            line++;
        CHECK(line > 40 && line * TTI_AREA_LINE + TTI_AREA_ABOVE >= item->offset);
        CHECK((line + 1) * TTI_AREA_LINE + TTI_AREA_ABOVE <= item->offset + item->seen);
    }
    tti_input_scroll_to(tti_item_find(area), 0);
    tti_window_resized(place_of(window), 500, 300, 1);
    settle();
    CHECK(item->offset == 0);
}

int main(void)
{
    static void (*const checks[])(void) = {check_calls, check_field, check_focus, check_mouse,
                                           check_password, check_sentence, check_number_first,
                                           check_forgotten, check_resized,
                                           check_cursor_at_end, check_eye,
                                           check_late_answer, check_bar,
                                           check_number, check_area, check_repeats,
                                           check_repeats_in_menu, check_alt_and_mouse};

    setenv("TT_SCALE", "1", 1);
    check_reading();
    for (size_t i = 0; i < sizeof checks / sizeof *checks; i++) {
        CHECK(tt_init(TT_API_1) == 0);
        window = tt_window("Text", 2);
        CHECK(tt_show(window) == 0);
        checks[i]();
        tt_quit();
    }
    return CHECK_RESULT();
}
