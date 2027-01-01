/* Lists, tables, logs and pictures. */
#include "area_rows.h"
#include "compare.h"
#include "field.h"
#include "image.h"
#include "menu.h"
#include "places.h"
#include "redraw.h"
#include "rows.h"
#include "user.h"

#include <locale.h>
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

/* Is a before b in this language? */
static int is_before(const char *language, const char *a, const char *b)
{
    int result;

    setenv("LC_ALL", language, 1);
    tti_compare_stop();
    result = tti_compare_texts(a, b);
    CHECK((tti_compare_texts(b, a) < 0) == (result > 0));
    CHECK(tti_compare_texts(a, a) == 0);
    return result < 0;
}

static const char *in_table(const void *texts, int number)
{
    return ((const char *const *)texts)[number];
}

/* The prepared keys say the same as the comparison, for each pair, also of broken texts. */
static void check_keys(const char *language, int are_names)
{
    enum { TEXTS = 300, PARTS = 15 };
    static const char *const any[PARTS] = {"a", "B", "\xC4\x8C", "\xC5\xA1", "y", "i", " ", "-",
                                           "7", "10", "\xFF", "\xE4\xBA\x9C", "\xD0\x96", "_", ""};
    static const char *const of_names[PARTS] = {"a", "B", "\xC4\x8C", "y", " ", "-", "\xFF", "0",
                                                "0", "00", "1", "2", "7", "10", "99"};
    const char *const *parts = are_names ? of_names : any;
    static char texts[TEXTS][400];
    const char *table[TEXTS];
    tti_keys keys;
    unsigned number = 7;
    int wrong = 0;

    for (int i = 0; i < TEXTS; i++) {
        char *end = texts[i];
        if (are_names && i % 4 == 0) { /* longer than the name of a file can be */
            memset(end, 'a', 300);
            end += 300;
        }
        for (int length = i % 13; length > 0; length--) {
            number = number * 1103515245u + 12345u;
            end = tti_append(end, parts[(number >> 16) % PARTS]);
        }
        table[i] = texts[i];
    }
    setenv("LC_ALL", language, 1);
    tti_compare_stop();
    tti_keys_make(&keys, TEXTS, in_table, table, are_names);
    CHECK(strcmp(language, "C") != 0 || keys.bytes == NULL);
    for (int a = 0; a < TEXTS; a++)
        for (int b = 0; b < TEXTS; b++) {
            int with = tti_keys_compare(&keys, a, table[a], b, table[b]);
            int without = are_names ? tt_compare_names(table[a], table[b])
                                    : tti_compare_texts(table[a], table[b]);
            wrong += (with < 0) != (without < 0) || (with > 0) != (without > 0);
        }
    CHECK(wrong == 0);
    printf("%s, %s: %s keys, %d wrong\n", language, are_names ? "names" : "texts",
           keys.bytes == NULL ? "no" : "with", wrong);
    tti_keys_free(&keys);
}

/* Names of files: the numbers in them by their value, in each language. */
static void check_names(const char *language)
{
    static const char *const names[] = {
        "", "0", "1", "01b", "2", "10", "99999999999999999999", "100000000000000000000",
        "photo", "photo1", "photo1a", "photo002", "photo02", "photo2", "photo02b", "photo2c",
        "photo9.jpg", "photo10_2.jpg", "photo10_10.jpg", "photo100.jpg",
        "Resume 9", "r\xC3\xA9sum\xC3\xA9 10", "resume 11", "zebra"};
    enum { NAMES = sizeof names / sizeof *names };
    static char longer[3][1000];

    setenv("LC_ALL", language, 1);
    tti_compare_stop();
    for (int a = 0; a < NAMES; a++)
        for (int b = 0; b < NAMES; b++) {
            int result = tt_compare_names(names[a], names[b]);
            if ((result < 0) != (a < b) || (result == 0) != (a == b))
                fprintf(stderr, "%s: \"%s\" and \"%s\"\n", language, names[a], names[b]);
            CHECK((result < 0) == (a < b) && (result == 0) == (a == b));
        }
    CHECK(tt_compare_names(NULL, NULL) == 0 && tt_compare_names(NULL, "") == 0);
    CHECK(tt_compare_names(NULL, "a") < 0 && tt_compare_names("a", NULL) > 0);
    CHECK(tt_compare_names("a\xFF" "10", "a\xFF" "2") > 0);

    /* Longer than any file's name: 999 nines, 998 nines, and 1 with 997 zeros. */
    memset(longer[0], '9', 999);
    memset(longer[1], '9', 998);
    memset(longer[2], '0', 998);
    longer[2][0] = '1';
    CHECK(tt_compare_names(longer[0], longer[1]) > 0);
    CHECK(tt_compare_names(longer[2], longer[1]) < 0);
    CHECK(tt_compare_names("2", longer[2]) < 0);
}

