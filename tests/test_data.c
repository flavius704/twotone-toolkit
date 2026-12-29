/* Lists, tables, logs and pictures. */
#include "field.h"
#include "image.h"
#include "redraw.h"
#include "rows.h"
#include "user.h"

#include <time.h>

static int window;

static tti_item *it(int item) { return &tti_items[tti_item_find(item)]; }

static int value(int item)
{
    int result = -100;

    CHECK(tt_value(item, &result) == 0);
    return result;
}

/* How many events of this kind came since the last call. */
static int count(int type)
{
    int found = 0;

    while (tt_wait(&event, 0) > 0)
        found += event.type == type;
    return found;
}

static void click(int item, int x, int y, uint32_t time)
{
    tti_pointer(it(item)->window, TTI_PRESS, x, y, time);
    tti_pointer(it(item)->window, TTI_RELEASE, x, y, time);
}

static void click_row(int item, int row, int modifiers, uint32_t time)
{
    tti_rect rect = tti_rows_rect(it(item), row);

    tti_modifiers(modifiers);
    click(item, rect.x + 20, rect.y + 5, time);
    tti_modifiers(0);
}

static const char *cell(int item, int row, int column)
{
    static char text[100];

    CHECK(tt_cell(item, row, column, text, sizeof text) >= 0);
    return text;
}

/* The rows as the user sees them, as one text. */
static const char *shown(int item)
{
    static char text[500];

    settle();
    text[0] = '\0';
    for (int i = 0; i < tt_count(item); i++)
        strcat(text, cell(item, tti_entries_at(it(item)->entries, i), 0));
    return text;
}

static const char *selected(int item)
{
    static char text[100];

    text[0] = '\0';
    for (int i = 0; i < tt_count(item); i++)
        strcat(text, tt_selected(item, i) == 1 ? "1" : "0");
    return text;
}

/* After a click there is no frame. The first key brings it, also Enter, which only
 * tells the program. */
static void check_frame_after_click(void)
{
    int shown = tt_window("Frame", 2);
    int list = tt_list(shown);

    tt_add(list, "one");
    tt_add(list, "two");
    CHECK(tt_show(shown) == 0);
    settle();
    CHECK(tt_set_focus(list) == 0);
    key(shown, TT_KEY_HOME, 0);
    tti_windows[place_of(shown)].focus_shown = 0; /* as after a click */
    tti_window_changed_all(place_of(shown));
    settle();
    key(shown, TT_KEY_ENTER, 0);
    settle();
    CHECK(tti_windows[place_of(shown)].focus_shown);
    CHECK(is_drawn_completely());
    CHECK(tt_close(shown) == 0);
}

static void check_comparing(void)
{
    static const char *const texts[] = {"", "Apple", "\xC4\x84\xC5\xBEuolas", "banana", "Banana 2",
                                        "\xC4\x8C" "ia", "zebra", "\xC5\xBD" "em\xC4\x97", "\xD0\xB0",
                                        "\xD0\x91"};
    static const char *const numbers[] = {"-1000000000000000000000", "-12", "-3,5", "-3.25", "0",
                                          "0,05", ".5", "2,5", "007", "31 h", "31.10",
                                          "99999999999999999999", "never"};

    for (size_t a = 0; a < sizeof texts / sizeof *texts; a++)
        for (size_t b = 0; b < sizeof texts / sizeof *texts; b++) {
            int result = tti_compare_texts(texts[a], texts[b]);
            CHECK((result < 0) == (a < b) && (result == 0) == (a == b));
        }
    for (size_t a = 0; a < sizeof numbers / sizeof *numbers; a++)
        for (size_t b = 0; b < sizeof numbers / sizeof *numbers; b++) {
            int result = tti_compare_numbers(numbers[a], numbers[b]);
            CHECK((result < 0) == (a < b) && (result == 0) == (a == b));
        }
    CHECK(tti_compare_numbers("-0", "0,00") == 0);
    CHECK(tti_compare_texts("\xFF\xFE", "a") != 0); /* broken bytes are no reason to crash */
}

