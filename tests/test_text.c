/* Fields, numbers and text areas, as the user meets them. */
#include "clipboard.h"
#include "field.h"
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

    srand(6);
    point(TTI_PRESS, area);
    point(TTI_RELEASE, area);
    for (int i = 0; i < 3000; i++) {
        static const int keys[] = {'a', 'b', ' ', ' ', TT_KEY_ENTER, 0x10D, TT_KEY_BACKSPACE,
                                   TT_KEY_DELETE, TT_KEY_LEFT, TT_KEY_UP, TT_KEY_DOWN, 'v'};
        int symbol = keys[rand() % 12];
        int count;
        int *kept;
        /* The lines near a change are broken again, the others are kept. That has to give
         * the same as breaking all of them. */
        if (i % 100 == 0)
            tti_clipboard_offer(TTI_CLIPBOARD, "many words and\na second line, too", 33);
        key(window, symbol, symbol == 'v' ? TT_CTRL : rand() % 9 == 0 ? TT_SHIFT : 0);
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

int main(void)
{
    static void (*const checks[])(void) = {check_calls, check_field, check_focus, check_mouse,
                                           check_password,
                                           check_number, check_area, check_repeats};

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