static void check_languages(void)
{
    const char *before = getenv("LC_ALL");
    char *old = before == NULL ? NULL : tti_text_copy(before);
    locale_t lithuanian = newlocale(LC_COLLATE_MASK, "lt_LT.UTF-8", (locale_t)0);

    /* Without a language, C with a caron is a C, and y comes last. */
    CHECK(is_before("C", "\xC4\x8C" "ia", "Cukrus") && is_before("C", "jis", "yla"));
    CHECK(is_before("no_SUCH.UTF-8", "\xC4\x8C" "ia", "Cukrus"));
    CHECK(is_before("C", "a", "B") && is_before("C", "A", "b"));
    CHECK(is_before("C.UTF-8", "a", "B") && is_before("C.UTF-8", "A", "b"));
    if (lithuanian != (locale_t)0) {
        freelocale(lithuanian);
        /* A letter of its own; and y stands with i. Not every system knows it. */
        if (is_before("lt_LT.UTF-8", "Cukrus", "\xC4\x8C" "ia")) {
            CHECK(is_before("lt_LT.UTF-8", "yla", "jis"));
            /* Broken bytes come last, whatever they are. */
            CHECK(is_before("lt_LT.UTF-8", "zebra", "a\xFF"));
        } else {
            printf("This system does not sort in Lithuanian.\n");
        }
        CHECK(is_before("lt_LT.UTF-8", "a", "B") && is_before("lt_LT.UTF-8", "A", "b"));
        CHECK(is_before("lt_LT.UTF-8", "a\xFE", "a\xFF"));
    } else {
        printf("Lithuanian is not installed: not tested.\n");
    }
    for (int i = 0; i < 3; i++) {
        static const char *const names[] = {"C", "en_US.UTF-8", "lt_LT.UTF-8"};
        check_keys(names[i], 0);
        check_keys(names[i], 1);
        check_names(names[i]);
    }
#ifdef TWOTONE_HAS_STRCOLL_L
    /* All capitals come first there, and still it is an order of its own. Not everybody has
     * these; then ours is as good. */
    for (int i = 0; i < 2; i++) {
        static const char *const names[] = {"ja_JP.UTF-8", "ko_KR.UTF-8"};
        locale_t which = newlocale(LC_ALL_MASK, names[i], (locale_t)0);
        if (which == (locale_t)0)
            continue;
        if (strcoll_l("B", "a", which) < 0 &&
            strcoll_l("\xE4\xBA\x9C", "\xE4\xB8\x80", which) < 0)
            CHECK(is_before(names[i], "\xE4\xBA\x9C", "\xE4\xB8\x80"));
        else
            printf("%s: not tested.\n", names[i]);
        freelocale(which);
    }
#endif
    CHECK(strcmp(setlocale(LC_ALL, NULL), "C") == 0); /* the program's settings stay */
    if (old == NULL)
        unsetenv("LC_ALL");
    else
        setenv("LC_ALL", old, 1);
    free(old);
    tti_compare_stop();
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
    /* Of several, Enter means the one where the keyboard is, and only that has to be enabled. */
    CHECK(tt_set_entry_enabled(list, 1, 0) == 0 && tt_set_value(list, 1) == 0);
    CHECK(tt_set_selected(list, 3, 1) == 0 && value(list) == 1);
    key(window, TT_KEY_DOWN, TT_CTRL);
    key(window, TT_KEY_DOWN, TT_CTRL);
    CHECK(it(list)->cursor == 3 && value(list) == 1);
    count(0);
    key(window, TT_KEY_ENTER, 0);
    CHECK(count(TT_EVENT_ACTIVATE) == 1 && value(list) == 3);
    CHECK(strcmp(selected(list), "0101000") == 0);
    CHECK(tt_set_entry_enabled(list, 1, 1) == 0);
    /* Where it is not chosen, the last one counts. */
    key(window, TT_KEY_UP, TT_CTRL);
    CHECK(it(list)->cursor == 2);
    key(window, TT_KEY_ENTER, 0);
    CHECK(count(TT_EVENT_ACTIVATE) == 1 && value(list) == 3);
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
    tt_add(log, "a\nb\nc\nd\ne\nf"); /* more than it keeps */
    tt_text(log, text, sizeof text);
    CHECK(strcmp(text, "b\nc\nd\ne\nf") == 0);
    tt_add(log, "");
    tt_add(log, "");
    tt_text(log, text, sizeof text);
    CHECK(strcmp(text, "d\ne\nf\n\n") == 0);
    tt_add(log, "1\n2\n3\n4\n\n6\n"); /* seven, two of them are empty */
    tt_text(log, text, sizeof text);
    CHECK(strcmp(text, "3\n4\n\n6\n") == 0);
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
    int64_t offset;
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
    CHECK(it(log)->field->breaks.rows == 1000);
    tt_add(log, "One more");
    settle();
    CHECK(it(log)->offset == it(log)->content - it(log)->seen);
    /* Who has scrolled back keeps the same lines, also when old ones go. */
    tti_input_scroll_to(tti_item_find(log), it(log)->content / 2);
    offset = it(log)->offset;
    line = (int)row_start(it(log)->field, offset / TTI_LOG_LINE);
    tti_pieces_copy(&it(log)->field->editor.text, line, text, 9);
    tt_add(log, "And another");
    CHECK(it(log)->offset == offset - TTI_LOG_LINE);
    line = (int)row_start(it(log)->field, it(log)->offset / TTI_LOG_LINE);
    CHECK(memcmp(text, tti_pieces_view(&it(log)->field->editor.text, line, 9), 9) == 0);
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

static int list_of(int rows)
{
    int list = tt_list(window);

    for (int i = 0; i < rows; i++)
        tt_add(list, "Row");
    settle();
    CHECK(tt_set_focus(list) == 0);
    return list;
}

/* Rows that nobody can choose do not hold up the keys. */
static void check_page_keys(void)
{
    int list = list_of(60);
    int page;

    tt_set_entry_heading(list, 0, 1);
    tt_set_entry_enabled(list, 59, 0);
    tt_set_value(list, 4);
    key(window, TT_KEY_PAGE_UP, 0);
    CHECK(value(list) == 1);
    tt_set_value(list, 57);
    key(window, TT_KEY_PAGE_DOWN, 0);
    CHECK(value(list) == 58);
    page = it(list)->seen / TTI_ROW_HEIGHT - 1;
    CHECK(page > 5);
    key(window, TT_KEY_PAGE_UP, 0);
    CHECK(value(list) == 58 - page);
    /* A heading that is none any more; and a row that never was one. */
    CHECK(tt_set_entry_heading(list, 0, 0) == 0 && tt_set_entry_heading(list, 59, 0) == 0);
    key(window, TT_KEY_HOME, 0);
    CHECK(value(list) == 0);
    key(window, TT_KEY_END, 0);
    CHECK(value(list) == 58);
    /* What is disabled is not opened, also if it was chosen before. */
    tt_set_entry_enabled(list, 58, 0);
    count(0);
    key(window, TT_KEY_ENTER, 0);
    CHECK(count(TT_EVENT_ACTIVATE) == 0);
}

static void check_same_value(void)
{
    int list = list_of(200);
    int offset;

    tt_set_value(list, 3);
    settle();
    tti_input_scroll_to(tti_item_find(list), 1000);
    offset = it(list)->offset;
    tt_set_value(list, 3); /* a program may do this all the time */
    settle();
    CHECK(offset == 1000 && it(list)->offset == offset);
    tt_set_careful(list, 1);
    for (int i = 0; i < 3; i++) {
        key(window, TT_KEY_DOWN, 0);
        tt_set_value(list, 3);
    }
    CHECK(it(list)->cursor == 6 && value(list) == 3);
    /* With several rows, it still chooses only that one. */
    tt_set_multiple(list, 1);
    tt_set_selected(list, 5, 1);
    CHECK(tt_set_value(list, 3) == 0 && tt_selected(list, 5) == 0 && tt_selected(list, 3) == 1);
}

static void check_removing(void)
{
    int list = list_of(300);
    tti_rect bar;
    tti_rect handle;
    int offset;

    /* The keyboard stays where the row was, so that one after the other can go. */
    tt_set_value(list, 50);
    settle();
    offset = it(list)->offset;
    tt_remove(list, 50);
    CHECK(value(list) == -1 && it(list)->cursor == 50);
    key(window, TT_KEY_DOWN, 0);
    CHECK(value(list) == 50 && it(list)->offset == offset);
    tt_remove(list, 50);
    key(window, TT_KEY_UP, 0);
    CHECK(value(list) == 49);
    tt_remove(list, 10);
    CHECK(value(list) == 48 && it(list)->cursor == 48);
    tt_set_value(list, 296);
    tt_remove(list, 296);
    CHECK(it(list)->cursor == 295);
    /* Where Shift counts from, too. */
    tt_set_multiple(list, 1);
    key(window, TT_KEY_HOME, 0);
    for (int i = 0; i < 5; i++)
        key(window, TT_KEY_DOWN, 0);
    tt_remove(list, 0);
    key(window, TT_KEY_DOWN, TT_SHIFT);
    CHECK(tt_selected(list, 3) == 0 && tt_selected(list, 4) == 1 && tt_selected(list, 5) == 1);
    CHECK(tt_selected(list, 6) == 0);
    /* Chosen and removed before it could be shown. */
    tt_set_multiple(list, 0);
    tt_set_value(list, 290);
    settle();
    tt_set_value(list, 100);
    tt_remove(list, 0);
    settle();
    CHECK(value(list) == 99 && tti_rows_rect(it(list), 99).y >= it(list)->rect.y);
    tt_set_value(list, 290);
    settle();
    offset = it(list)->offset;
    tt_add(list, "New");
    tt_set_value(list, 100); /* this one, too, before it could be shown */
    tt_remove(list, 0);
    settle();
    CHECK(offset > 200 * TTI_ROW_HEIGHT && value(list) == 99);
    CHECK(tti_rows_rect(it(list), 99).y >= it(list)->rect.y);
    /* A row far above goes: the user goes on seeing the same ones. */
    offset = tti_rows_rect(it(list), 105).y;
    tt_remove(list, 3);
    settle();
    CHECK(tti_rows_rect(it(list), 104).y == offset);

    /* The user goes on dragging the scroll bar while the program removes one. */
    bar = tti_layout_scroll_bar(it(list));
    handle = tti_scroll_handle(bar, (tti_scrolled){it(list)->offset, it(list)->seen,
                                                   it(list)->content, 0});
    tti_pointer(place_of(window), TTI_PRESS, handle.x + 3, handle.y + 3, 0);
    tti_pointer(place_of(window), TTI_MOVE, handle.x + 3, handle.y + 13, 0);
    offset = it(list)->offset;
    tt_remove(list, 0);
    settle();
    tti_pointer(place_of(window), TTI_MOVE, handle.x + 3, handle.y + 43, 0);
    CHECK(it(list)->offset > offset);
    tti_pointer(place_of(window), TTI_RELEASE, handle.x + 3, handle.y + 43, 0);
    /* After clearing, it begins at the top. */
    tt_clear(list);
    tt_add(list, "x");
    CHECK(it(list)->offset == 0 && it(list)->entries->headings[0].widest < 20);
    settle();
    CHECK(is_drawn_completely());
}

/* Sorting without a mouse. */
static void check_heading_keys(void)
{
    static const char *const names[] = {"b", "a", "c"};
    static const char *const sizes[] = {"1", "3", "2"};
    int table = tt_table(window, 4);

    tt_set_column(table, 0, "Name", TT_COLUMN_SORT_TEXT);
    tt_set_column(table, 1, "Plain", 0);
    tt_set_column(table, 2, "Size", TT_COLUMN_SORT_NUMBER);
    for (int i = 0; i < 3; i++) {
        tt_add(table, names[i]);
        tt_set_cell(table, i, 2, sizes[i]);
    }
    settle();
    CHECK(tt_set_focus(table) == 0);
    key(window, TT_KEY_DOWN, 0);
    CHECK(value(table) == 0);
    /* From the first row up to the headings. Nothing else gets chosen by that. */
    count(0);
    key(window, TT_KEY_UP, 0);
    settle();
    CHECK(is_drawn_completely());
    key(window, ' ', 0);
    CHECK(count(TT_EVENT_SORT) == 1 && strcmp(shown(table), "abc") == 0 && value(table) == 0);
    key(window, TT_KEY_ENTER, 0);
    CHECK(count(TT_EVENT_SORT) == 1 && strcmp(shown(table), "cba") == 0);
    key(window, TT_KEY_RIGHT, 0); /* over the one that does not sort */
    key(window, TT_KEY_RIGHT, 0);
    key(window, ' ', 0);
    CHECK(strcmp(shown(table), "bca") == 0);
    settle();
    CHECK(is_drawn_completely());
    /* Down again, to the row where the keyboard was. */
    key(window, TT_KEY_DOWN, 0);
    CHECK(value(table) == 0 && it(table)->entries->at_heading == -1);
    key(window, TT_KEY_DOWN, 0);
    CHECK(value(table) == 2);
    settle();
    CHECK(is_drawn_completely());
    /* Everything but the keys for the headings leads back to the rows. */
    key(window, TT_KEY_HOME, 0);
    key(window, TT_KEY_UP, 0);
    CHECK(it(table)->entries->at_heading == 2);
    tt_menu_item(tt_context_menu(table), "Open");
    tti_right(place_of(window), tti_rows_rect(it(table), 2).x + 9,
              tti_rows_rect(it(table), 2).y + 5, 0);
    settle();
    tti_menu_close();
    CHECK(it(table)->entries->at_heading == -1 && value(table) == 2);
    key(window, TT_KEY_HOME, 0);
    key(window, TT_KEY_UP, 0);
    click_row(table, 0, 0, 0);
    CHECK(it(table)->entries->at_heading == -1 && value(table) == 0);
    key(window, TT_KEY_HOME, 0);
    key(window, TT_KEY_UP, 0);
    CHECK(it(table)->entries->at_heading == 2);
    CHECK(tt_set_focus(tt_button(window, "Other")) == 0 && tt_set_focus(table) == 0);
    CHECK(it(table)->entries->at_heading == -1);
    tt_set_multiple(table, 1);
    key(window, TT_KEY_HOME, 0);
    key(window, TT_KEY_UP, 0);
    CHECK(it(table)->entries->at_heading == 2);
    key(window, TT_KEY_DOWN, TT_SHIFT);
    CHECK(it(table)->entries->at_heading == -1 && strcmp(selected(table), "101") == 0);
    tt_set_multiple(table, 0);
    settle();
    CHECK(is_drawn_completely());
    /* Without headings that sort, the arrow has nowhere to go. */
    tt_set_column(table, 0, "Name", 0);
    tt_set_column(table, 2, "Size", 0);
    key(window, TT_KEY_HOME, 0);
    key(window, TT_KEY_UP, 0);
    CHECK(it(table)->entries->at_heading == -1);
}

/* Sorted by a column that is another kind of column now; and the chosen row is seen
 * wherever it goes. */
static void check_sorting_again(void)
{
    int table = tt_table(window, 1);
    char text[20];

    tt_set_column(table, 0, "Name", TT_COLUMN_SORT_TEXT);
    for (int i = 0; i < 200; i++) {
        snprintf(text, sizeof text, "%d", i);
        tt_add(table, text);
    }
    tt_sort(table, 0, 0);
    settle();
    CHECK(tti_entries_at(it(table)->entries, 1) == 1);
    CHECK(tti_entries_at(it(table)->entries, 2) == 10);
    tt_set_column(table, 0, "Name", TT_COLUMN_SORT_NUMBER);
    settle();
    CHECK(tti_entries_at(it(table)->entries, 2) == 2);
    tt_set_value(table, 0);
    settle();
    click(table, tti_rows_heading(it(table), 0).x + 10, tti_rows_heading(it(table), 0).y + 5, 0);
    settle();
    CHECK(tti_entries_at(it(table)->entries, 199) == 0 && it(table)->offset > 0);
    CHECK(tti_rows_rect(it(table), 0).y + TTI_TABLE_ROW <=
          it(table)->rect.y + it(table)->rect.height);
}

/* The program sorts, after it was told to. The chosen row is seen then, too. */
static void check_own_sorting(void)
{
    enum { ROWS = 200 };
    int table = tt_table(window, 1);
    int order[ROWS];
    tti_rect row;

    tt_set_column(table, 0, "Name", TT_COLUMN_SORT_OWN);
    for (int i = 0; i < ROWS; i++) {
        tt_add(table, "Row");
        order[i] = ROWS - 1 - i;
    }
    settle();
    tt_set_focus(table);
    key(window, TT_KEY_DOWN, 0);
    count(0);
    key(window, TT_KEY_UP, 0);
    key(window, TT_KEY_ENTER, 0);
    CHECK(count(TT_EVENT_SORT) == 1 && it(table)->offset == 0);
    key(window, TT_KEY_ENTER, 0);
    CHECK(tt_wait(&event, 0) == 1 && event.type == TT_EVENT_SORT);
    CHECK(tt_set_order(table, order, ROWS) == 0);
    settle();
    row = tti_rows_rect(it(table), 0);
    CHECK(value(table) == 0 && it(table)->offset > 0);
    CHECK(row.y + row.height <= it(table)->rect.y + it(table)->rect.height);
    /* Somebody looks elsewhere, and goes back to the rows. */
    tti_input_scroll_to(tti_item_find(table), 0);
    key(window, TT_KEY_DOWN, 0);
    CHECK(it(table)->offset > 0);
    /* A program that never sorts has to leave the user alone later. */
    key(window, TT_KEY_HOME, 0);
    key(window, TT_KEY_UP, 0);
    CHECK(it(table)->entries->at_heading == 0);
    key(window, TT_KEY_ENTER, 0);
    tti_input_scroll_to(tti_item_find(table), 100);
    tt_add(table, "Row");
    settle();
    CHECK(it(table)->offset == 100);
    /* A sign for the direction in the heading does not take the keyboard away. */
    tt_set_column(table, 0, "Name, up", TT_COLUMN_SORT_OWN);
    CHECK(it(table)->entries->at_heading == 0);
    tt_set_column(table, 0, "Name", 0);
    CHECK(it(table)->entries->at_heading == -1);
    tt_set_column(table, 0, "Name", TT_COLUMN_SORT_OWN);
}

/* At the end of the list, Page Down is for the area around it. */
static void check_pages_around(void)
{
    int area = tt_scroll(window, "Area");
    int list = tt_list(area);

    for (int i = 0; i < 3; i++)
        tt_add(list, "Row");
    tt_set_size(area, 200, 100);
    for (int i = 0; i < 30; i++)
        tt_label(area, "Below it");
    settle();
    tt_set_focus(list);
    key(window, TT_KEY_END, 0);
    CHECK(value(list) == 2);
    tti_input_scroll_to(tti_item_find(area), 0);
    key(window, TT_KEY_PAGE_DOWN, 0);
    CHECK(it(area)->offset > 0);
}

/* A finger does not come down at exactly the same place. */
static void check_two_taps(void)
{
    int list = list_of(5);
    tti_rect row = tti_rows_rect(it(list), 2);

    count(0);
    click(list, row.x + 20, row.y + 4, 5000);
    click(list, row.x + 32, row.y + 16, 5250);
    CHECK(count(TT_EVENT_ACTIVATE) == 1);
    click(list, row.x + 20, row.y + 4, 9000);
    click(list, row.x + 20, row.y - 4, 9250); /* another row */
    CHECK(count(TT_EVENT_ACTIVATE) == 0 && value(list) == 1);
}

/* It follows its end from the beginning, also after it was cleared before it was shown.
 * Who has scrolled back reads on at the same place when the window gets narrower. */
static void check_log_place(void)
{
    int log = tt_log(window, 1000);
    char text[300];
    int before;
    int after;

    tt_clear(log);
    for (int i = 0; i < 300; i++) {
        snprintf(text, sizeof text, "%d and %s %s %s", i,
                 "some words that go on for much longer than one line can be in this window,",
                 "so that it has to be broken into several of them, and into even more when it",
                 "gets narrower than it was before");
        tt_add(log, text);
    }
    settle();
    CHECK(it(log)->offset > 0 && it(log)->offset == it(log)->content - it(log)->seen);
    tti_input_scroll_to(tti_item_find(log), it(log)->content / 2);
    before = (int)row_start(it(log)->field, it(log)->offset / TTI_LOG_LINE);
    resize_to(window, 420, 420);
    after = (int)row_start(it(log)->field, it(log)->offset / TTI_LOG_LINE);
    CHECK(after <= before && before - after < 100);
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
    /* The server may take its time. */
    for (int i = 0; i < 100 && sizes == 0; i++)
        while (tt_wait(&event, 100) > 0)
            sizes += event.type == TT_EVENT_SIZE && event.item == other;
    CHECK(sizes >= 1);
    CHECK(tt_picture_size(other, &width, &height) == 0 && width > 0 && height > 0);
    /* The window is arranged anew, but nothing gets another size. */
    CHECK(tt_set_size(other, 0, 0) == 0 && tti_windows[it(other)->window].arrange);
    CHECK(count(TT_EVENT_SIZE) == 0);

    /* What is wrong changes nothing. */
    CHECK(tt_set_picture(picture, TT_PICTURE_BITS, 16, 2, 2, bits) == 0);
    CHECK(tt_set_picture(picture, TT_PICTURE_RGB, 20, 10, 80, pixels) == TT_ERROR_COLOURS);
    CHECK(tt_set_picture(picture, TT_PICTURE_BITS, 17, 2, 2, bits) == TT_ERROR_VALUE);
    CHECK(tt_set_picture(picture, 4, 16, 2, 2, bits) == TT_ERROR_VALUE);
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
    CHECK(tti_window_coloured(it(other)->window,
                              tti_window_coloured(it(other)->window, -1,
                                                  (tti_rect){0, 0, 5000, 5000}, &part),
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

/* Every pixel of the inside belongs to one piece, and nothing of the frame does. */
static int pixels_with(int window_of, uint32_t ink, uint32_t paper, tti_rect *around)
{
    tti_coloured part;
    int count = 0;

    *around = (tti_rect){0, 0, 0, 0};
    for (int at = -1; (at = tti_window_coloured(place_of(window_of), at,
                                                (tti_rect){0, 0, 5000, 5000}, &part)) >= 0;) {
        CHECK(part.pixels == NULL && part.pair.ink == ink && part.pair.paper == paper);
        *around = tti_rect_around(*around, part.rect);
        count += part.rect.width * part.rect.height;
    }
    return count;
}

static void check_own_colours(void)
{
    enum { RED = 0xC00000, WHITE = 0xFFFFFF };
    int colours = tt_window("Colours", TT_COLOURS_FULL);
    int panel = tt_panel(colours, "Panel");
    int button = tt_button(panel, "Stop");
    int label = tt_label(panel, "Label");
    int check_box = tt_check(panel, "Check");
    int progress = tt_progress(panel);
    const tti_picture *shown = &tti_windows[place_of(colours)].picture;
    int pages = tt_pages(colours);
    int hidden;
    tti_rect around;
    tti_rect rect;

    tt_label(tt_page(pages, "First"), "x");
    hidden = tt_label(tt_page(pages, "Second"), "x");
    CHECK(tt_set_colours(tt_button(window, "x"), RED, WHITE) == TT_ERROR_COLOURS);
    CHECK(tt_set_colours(button, RED, RED) == TT_ERROR_VALUE);
    CHECK(tt_set_colours(button, RED, TT_COLOUR_OF_USER) == TT_ERROR_VALUE);
    CHECK(tt_set_colours(button, 0x1000000, WHITE) == TT_ERROR_VALUE);
    CHECK(tt_set_colours(button, -2, WHITE) == TT_ERROR_VALUE);
    CHECK(tt_set_colours(colours, RED, WHITE) == TT_ERROR_HANDLE);
    CHECK(tt_set_colours(panel, RED, WHITE) == TT_ERROR_HANDLE);
    CHECK(tt_set_colours(check_box, RED, WHITE) == TT_ERROR_HANDLE);
    CHECK(tt_set_colours(button + 65536, RED, WHITE) == TT_ERROR_HANDLE);
    CHECK(tti_windows[place_of(colours)].coloured == 0);

    CHECK(tt_set_colours(button, RED, WHITE) == 0 && tt_set_colours(button, RED, WHITE) == 0);
    CHECK(tti_windows[place_of(colours)].coloured == 1);
    CHECK(tt_show(colours) == 0);
    settle();
    rect = tti_rect_grown(it(button)->rect, -2);
    CHECK(pixels_with(colours, WHITE, RED, &around) == rect.width * rect.height - 4);
    CHECK(memcmp(&around, &rect, sizeof rect) == 0);
    /* Black at rest: then the red comes where the black is. */
    CHECK(tt_set_stop(button, 1) == 0);
    CHECK(pixels_with(colours, RED, WHITE, &around) == rect.width * rect.height - 4);
    CHECK(tt_set_enabled(button, 0) == 0);
    CHECK(pixels_with(colours, 0, 0, &around) == 0); /* disabled, it gives them up */
    CHECK(tt_set_stop(button, 0) == 0 && pixels_with(colours, 0, 0, &around) == 0);
    CHECK(tt_set_enabled(button, 1) == 0);
    CHECK(pixels_with(colours, WHITE, RED, &around) == rect.width * rect.height - 4);
    /* Only what can be seen, and nothing after it was taken away. */
    CHECK(tt_set_colours(button, TT_COLOUR_OF_USER, TT_COLOUR_OF_USER) == 0);
    CHECK(tt_set_colours(button, TT_COLOUR_OF_USER, TT_COLOUR_OF_USER) == 0);
    CHECK(tti_windows[place_of(colours)].coloured == 0);
    CHECK(pixels_with(colours, 0, 0, &around) == 0);
    CHECK(tt_set_colours(hidden, RED, WHITE) == 0);
    CHECK(pixels_with(colours, 0, 0, &around) == 0);
    CHECK(tt_set_value(pages, 1) == 0);
    settle();
    CHECK(pixels_with(colours, WHITE, RED, &around) > 0);
    CHECK(tt_set_value(pages, 0) == 0);
    CHECK(tt_set_colours(label, RED, WHITE) == 0);
    settle();
    CHECK(pixels_with(colours, WHITE, RED, &around) ==
          it(label)->rect.width * it(label)->rect.height);
    CHECK(tt_set_colours(label, TT_COLOUR_OF_USER, TT_COLOUR_OF_USER) == 0);

    /* Of a progress bar only what is done, also when the end is not known. */
    CHECK(tt_set_colours(progress, RED, WHITE) == 0 && tt_set_value(progress, 0) == 0);
    rect = tti_rect_grown(it(progress)->rect, -2);
    CHECK(pixels_with(colours, 0, 0, &around) == 0);
    CHECK(tt_set_value(progress, 50) == 0);
    CHECK(pixels_with(colours, RED, WHITE, &around) == rect.width / 2 * rect.height);
    CHECK(around.x == rect.x && around.y == rect.y);
    CHECK(tt_set_value(progress, 100) == 0);
    CHECK(pixels_with(colours, RED, WHITE, &around) == rect.width * rect.height);
    CHECK(tt_set_colours(progress, 0xFFFFFF, RED) == 0); /* like the paper: rather ink */
    CHECK(pixels_with(colours, 0, 0, &around) == 0);
    CHECK(tt_set_colours(progress, RED, WHITE) == 0);
    for (int i = 0; i < 40; i++) {
        int count;
        CHECK(tt_set_value(progress, -1) == 0);
        settle();
        count = pixels_with(colours, RED, WHITE, &around);
        CHECK(count > 0 && count < rect.width * rect.height);
        for (int x = around.x; x < around.x + around.width; x++)
            CHECK(shown->bits[(around.y + 1) * shown->stride + x / 8] >> x % 8 & 1);
    }
    CHECK(tt_close(colours) == 0);
}

/* With a light ink, a photograph is turned round and a drawing is not. */
static void check_photograph(void)
{
    static const unsigned char bits[] = {0x80, 0x01};
    int colours = tt_window("Photograph", TT_COLOURS_2);
    int picture = tt_picture(colours);
    tti_pair before = tti_scheme;

    for (int light = 0; light < 2; light++) {
        tti_scheme = light ? (tti_pair){0x33FF33, 0} : (tti_pair){0, 0xFFFFFF};
        CHECK(tt_set_picture(picture, TT_PICTURE_PHOTO, 16, 1, 2, bits) == 0);
        CHECK(it(picture)->image->bits[0] == (light ? 0xFE : 0x01));
        CHECK(it(picture)->image->bits[1] == (light ? 0x7F : 0x80));
        CHECK(tt_set_picture(picture, TT_PICTURE_BITS, 16, 1, 2, bits) == 0);
        CHECK(it(picture)->image->bits[0] == 0x01 && it(picture)->image->bits[1] == 0x80);
    }
    tti_scheme = before;
    CHECK(tt_close(colours) == 0);
}

/* A coloured picture that is half scrolled away is shown only where the area is. */
static void check_scrolled_colours(void)
{
    enum { WIDTH = 60, HEIGHT = 400, BY = 100 };
    static uint32_t pixels[WIDTH * HEIGHT];
    int colours = tt_window("Colours", TT_COLOURS_FULL);
    int area = tt_scroll(colours, "Area");
    int picture = tt_picture(area);
    const tti_window *w = &tti_windows[place_of(colours)];
    tti_coloured shown;
    tti_rect seen;

    for (int i = 0; i < WIDTH * HEIGHT; i++)
        pixels[i] = (uint32_t)i;
    tt_set_size(area, 200, 150);
    tt_set_size(picture, WIDTH, HEIGHT);
    CHECK(tt_set_picture(picture, TT_PICTURE_RGB, WIDTH, HEIGHT, WIDTH * 4, pixels) == 0);
    CHECK(tt_show(colours) == 0);
    settle();
    tti_input_scroll_to(tti_item_find(area), BY);
    settle();
    CHECK(it(area)->offset == BY);
    seen = tti_picture_pixels(&w->picture, it(picture)->view);
    CHECK(tti_window_coloured(place_of(colours), -1, (tti_rect){0, 0, 5000, 5000}, &shown) >= 0);
    CHECK(shown.rect.y == seen.y && shown.rect.height == seen.height && seen.height < HEIGHT);
    /* The first one in sight, and not the first of the picture. */
    CHECK(shown.pixels[0] / WIDTH > 0 && shown.pixels[0] / WIDTH <= BY);
    CHECK(tt_close(colours) == 0);
}

/* How often each pixel of the picture is sent, and that all of them are the right ones. */
static void count_sent(const tti_window *w, int picture, int across, unsigned char *times)
{
    tti_rect place = tti_image_place(it(picture));
    tti_coloured shown;

    for (int at = tti_window_coloured((int)(w - tti_windows), -1, (tti_rect){0, 0, 5000, 5000},
                                      &shown);
         at >= 0; at = tti_window_coloured((int)(w - tti_windows), at,
                                           (tti_rect){0, 0, 5000, 5000}, &shown))
        for (int y = 0; shown.pixels != NULL && y < shown.rect.height; y++)
            for (int x = 0; x < shown.rect.width; x++) {
                int number = (shown.rect.y - place.y + y) * across + shown.rect.x - place.x + x;
                CHECK(shown.pixels[y * shown.stride + x] == (uint32_t)number);
                times[number]++;
            }
}

/* A bar on a picture: nothing of the picture comes over it, and nothing around it is missing. */
static void check_over_picture(void)
{
    int colours = tt_window("Colours", TT_COLOURS_FULL);
    int picture = tt_picture(colours);
    int bar = tt_grid(picture, 2);
    int back = tt_button(bar, "Back");
    int next = tt_button(bar, "Next");
    const tti_window *w = &tti_windows[place_of(colours)];
    uint32_t *pixels;
    unsigned char *times;
    tti_rect place;
    tti_rect over;
    int width;
    int height;

    CHECK(tt_button(picture, "Second") == TT_ERROR_FULL && tt_button(back, "") == TT_ERROR_HANDLE);
    CHECK(tt_weight(bar, 1, 1) == TT_ERROR_HANDLE);
    CHECK(tt_set_size(colours, 500, 300) == 0 && tt_show(colours) == 0);
    settle();
    CHECK(tt_picture_size(picture, &width, &height) == 0);
    pixels = malloc((size_t)width * (size_t)height * sizeof *pixels);
    times = calloc((size_t)width, (size_t)height);
    CHECK(pixels != NULL && times != NULL);
    for (int i = 0; i < width * height; i++)
        pixels[i] = (uint32_t)i;
    CHECK(tt_set_picture(picture, TT_PICTURE_RGB, width, height, width * 4, pixels) == 0);
    settle();
    place = tti_image_place(it(picture));
    over = tti_picture_pixels(&w->picture, tti_layout_over(it(picture)));
    CHECK(it(bar)->rect.width == it(bar)->need_width && it(back)->view.width > 0);
    CHECK(abs(2 * over.x + over.width - 2 * place.x - place.width) <= 2 * w->picture.scale);
    CHECK(over.y > place.y && over.y + over.height < place.y + place.height);
    count_sent(w, picture, width, times);
    for (int i = 0; i < width * height; i++)
        CHECK(times[i] == !tti_rect_contains(over, place.x + i % width, place.y + i / width));
    CHECK(is_drawn_completely());

    point(TTI_PRESS, next);
    point(TTI_RELEASE, next);
    CHECK(pressed() == next);

    memset(times, 0, (size_t)width * (size_t)height);
    CHECK(tt_set_shown(bar, 0) == 0);
    settle();
    count_sent(w, picture, width, times);
    for (int i = 0; i < width * height; i++)
        CHECK(times[i] == 1);
    CHECK(tti_image_place(it(picture)).width == width && it(back)->view.width == 0);
    CHECK(tt_set_shown(bar, 1) == 0);
    free(pixels);
    free(times);

    /* In a small window it still fits. */
    settle();
    resize_to(colours, w->least_width, w->least_height);
    CHECK(it(bar)->rect.width == it(bar)->need_width);
    CHECK(it(bar)->rect.y >= it(picture)->rect.y && is_drawn_completely());
    CHECK(tt_close(colours) == 0);
}

/* A pointer at this place of the picture, in real pixels. */
static void point_in(int picture, int what, int x, int y, uint32_t time)
{
    tti_rect place = tti_image_place(it(picture));

    tti_pointer(it(picture)->window, what, place.x + x, place.y + y, time);
}

static void turn_wheel(int picture, int x, int y, int down)
{
    tti_rect place = tti_image_place(it(picture));

    tti_wheel(it(picture)->window, place.x + x, place.y + y, down, 0);
}

/* The next event is this one. */
static void hears(int type, int value, int x, int y)
{
    CHECK(tt_wait(&event, 0) == 1 && event.type == type && event.value == value &&
          event.x == x && event.y == y);
}

static void hears_nothing(void) { CHECK(tt_wait(&event, 0) == 0); }

static void check_pointer(void)
{
    int number = tt_number(window, 0);
    int picture = tt_picture(window);
    int bar = tt_grid(picture, 1);
    int button = tt_button(bar, "On it");
    int menu = tt_context_menu(picture);
    int value = -1;
    tti_rect place;
    tti_rect on_it;

    tt_menu_item(menu, "Entry");
    tt_weight(picture, 1, 1);
    settle();
    CHECK(tt_set_pointer(number, 1) == TT_ERROR_HANDLE && tt_set_pointer(0, 1) == TT_ERROR_HANDLE);

    point_in(picture, TTI_MOVE, 7, 9, 0);
    point_in(picture, TTI_PRESS, 7, 9, 0);
    point_in(picture, TTI_RELEASE, 7, 9, 0);
    turn_wheel(picture, 7, 9, 60);
    hears_nothing(); /* nobody has asked */

    /* Moves that wait are one, but not across a press. */
    CHECK(tt_set_pointer(picture, 1) == 0);
    tti_modifiers(TT_CTRL);
    point_in(picture, TTI_MOVE, 7, 9, 0);
    point_in(picture, TTI_MOVE, 8, 11, 0);
    point_in(picture, TTI_PRESS, 8, 11, 0);
    point_in(picture, TTI_MOVE, 9, 12, 0);
    point_in(picture, TTI_MOVE, -500, 13, 0);
    point_in(picture, TTI_RELEASE, -501, 14, 0);
    tti_modifiers(0);
    point_in(picture, TTI_MOVE, 3, 4, 0);
    hears(TT_EVENT_POINTER, TT_POINTER_MOVE, 8, 11);
    CHECK(event.item == picture && event.window == window && event.modifiers == TT_CTRL);
    hears(TT_EVENT_POINTER, TT_POINTER_PRESS, 8, 11);
    hears(TT_EVENT_POINTER, TT_POINTER_DRAG, -500, 13);
    hears(TT_EVENT_POINTER, TT_POINTER_RELEASE, -501, 14);
    hears(TT_EVENT_POINTER, TT_POINTER_MOVE, 3, 4);
    hears_nothing();

    /* The wheel is added up, but not with other keys down. */
    turn_wheel(picture, 20, 21, TT_WHEEL_NOTCH);
    turn_wheel(picture, 22, 23, 2 * TT_WHEEL_NOTCH);
    tti_modifiers(TT_CTRL);
    turn_wheel(picture, 22, 23, -999999);
    turn_wheel(picture, 22, 23, -999999);
    tti_modifiers(0);
    hears(TT_EVENT_WHEEL, 3 * TT_WHEEL_NOTCH, 22, 23);
    hears(TT_EVENT_WHEEL, -1000000, 22, 23);
    hears_nothing();

    /* What lies on it: moves and the wheel are told, a press is its own. */
    place = tti_image_place(it(picture));
    on_it = tti_picture_pixels(&tti_windows[place_of(window)].picture, it(button)->rect);
    on_it.x += 3 - place.x;
    on_it.y += 3 - place.y;
    point_in(picture, TTI_MOVE, on_it.x, on_it.y, 0);
    turn_wheel(picture, on_it.x, on_it.y, 5);
    point_in(picture, TTI_PRESS, on_it.x, on_it.y, 0);
    point_in(picture, TTI_MOVE, on_it.x + 1, on_it.y, 0);
    point_in(picture, TTI_RELEASE, on_it.x, on_it.y, 0);
    hears(TT_EVENT_POINTER, TT_POINTER_MOVE, on_it.x, on_it.y);
    hears(TT_EVENT_WHEEL, 5, on_it.x, on_it.y);
    CHECK(tt_wait(&event, 0) == 1 && event.type == TT_EVENT_PRESS && event.item == button);
    hears_nothing();

    /* A mere move leaves alone what is being typed, a press finishes it. */
    tt_set_focus(number);
    settle();
    key(window, '7', 0);
    point_in(picture, TTI_MOVE, 1, 1, 0);
    hears(TT_EVENT_POINTER, TT_POINTER_MOVE, 1, 1);
    CHECK(tt_value(number, &value) == 0 && value == 0);
    point_in(picture, TTI_PRESS, 1, 1, 0);
    point_in(picture, TTI_RELEASE, 1, 1, 0);
    CHECK(tt_wait(&event, 0) == 1 && event.type == TT_EVENT_CHANGE);
    CHECK(tt_value(number, &value) == 0 && value == 7);
    hears(TT_EVENT_POINTER, TT_POINTER_PRESS, 1, 1);
    hears(TT_EVENT_POINTER, TT_POINTER_RELEASE, 1, 1);

    /* Every press ends, whatever comes between: the right button, hiding, a dialog. */
    point_in(picture, TTI_PRESS, 30, 30, 0);
    tti_right(it(picture)->window, place.x + 30, place.y + 30, 0);
    hears(TT_EVENT_POINTER, TT_POINTER_PRESS, 30, 30);
    hears(TT_EVENT_POINTER, TT_POINTER_RELEASE, 30, 30);
    settle();
    CHECK(tti_menu_window() >= 0);
    point_in(picture, TTI_MOVE, 2, 2, 0);
    key(window, TT_KEY_ESCAPE, 0);
    settle();
    CHECK(tti_menu_window() < 0);
    point_in(picture, TTI_PRESS, 30, 30, 0);
    CHECK(tt_set_shown(picture, 0) == 0 && tt_set_shown(picture, 1) == 0);
    hears(TT_EVENT_POINTER, TT_POINTER_PRESS, 30, 30);
    hears(TT_EVENT_POINTER, TT_POINTER_RELEASE, 30, 30);
    settle();

    /* A finger that stays opens the menu, but not one that was away in the meantime. */
    point_in(picture, TTI_PRESS, 30, 30, 1000);
    point_in(picture, TTI_RELEASE, 31, 30, 1700);
    hears(TT_EVENT_POINTER, TT_POINTER_PRESS, 30, 30);
    hears(TT_EVENT_POINTER, TT_POINTER_RELEASE, 31, 30);
    CHECK(tti_menu_window() >= 0);
    tti_menu_close();
    settle();
    point_in(picture, TTI_PRESS, 30, 30, 3000);
    point_in(picture, TTI_MOVE, 90, 30, 3300);
    point_in(picture, TTI_MOVE, 30, 30, 3600);
    point_in(picture, TTI_RELEASE, 30, 30, 3900);
    CHECK(tti_menu_window() < 0);
    settle();

    /* Switched off, also in the middle of it. */
    point_in(picture, TTI_PRESS, 30, 30, 0);
    turn_wheel(picture, 30, 30, 60);
    CHECK(tt_set_pointer(picture, 0) == 0);
    point_in(picture, TTI_MOVE, 31, 30, 0);
    point_in(picture, TTI_RELEASE, 31, 30, 0);
    hears_nothing();

    /* In front of a dialog there is silence. */
    CHECK(tt_set_pointer(picture, 1) == 0);
    point_in(picture, TTI_PRESS, 30, 30, 0);
    CHECK(tt_ask(window, "Question", "Something has come between", "Good", NULL, NULL) > 0);
    hears(TT_EVENT_POINTER, TT_POINTER_PRESS, 30, 30);
    hears(TT_EVENT_POINTER, TT_POINTER_RELEASE, 30, 30);
    point_in(picture, TTI_MOVE, 31, 30, 0);
    turn_wheel(picture, 31, 30, 60);
    while (tt_wait(&event, 0) > 0)
        CHECK(event.type != TT_EVENT_POINTER && event.type != TT_EVENT_WHEEL);
}

/* The wheel first belongs to a list that lies on the picture. At its end, it is the picture's. */
static void check_wheel_over_list(void)
{
    int picture = tt_picture(window);
    int list = tt_list(picture);
    const tti_window *w = &tti_windows[place_of(window)];
    tti_rect place;
    tti_rect over;

    for (int i = 0; i < 100; i++)
        tt_add(list, "Entry");
    tt_weight(picture, 1, 1);
    CHECK(tt_set_pointer(picture, 1) == 0);
    settle();
    place = tti_image_place(it(picture));
    over = tti_picture_pixels(&w->picture, it(list)->rect);
    over.x += 9 - place.x;
    over.y += 9 - place.y;
    turn_wheel(picture, over.x, over.y, 60);
    CHECK(it(list)->offset == 60);
    hears_nothing();
    turn_wheel(picture, over.x, over.y, -60);
    turn_wheel(picture, over.x, over.y, -60);
    CHECK(it(list)->offset == 0);
    hears(TT_EVENT_WHEEL, -60, over.x, over.y);
}

/* So it is with more tabs than there is room for. */
static void check_wheel_over_tabs(void)
{
    int picture = tt_picture(window);
    int pages = tt_pages(picture);
    const tti_window *w = &tti_windows[place_of(window)];
    tti_rect place;
    tti_rect over;

    for (int i = 0; i < 30; i++)
        tt_page(pages, "A long name");
    CHECK(tt_set_tabs(pages, TT_TABS_CLOSE) == 0);
    tt_weight(picture, 1, 1);
    CHECK(tt_set_pointer(picture, 1) == 0);
    settle();
    place = tti_image_place(it(picture));
    over = tti_picture_pixels(&w->picture, it(pages)->rect);
    over.x += over.width / 2 - place.x;
    over.y += 20 - place.y;
    turn_wheel(picture, over.x, over.y, 60);
    CHECK(it(pages)->offset == 60);
    hears_nothing();
    turn_wheel(picture, over.x, over.y, -60);
    turn_wheel(picture, over.x, over.y, -60);
    CHECK(it(pages)->offset == 0);
    hears(TT_EVENT_WHEEL, -60, over.x, over.y);
}

/* With a page goes the picture on it, also while it is held, and all that it still had to say. */
static void check_pointer_on_page(void)
{
    int pages = tt_pages(window);
    int page = tt_page(pages, "One");
    int picture = tt_picture(page);

    tt_page(pages, "Two");
    CHECK(tt_set_pointer(picture, 1) == 0);
    settle();
    point_in(picture, TTI_PRESS, 5, 5, 0);
    CHECK(tt_remove_page(page) == 0);
    while (tt_wait(&event, 0) > 0)
        CHECK(event.type != TT_EVENT_POINTER);
    CHECK(tt_set_pointer(picture, 1) == TT_ERROR_HANDLE);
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
    check_languages();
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
    with_window(check_page_keys);
    with_window(check_same_value);
    with_window(check_removing);
    with_window(check_heading_keys);
    with_window(check_sorting_again);
    with_window(check_own_sorting);
    with_window(check_pages_around);
    with_window(check_two_taps);
    with_window(check_log_place);
    with_window(check_picture);
    with_window(check_over_picture);
    with_window(check_pointer);
    with_window(check_wheel_over_list);
    with_window(check_wheel_over_tabs);
    with_window(check_pointer_on_page);
    with_window(check_colours);
    check_scrolled_colours();
    with_window(check_own_colours);
    check_photograph();
    tt_quit();
    /* The places are pixels, not logical units. */
    setenv("TT_SCALE", "2", 1);
    CHECK(tt_init(TT_API_1) == 0);
    with_window(check_pointer);
    tt_quit();
    return check_failures != 0;
}