static void check_list(void)
{
    int list = tt_list(window);
    int tag = 5;

    CHECK(value(list) == -1 && tt_count(list) == 0);
    CHECK(tt_add(list, "Pine") == 0 && tt_add(list, "MDF") == 1 && tt_add(list, "Plywood") == 2);
    CHECK(tt_add(list, "Acrylic") == 3);
    CHECK(tt_set_entry_enabled(list, 1, 0) == 0);
    settle();

    /* The keyboard: over the disabled one, not beyond the ends, and by letter. */
    CHECK(tt_set_focus(list) == 0);
    count(TT_EVENT_CHANGE);
    key(window, TT_KEY_DOWN, 0);
    CHECK(value(list) == 0 && count(TT_EVENT_CHANGE) == 1);
    key(window, TT_KEY_DOWN, 0);
    CHECK(value(list) == 2);
    key(window, TT_KEY_END, 0);
    key(window, TT_KEY_DOWN, 0);
    CHECK(value(list) == 3);
    key(window, TT_KEY_HOME, 0);
    key(window, TT_KEY_UP, 0);
    CHECK(value(list) == 0);
    key(window, 'p', 0);
    CHECK(value(list) == 2);
    key(window, 'P', TT_SHIFT);
    CHECK(value(list) == 0);
    key(window, 'm', 0); /* disabled */
    CHECK(value(list) == 0 && count(TT_EVENT_KEY) == 1);
    CHECK(count(TT_EVENT_ACTIVATE) == 0);
    key(window, TT_KEY_ENTER, 0);
    CHECK(count(TT_EVENT_ACTIVATE) == 1);
    key(window, TT_KEY_DELETE, 0); /* for the program */
    CHECK(count(TT_EVENT_KEY) == 1);

    /* The pointer. */
    click_row(list, 1, 0, 1000);
    CHECK(value(list) == 0);
    click_row(list, 2, 0, 2000);
    CHECK(value(list) == 2 && count(TT_EVENT_CHANGE) == 1);
    click_row(list, 2, 0, 2100);
    CHECK(count(TT_EVENT_ACTIVATE) == 1);
    click_row(list, 2, 0, 4000);
    CHECK(count(TT_EVENT_ACTIVATE) == 0 && count(TT_EVENT_CHANGE) == 0);
    /* Quickly on two different ones is not twice on one. */
    click_row(list, 3, 0, 6000);
    click_row(list, 2, 0, 6100);
    CHECK(count(TT_EVENT_ACTIVATE) == 0 && value(list) == 2);
    /* Also if they come to lie at the same place. */
    click_row(list, 3, 0, 8000);
    tt_set_value(list, 0);
    click_row(list, 3, 0, 8100);
    CHECK(count(TT_EVENT_ACTIVATE) == 0 && value(list) == 3);
    click_row(list, 2, 0, 9000);
    count(TT_EVENT_CHANGE);

    /* What the program does is not reported. */
    CHECK(tt_set_value(list, 3) == 0 && tt_set_tag(list, 3, 77) == 0);
    CHECK(tt_set_value(list, 4) == TT_ERROR_VALUE && tt_set_value(list, -2) == TT_ERROR_VALUE);
    CHECK(tt_remove(list, 1) == 0 && value(list) == 2);
    CHECK(tt_tag(list, 2, &tag) == 0 && tag == 77);
    CHECK(tt_tag(list, 1, &tag) == 0 && tag == 0);
    CHECK(strcmp(cell(list, 2, 0), "Acrylic") == 0);
    CHECK(tt_remove(list, 2) == 0 && value(list) == -1 && tt_count(list) == 2);
    CHECK(tt_remove(list, 2) == TT_ERROR_VALUE);
    CHECK(count(TT_EVENT_CHANGE) == 0);
    CHECK(tt_set_cell(list, 0, 0, "Oak") == 0 && strcmp(cell(list, 0, 0), "Oak") == 0);
    CHECK(tt_set_cell(list, 0, 1, "x") == TT_ERROR_VALUE);
    CHECK(tt_clear(list) == 0 && tt_count(list) == 0 && value(list) == -1);
    key(window, TT_KEY_DOWN, 0);
    key(window, TT_KEY_ENTER, 0);
    settle();
    CHECK(has_frame(list));
    CHECK(tt_set_enabled(list, 0) == 0 && tt_set_focus(list) == TT_ERROR_VALUE);
    point(TTI_PRESS, list);
    point(TTI_RELEASE, list);
    CHECK(pressed() == 0 && value(list) == -1);
}

static void check_several(void)
{
    int list = tt_list(window);

    for (int i = 0; i < 8; i++)
        tt_add(list, "Row");
    CHECK(tt_set_multiple(list, 1) == 0);
    CHECK(tt_set_size(list, 100, 300) == 0);
    CHECK(tt_set_entry_enabled(list, 4, 0) == 0);
    settle();
    click_row(list, 2, 0, 0);
    CHECK(strcmp(selected(list), "00100000") == 0 && value(list) == 2);
    click_row(list, 6, TT_SHIFT, 0);
    CHECK(strcmp(selected(list), "00110110") == 0 && value(list) == 6);
    click_row(list, 0, TT_SHIFT, 0); /* still from the same row */
    CHECK(strcmp(selected(list), "11100000") == 0);
    click_row(list, 6, TT_CTRL, 0);
    CHECK(strcmp(selected(list), "11100010") == 0 && value(list) == 6);
    count(TT_EVENT_CHANGE);
    click_row(list, 6, TT_CTRL, 0);
    CHECK(strcmp(selected(list), "11100000") == 0 && value(list) == 0);
    CHECK(count(TT_EVENT_CHANGE) == 1);

    key(window, TT_KEY_HOME, 0);
    CHECK(strcmp(selected(list), "10000000") == 0);
    key(window, TT_KEY_DOWN, TT_SHIFT);
    CHECK(strcmp(selected(list), "11000000") == 0);
    key(window, TT_KEY_DOWN, TT_CTRL);
    key(window, TT_KEY_DOWN, TT_CTRL);
    CHECK(strcmp(selected(list), "11000000") == 0);
    key(window, ' ', TT_CTRL);
    CHECK(strcmp(selected(list), "11010000") == 0 && value(list) == 3);
    settle();
    CHECK(is_drawn_completely());
    key(window, 'a', TT_CTRL);
    CHECK(strcmp(selected(list), "11110111") == 0);

    CHECK(tt_set_selected(list, 3, 0) == 0 && tt_selected(list, 3) == 0);
    CHECK(tt_selected(list, 8) == TT_ERROR_VALUE);
    CHECK(tt_set_value(list, 5) == 0 && strcmp(selected(list), "00000100") == 0);
    CHECK(tt_remove(list, 5) == 0 && value(list) == -1 && strcmp(selected(list), "0000000") == 0);
    CHECK(tt_set_value(list, 1) == 0 && tt_set_multiple(list, 0) == 0);
    CHECK(value(list) == 1 && tt_selected(list, 1) == 1 && tt_selected(list, 0) == 0);
}

static void check_table(void)
{
    static const int order[] = {2, 0, 1};
    static const int wrong[] = {2, 0, 2};
    int table = tt_table(window, 3);
    int down = -1;

    CHECK(tt_set_column(table, 0, "Name", TT_COLUMN_SORT_TEXT) == 0);
    CHECK(tt_set_column(table, 1, "Hours", TT_COLUMN_SORT_NUMBER | TT_COLUMN_RIGHT) == 0);
    CHECK(tt_set_column(table, 2, "Own", TT_COLUMN_SORT_OWN) == 0);
    CHECK(tt_set_column(table, 3, "x", 0) == TT_ERROR_VALUE);
    CHECK(tt_set_column(table, 0, "x", TT_COLUMN_SORT_TEXT | TT_COLUMN_SORT_OWN) == TT_ERROR_VALUE);
    CHECK(tt_set_column(table, 0, "x", 64) == TT_ERROR_VALUE);
    for (int i = 0; i < 3; i++) {
        static const char *const names[] = {"b", "c", "a"};
        static const char *const hours[] = {"10", "9", "100"};
        CHECK(tt_add(table, names[i]) == i && tt_set_cell(table, i, 1, hours[i]) == 0);
    }
    CHECK(tt_sorted(table, &down) == -1);
    CHECK(tt_set_value(table, 1) == 0);
    CHECK(strcmp(shown(table), "bca") == 0);
    count(0);

    click(table, tti_rows_heading(it(table), 0).x + 12, tti_rows_heading(it(table), 0).y + 5, 0);
    CHECK(count(TT_EVENT_SORT) == 1);
    CHECK(tt_sorted(table, &down) == 0 && down == 0 && strcmp(shown(table), "abc") == 0);
    CHECK(value(table) == 1); /* the same row, elsewhere */
    click(table, tti_rows_heading(it(table), 0).x + 12, tti_rows_heading(it(table), 0).y + 5, 0);
    CHECK(tt_sorted(table, &down) == 0 && down == 1 && strcmp(shown(table), "cba") == 0);
    click(table, tti_rows_heading(it(table), 1).x + 12, tti_rows_heading(it(table), 1).y + 5, 0);
    CHECK(tt_sorted(table, &down) == 1 && down == 0 && strcmp(shown(table), "cba") == 0);

    /* It stays sorted. */
    CHECK(tt_add(table, "d") == 3 && tt_set_cell(table, 3, 1, "9,5") == 0);
    CHECK(strcmp(shown(table), "cdba") == 0);
    CHECK(tt_set_cell(table, 1, 1, "1000") == 0 && strcmp(shown(table), "dbac") == 0);
    CHECK(tt_set_order(table, order, 3) == TT_ERROR_VALUE);
    CHECK(tt_remove(table, 3) == 0 && strcmp(shown(table), "bac") == 0);

    /* The keys go by what is seen. */
    CHECK(tt_set_value(table, 0) == 0 && tt_set_focus(table) == 0);
    key(window, TT_KEY_DOWN, 0);
    CHECK(value(table) == 2);

    /* The program sorts. */
    CHECK(tt_sort(table, 2, 0) == 0 && tt_set_order(table, order, 3) == 0);
    CHECK(strcmp(shown(table), "abc") == 0);
    CHECK(tt_set_order(table, wrong, 3) == TT_ERROR_VALUE);
    CHECK(tt_set_order(table, order, 2) == TT_ERROR_VALUE);
    CHECK(tt_set_order(table, NULL, 3) == TT_ERROR_VALUE && strcmp(shown(table), "abc") == 0);
    CHECK(tt_sort(table, -1, 0) == 0 && strcmp(shown(table), "bca") == 0);
    CHECK(tt_sort(table, 3, 0) == TT_ERROR_VALUE);
    CHECK(tt_set_column(table, 0, "", 0) == 0 && tt_sort(table, 0, 0) == TT_ERROR_VALUE);
    settle();
    CHECK(is_drawn_completely());
}

/* The columns fill the table, and none sticks out, however long the texts are. */
static void check_columns(void)
{
    static const char *const names[] = {"a", "b", "c", "d", "e"};
    char wide[300];
    int table = tt_table(window, 3);
    int down;
    const tti_column *columns;

    memset(wide, 'W', sizeof wide - 1);
    wide[sizeof wide - 1] = '\0';
    tt_set_column(table, 0, "Number", TT_COLUMN_SORT_NUMBER);
    for (int i = 0; i < 5; i++)
        tt_add(table, i % 2 ? "1" : "2");
    for (int i = 0; i < 5; i++)
        tt_set_cell(table, i, 1, names[i]);
    settle();
    columns = it(table)->entries->headings;
    CHECK(columns[0].start == 0 && columns[1].start == columns[0].width);
    CHECK(columns[2].start + columns[2].width == tti_layout_body(it(table)).width);
    tt_set_cell(table, 0, 1, wide);
    tt_set_cell(table, 0, 2, wide);
    settle();
    CHECK(columns[2].start + columns[2].width <= tti_layout_body(it(table)).width);
    CHECK(columns[2].start + columns[2].width > tti_layout_body(it(table)).width - 3);
    CHECK(columns[1].width == columns[2].width && columns[0].width > 60);

    /* Equal ones stay as they were added, in both directions. */
    for (int descending = 0; descending < 2; descending++) {
        static const int expected[][5] = {{1, 3, 0, 2, 4}, {0, 2, 4, 1, 3}};
        tt_sort(table, 0, descending);
        settle();
        CHECK(tt_sorted(table, &down) == 0 && down == descending);
        for (int i = 0; i < 5; i++)
            CHECK(tti_entries_at(it(table)->entries, i) == expected[descending][i]);
    }
}

/* A panel with nothing but a table: the table fills it. */
static void check_bare(void)
{
    int panel = tt_panel(window, "Panel");
    int table = tt_table(panel, 1);
    tti_rect inside;

    settle();
    inside = tti_layout_inside(it(panel));
    CHECK(it(table)->rect.x == inside.x && it(table)->rect.width == inside.width);
    CHECK(it(table)->rect.y == inside.y && it(table)->rect.height == inside.height);
    CHECK(tti_layout_frame(it(table)) == 0);
    tt_label(panel, "Not alone any more");
    settle();
    CHECK(tti_layout_frame(it(table)) > 0 && it(table)->rect.x > inside.x);
}

static double seconds(void)
{
    struct timespec now;

    clock_gettime(CLOCK_MONOTONIC, &now);
    return (double)now.tv_sec + (double)now.tv_nsec / 1e9;
}

static void check_large_table(void)
{
    int table = tt_table(window, 5);
    int width;
    int size;
    double start = seconds();
    char text[40];

    tt_set_column(table, 0, "Number", TT_COLUMN_SORT_NUMBER);
    tt_set_column(table, 1, "Text", TT_COLUMN_SORT_TEXT);
    for (int i = 0; i < 10000; i++) {
        snprintf(text, sizeof text, "%d", i * 7919 % 10000);
        CHECK(tt_add(table, text) == i);
        for (int k = 1; k < 5; k++) {
            snprintf(text, sizeof text, "Text %d of %d", i * 7 % 1000, k);
            tt_set_cell(table, i, k, text);
        }
    }
    settle();
    tt_sort(table, 0, 0);
    settle();
    CHECK(tti_entries_at(it(table)->entries, 0) == 0);
    for (int i = 1; i < 10000; i++)
        CHECK(atoi(cell(table, tti_entries_at(it(table)->entries, i), 0)) == i);
    tt_sort(table, 1, 1);
    settle();
    printf("10000 rows: %.0f ms\n", (seconds() - start) * 1000);

    /* To the end and back, and the chosen row can be seen. */
    CHECK(tt_set_focus(table) == 0);
    key(window, TT_KEY_END, 0);
    settle();
    CHECK(it(table)->offset == it(table)->content - it(table)->seen);
    key(window, TT_KEY_PAGE_UP, 0);
    key(window, TT_KEY_PAGE_UP, 0);
    settle();
    CHECK(is_drawn_completely());
    tt_set_value(table, 5000);
    CHECK(tti_rows_rect(it(table), 5000).y >= it(table)->rect.y + TTI_TABLE_HEADING);
    CHECK(tti_rows_rect(it(table), 5000).y + TTI_TABLE_ROW <=
          it(table)->rect.y + it(table)->rect.height);
    /* A longer text never makes the window larger. */
    width = tti_windows[place_of(window)].least_width;
    tt_set_cell(table, 1, 2, "A text that is much, much longer than all the others in this table");
    settle();
    CHECK(tti_windows[place_of(window)].least_width == width);
    /* A cell that changes all the time does not fill the memory. */
    size = it(table)->entries->used - it(table)->entries->lost;
    for (int i = 0; i < 200000; i++)
        tt_set_cell(table, 3, 3, i % 2 ? "one" : "another one");
    CHECK(it(table)->entries->size <= 2 * size + 60000);
    CHECK(strcmp(cell(table, 3, 3), "one") == 0 && strcmp(cell(table, 4, 4), "Text 28 of 4") == 0);
}

static void check_log(void)
{
    int log = tt_log(window, 5);
    char text[200];

    CHECK(tt_log(window, 0) == TT_ERROR_VALUE);
    CHECK(tt_add(log, "") == 0 && tt_add(log, "2") == 0 && tt_add(log, "3") == 0);
    tt_text(log, text, sizeof text);
    CHECK(strcmp(text, "\n2\n3") == 0);
    tt_add(log, "4");
    tt_add(log, "5\n6");
    tt_text(log, text, sizeof text);
    CHECK(strcmp(text, "2\n3\n4\n5\n6") == 0);
    tt_add(log, "a\nb\nc\nd\ne\nf"); /* more than it keeps: only this */
    tt_text(log, text, sizeof text);
    CHECK(strcmp(text, "a\nb\nc\nd\ne\nf") == 0);
    tt_add(log, "");
    tt_add(log, "");
    tt_text(log, text, sizeof text);
    CHECK(strcmp(text, "d\ne\nf\n\n") == 0);
    CHECK(tt_clear(log) == 0 && tt_text(log, NULL, 0) == 0);
    tt_add(log, "x");
    tt_text(log, text, sizeof text);
    CHECK(strcmp(text, "x") == 0);
    CHECK(tt_set_text(log, "x") == TT_ERROR_HANDLE && tt_set_read_only(log, 0) == TT_ERROR_HANDLE);

    /* The keys of buttons work while the log has the keyboard. */
    CHECK(tt_set_focus(log) == 0);
    count(0);
    key(window, 's', 0);
    CHECK(count(TT_EVENT_KEY) == 1);
}

static void check_long_log(void)
{
    int log = tt_log(window, 1000);
    char text[60];
    int offset;
    int line;
    double start = seconds();

    for (int i = 0; i < 3000; i++) {
        snprintf(text, sizeof text, "Line %d", i);
        tt_add(log, text);
        if (i == 1500)
            settle();
    }
    settle();
    printf("3000 lines: %.0f ms\n", (seconds() - start) * 1000);
    /* It shows the end. */
    CHECK(it(log)->offset > 0 && it(log)->offset == it(log)->content - it(log)->seen);
    CHECK(it(log)->field->line_count == 1000);
    tt_add(log, "One more");
    settle();
    CHECK(it(log)->offset == it(log)->content - it(log)->seen);
    /* Who has scrolled back keeps the same lines, also when old ones go. */
    tti_input_scroll_to(tti_item_find(log), it(log)->content / 2);
    offset = it(log)->offset;
    line = it(log)->field->lines[offset / TTI_LOG_LINE];
    memcpy(text, it(log)->field->editor.bytes + line, 9);
    tt_add(log, "And another");
    CHECK(it(log)->offset == offset - TTI_LOG_LINE);
    line = it(log)->field->lines[it(log)->offset / TTI_LOG_LINE];
    CHECK(memcmp(text, it(log)->field->editor.bytes + line, 9) == 0);
    settle();
    CHECK(is_drawn_completely());
    /* More bytes than there is room for. */
    for (int i = 0; i < 150; i++) {
        static char longest[10001];
        memset(longest, 'a' + i % 26, 10000);
        longest[4999] = ' ';
        CHECK(tt_add(log, longest) == 0);
    }
    CHECK(tt_text(log, NULL, 0) <= 1000000 && tt_text(log, NULL, 0) > 900000);
    settle();
    CHECK(is_drawn_completely());
}

static void check_picture(void)
{
    static uint32_t pixels[20 * 10];
    static const unsigned char bits[] = {0x80, 0x01, 0xFF, 0xFF};
    int colours = tt_window("Colours", TT_COLOURS_FULL);
    int picture = tt_picture(window);
    int other = tt_picture(colours);
    int width = 0;
    int height = 0;
    int sizes = 0;
    tti_coloured part;
    tti_rect at;

    /* The first size arrives by itself. */
    CHECK(tt_picture_size(picture, &width, &height) == 0);
    CHECK(tt_show(colours) == 0);
    while (tt_wait(&event, 60) > 0)
        sizes += event.type == TT_EVENT_SIZE && event.item == other;
    CHECK(sizes >= 1);
    CHECK(tt_picture_size(other, &width, &height) == 0 && width > 0 && height > 0);

    /* What is wrong changes nothing. */
    CHECK(tt_set_picture(picture, TT_PICTURE_BITS, 16, 2, 2, bits) == 0);
    CHECK(tt_set_picture(picture, TT_PICTURE_RGB, 20, 10, 80, pixels) == TT_ERROR_COLOURS);
    CHECK(tt_set_picture(picture, TT_PICTURE_BITS, 17, 2, 2, bits) == TT_ERROR_VALUE);
    CHECK(tt_set_picture(picture, 3, 16, 2, 2, bits) == TT_ERROR_VALUE);
    CHECK(tt_set_picture(picture, TT_PICTURE_BITS, 0, 2, 2, bits) == TT_ERROR_VALUE);
    CHECK(tt_set_picture(picture, TT_PICTURE_BITS, 16, 40000, 2, bits) == TT_ERROR_VALUE);
    CHECK(tt_set_picture(picture, TT_PICTURE_BITS, 16, 2, 2, NULL) == TT_ERROR_VALUE);
    CHECK(tt_set_picture(window, TT_PICTURE_BITS, 16, 2, 2, bits) == TT_ERROR_HANDLE);
    CHECK(it(picture)->image->width == 16 && it(picture)->image->bits[0] == 0x01 &&
          it(picture)->image->bits[1] == 0x80);

    /* In the middle, and too large ones are cut on both sides. */
    pixels[0] = 0x123456;
    CHECK(tt_set_picture(other, TT_PICTURE_RGB, 20, 10, 80, pixels) == 0);
    settle();
    at = tti_image_place(it(other));
    CHECK(tti_window_coloured(it(other)->window, -1, (tti_rect){0, 0, 5000, 5000}, &part) >= 0);
    CHECK(part.rect.x == at.x + (at.width - 20) / 2 && part.rect.y == at.y + (at.height - 10) / 2);
    CHECK(part.rect.width == 20 && part.rect.height == 10 && part.pixels[0] == 0x123456);
    CHECK(tti_window_coloured(it(other)->window, tti_item_find(other),
                              (tti_rect){0, 0, 5000, 5000}, &part) == -1);
    CHECK(tti_window_coloured(it(other)->window, -1,
                              (tti_rect){at.x + (at.width - 20) / 2 + 5, 0, 1, 5000}, &part) >= 0);
    CHECK(part.rect.width == 1 &&
          part.pixels == it(other)->image->pixels + 5);
    {
        size_t size = 1000 * 900 * sizeof(uint32_t);
        uint32_t *large = calloc(1, size);
        CHECK(large != NULL && tt_set_picture(other, TT_PICTURE_RGB, 1000, 900, 4000, large) == 0);
        free(large);
    }
    settle();
    CHECK(tti_window_coloured(it(other)->window, -1, (tti_rect){0, 0, 5000, 5000}, &part) >= 0);
    CHECK(memcmp(&part.rect, &at, sizeof at) == 0);
    /* An ordinary one in a window with colours. */
    CHECK(tt_set_picture(other, TT_PICTURE_BITS, 16, 2, 2, bits) == 0);
    settle();
    CHECK(tti_window_coloured(it(other)->window, -1, (tti_rect){0, 0, 5000, 5000}, &part) == -1);
    CHECK(tt_set_picture(other, 0, 0, 0, 0, NULL) == 0);
    settle();
    CHECK(tt_close(colours) == 0);
}

/* A dialog has the colours of its window. */
static void check_colours(void)
{
    static const uint32_t pixel = 0xFF0000;
    int colours = tt_window("Colours", 0);
    int dialog;

    CHECK(colours > 0);
    dialog = tt_dialog(colours, "Dialog");
    CHECK(tt_set_picture(tt_picture(dialog), TT_PICTURE_RGB, 1, 1, 4, &pixel) == 0);
    dialog = tt_dialog(window, "Dialog");
    CHECK(tt_set_picture(tt_picture(dialog), TT_PICTURE_RGB, 1, 1, 4, &pixel) == TT_ERROR_COLOURS);
    CHECK(tt_close(colours) == 0);
}

static void with_window(void (*check)(void))
{
    window = tt_window("Data", TT_COLOURS_2);
    CHECK(window > 0 && tt_set_size(window, 700, 420) == 0 && tt_show(window) == 0);
    settle();
    check();
    settle();
    CHECK(tt_close(window) == 0);
}

int main(void)
{
    check_comparing();
    CHECK(tt_init(TT_API_1) == 0);
    check_frame_after_click();
    with_window(check_list);
    with_window(check_several);
    with_window(check_table);
    with_window(check_columns);
    with_window(check_bare);
    with_window(check_large_table);
    with_window(check_log);
    with_window(check_long_log);
    with_window(check_picture);
    with_window(check_colours);
    tt_quit();
    return check_failures != 0;
}
