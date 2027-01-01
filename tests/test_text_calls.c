/* What a program can ask of a text area, and do with it. */
#include "area.h"
#include "event.h"
#include "field.h"
#include "model.h"
#include "user.h"

static int window;
static int area;
static int button;
static tt_text_info now; /* since the last look() */

static tti_item *item(void) { return &tti_items[tti_item_find(area)]; }

static void look(void) { CHECK(tt_text_state(area, &now) == 0); }

/* How many times the program hears that something about the area is different. */
static int news(void)
{
    int count = 0;

    while (tt_wait(&event, 30) > 0)
        count += event.type == TT_EVENT_CURSOR && event.item == area;
    return count;
}

static void begin(const char *text)
{
    CHECK(tt_set_text(area, text) == 0);
    news();
}

static int is_text(const char *expected)
{
    char text[200];

    return tt_text(area, text, sizeof text) == (int)strlen(expected) && strcmp(text, expected) == 0;
}

static int is_at(int64_t from, int64_t to, int64_t cursor)
{
    look();
    return now.from == from && now.to == to && now.cursor == cursor;
}

/* The parts of the area are together as long as the text. */
static int parts_fit(void)
{
    const tti_breaks *breaks = &item()->field->breaks;
    int64_t length = 0;

    for (int i = 0; i < breaks->count; i++)
        length += breaks->parts[i].length;
    return length == item()->field->editor.text.length;
}

static void check_errors(void)
{
    const tt_range outside = {0, 4};
    const tt_range backwards = {2, 1};
    const tt_range twice[] = {{0, 2}, {1, 3}};
    const tt_range wrong_order[] = {{2, 3}, {0, 1}};
    char byte;

    begin("abc");
    CHECK(tt_text_state(button, &now) == TT_ERROR_HANDLE);
    CHECK(tt_text_state(area, NULL) == TT_ERROR_VALUE);
    CHECK(tt_text_part(area, -1, &byte, 1) == TT_ERROR_VALUE);
    CHECK(tt_text_part(area, 4, &byte, 1) == TT_ERROR_VALUE);
    CHECK(tt_text_part(area, 0, NULL, 1) == TT_ERROR_VALUE);
    CHECK(tt_text_part(area, 0, &byte, -1) == TT_ERROR_VALUE);
    CHECK(tt_select(area, 0, 4) == TT_ERROR_VALUE && tt_select(area, -1, 0) == TT_ERROR_VALUE);
    CHECK(tt_go_to_line(area, 0) == TT_ERROR_VALUE);
    CHECK(tt_replace(area, &outside, 1, "x") == TT_ERROR_VALUE);
    CHECK(tt_replace(area, &backwards, 1, "x") == TT_ERROR_VALUE);
    CHECK(tt_replace(area, twice, 2, "x") == TT_ERROR_VALUE);
    CHECK(tt_replace(area, wrong_order, 2, "x") == TT_ERROR_VALUE);
    CHECK(tt_replace(area, NULL, 1, "x") == TT_ERROR_VALUE);
    CHECK(tt_replace(area, &outside, 1, NULL) == TT_ERROR_VALUE);
    CHECK(tt_replace(area, NULL, 0, "x") == 0);
    CHECK(tt_edit(area, 0) == TT_ERROR_VALUE && tt_edit(area, 3) == TT_ERROR_VALUE);
    CHECK(tt_edit(area, 128) == TT_ERROR_VALUE && tt_edit(button, 1) == TT_ERROR_HANDLE);
    CHECK(tt_set_line_ending(area, 0) == TT_ERROR_VALUE);
    CHECK(tt_set_line_ending(area, 3) == TT_ERROR_VALUE);
    CHECK(tt_set_line_height(area, 7) == TT_ERROR_VALUE);
    CHECK(tt_set_line_height(area, 201) == TT_ERROR_VALUE);
    CHECK(tt_set_wrap(button, 0) == TT_ERROR_HANDLE && tt_set_saved(button) == TT_ERROR_HANDLE);
    CHECK(is_text("abc") && news() == 0);
}

static void check_state(void)
{
    char part[4] = "...";

    begin("a\xC5\xA1" "c\r\nd\tef\n\xFF\n");
    look();
    CHECK(now.length == 13 && now.lines == 4 && now.invalid == 1);
    CHECK(now.line == 1 && now.column == 1 && now.cursor == 0);
    CHECK(now.line_ending == TT_LINES_LF && now.mixed); /* two of three */
    CHECK(!now.changed && !now.loading);
    /* Nobody asks other programs beforehand whether they have something to paste. */
    CHECK(now.possible == (TT_EDIT_SELECT_ALL | TT_EDIT_PASTE));
    CHECK(tt_select(area, 1, 3) == 0 && is_at(1, 3, 3));
    CHECK(now.line == 1 && now.column == 3);
    CHECK(now.possible == (TT_EDIT_SELECT_ALL | TT_EDIT_CUT | TT_EDIT_COPY | TT_EDIT_PASTE |
                           TT_EDIT_DELETE));
    CHECK(tt_select(area, 9, 7) == 0 && is_at(7, 9, 7)); /* the cursor is at its beginning */
    CHECK(now.line == 2 && now.column == 2);
    CHECK(tt_go_to_line(area, 3) == 0 && is_at(11, 11, 11) && now.line == 3 && now.column == 1);
    CHECK(tt_go_to_line(area, 1) == 0 && is_at(0, 0, 0));
    CHECK(tt_go_to_line(area, 99) == 0 && is_at(13, 13, 13) && now.line == 4);
    CHECK(tt_text_part(area, 2, part, 3) == 3 && memcmp(part, "\xA1" "c\r", 3) == 0);
    CHECK(tt_text_part(area, 12, part, 3) == 1 && tt_text_part(area, 13, part, 3) == 0);
    begin("a\nb");
    look();
    CHECK(now.line_ending == TT_LINES_LF && !now.mixed && now.lines == 2);
}

static void check_replace(void)
{
    const tt_range words[] = {{0, 3}, {8, 11}, {11, 11}};

    begin("one two one");
    CHECK(tt_select(area, 4, 5) == 0);
    CHECK(tt_replace(area, words, 3, "three") == 0);
    CHECK(is_text("three two threethree") && is_at(6, 7, 7)); /* still the t of two */
    CHECK(now.changed);
    CHECK(tt_edit(area, TT_EDIT_UNDO) == 0 && is_text("one two one")); /* one step */
    look();
    CHECK(!now.changed && !(now.possible & TT_EDIT_UNDO) && (now.possible & TT_EDIT_REDO));
    CHECK(tt_edit(area, TT_EDIT_REDO) == 0 && is_text("three two threethree"));
    CHECK(tt_edit(area, TT_EDIT_UNDO) == 0 && tt_replace(area, words, 2, "") == 0);
    CHECK(is_text(" two "));
    /* Nothing in place of nothing. What was counted for the change before stays right. */
    begin("ab");
    CHECK(tt_replace(area, &(tt_range){1, 2}, 1, "") == 0 && is_text("a"));
    CHECK(tt_replace(area, &(tt_range){1, 1}, 1, "") == 0 && is_text("a") && parts_fit());
    begin("a\r\nb"); /* a new text gets the line breaks of the others */
    CHECK(tt_replace(area, &(tt_range){1, 1}, 1, "x\ny") == 0 && is_text("ax\r\ny\r\nb"));
}

static void check_saved(void)
{
    begin("text");
    CHECK(tt_set_focus(area) == 0);
    key(window, TT_KEY_END, 0);
    key(window, 'x', 0);
    look();
    CHECK(now.changed);
    CHECK(tt_set_saved(area) == 0);
    look();
    CHECK(!now.changed);
    key(window, 'y', 0);
    look();
    CHECK(now.changed);
    CHECK(tt_edit(area, TT_EDIT_UNDO) == 0 && is_text("textx"));
    look();
    CHECK(!now.changed); /* back at what is saved */
    CHECK(tt_edit(area, TT_EDIT_UNDO) == 0 && is_text("text"));
    look();
    CHECK(now.changed);
    /* The same text again is a new text nevertheless: perhaps it is another file. */
    CHECK(tt_set_text(area, "text") == 0);
    look();
    CHECK(!now.changed && !(now.possible & (TT_EDIT_UNDO | TT_EDIT_REDO)));
    begin("a\r\nb");
    CHECK(tt_edit(area, TT_EDIT_SELECT_ALL) == 0 && tt_edit(area, TT_EDIT_DELETE) == 0);
    CHECK(tt_set_text(area, "") == 0);
    key(window, TT_KEY_ENTER, 0);
    CHECK(is_text("\n")); /* not what the lines of the old one had */
}

/* The program hears of each change once, whatever happened in it. */
static void check_news(void)
{
    const tt_range all[] = {{0, 3}, {4, 7}, {8, 11}};

    begin("abc abc abc");
    CHECK(news() == 0);
    CHECK(tt_select(area, 1, 3) == 0 && news() == 1);
    CHECK(tt_select(area, 1, 3) == 0 && news() == 0);
    CHECK(tt_select(area, 2, 3) == 0 && news() == 1); /* only the other end */
    CHECK(tt_edit(area, TT_EDIT_SELECT_ALL) == 0 && news() == 1);
    CHECK(tt_replace(area, all, 3, "xy") == 0 && news() == 1);
    CHECK(tt_edit(area, TT_EDIT_UNDO) == 0 && news() == 1);
    CHECK(tt_set_text(area, "new") == 0 && news() == 1);
    CHECK(tt_set_focus(area) == 0 && news() == 0);
    key(window, TT_KEY_END, 0);
    CHECK(news() == 1);
    key(window, 'x', 0);
    CHECK(news() == 1);
    CHECK(tt_set_saved(area) == 0 && news() == 1);
    CHECK(tt_set_line_ending(area, TT_LINES_CRLF) == 0 && news() == 1);
}

/* What the user writes into a text with both kinds, also after a change of all and Undo. */
static void check_common_break(const char *text, int wanted)
{
    char first[2] = "";

    begin(text);
    look();
    CHECK(now.mixed && now.line_ending == wanted);
    CHECK(tt_set_line_ending(area, TT_LINES_CRLF + TT_LINES_LF - wanted) == 0);
    CHECK(tt_edit(area, TT_EDIT_UNDO) == 0 && is_text(text));
    look();
    CHECK(now.mixed && now.line_ending == wanted);
    CHECK(tt_set_text(area, text) == 0 && tt_set_focus(area) == 0); /* the same once more */
    CHECK(tt_select(area, 0, 0) == 0);
    key(window, TT_KEY_ENTER, 0);
    CHECK(tt_select(area, 0, 0) == 0 && tt_edit(area, TT_EDIT_UNDO) == 0 && is_text(text));
    CHECK(tt_edit(area, TT_EDIT_REDO) == 0);
    CHECK(tt_text_part(area, 0, first, 2) == 2);
    CHECK(memcmp(first, wanted == TT_LINES_CRLF ? "\r\n" : "\na", 2) == 0);
}

static void check_line_ending(void)
{
    begin("a\nb\r\nc");
    CHECK(tt_select(area, 4, 5) == 0); /* the second line break */
    CHECK(tt_set_line_ending(area, TT_LINES_LF) == 0 && is_text("a\nb\nc"));
    CHECK(is_at(3, 4, 4) || is_at(4, 4, 4));
    CHECK(!now.mixed && now.line_ending == TT_LINES_LF && now.changed);
    CHECK(tt_set_line_ending(area, TT_LINES_CRLF) == 0 && is_text("a\r\nb\r\nc"));
    look();
    CHECK(!now.mixed && now.line_ending == TT_LINES_CRLF);
    CHECK(tt_edit(area, TT_EDIT_UNDO) == 0 && is_text("a\nb\nc")); /* one step for all */
    /* A damaged file. \r alone is not the end of a line. */
    begin("a\r\r\nb\nc\rd\r");
    CHECK(tt_set_line_ending(area, TT_LINES_LF) == 0 && is_text("a\nb\nc\rd\r"));
    look();
    CHECK(!now.mixed && now.lines == 3);
    /* The cursor stays in its line, wherever it is in such a break. */
    for (int at = 1; at < 6; at++) {
        begin("x\r\r\r\r\r\nabc");
        CHECK(tt_select(area, 8, at) == 0 && tt_set_line_ending(area, TT_LINES_LF) == 0);
        CHECK(is_at(1, 3, 1) && now.line == 1);
        begin("x\r\r\r\r\r\nabc");
        CHECK(tt_select(area, at, 8) == 0 && tt_set_line_ending(area, TT_LINES_LF) == 0);
        CHECK(is_at(1, 3, 3));
        begin("x\r\r\r\r\r\nabc");
        CHECK(tt_select(area, at, at) == 0 && tt_set_line_ending(area, TT_LINES_CRLF) == 0);
        look();
        CHECK(now.line == 1);
    }
    check_common_break("a\nb\r\nc\r\nd", TT_LINES_CRLF);
    check_common_break("a\r\nb\nc\nd", TT_LINES_LF);
    check_common_break("a\r\nb\nc", TT_LINES_CRLF); /* as many: the first one */
    check_common_break("a\nb\r\nc", TT_LINES_LF);
    /* All lines of the more common kind go. */
    begin("a\r\nb\r\nc\nd");
    CHECK(tt_select(area, 0, 6) == 0 && tt_set_focus(area) == 0);
    key(window, TT_KEY_DELETE, 0);
    look();
    CHECK(is_text("c\nd") && now.line_ending == TT_LINES_LF && !now.mixed);
    key(window, TT_KEY_ENTER, 0);
    CHECK(is_text("\nc\nd"));
    /* What Enter writes from now on, also in an empty text. */
    begin("");
    CHECK(tt_set_line_ending(area, TT_LINES_CRLF) == 0 && tt_set_focus(area) == 0);
    look();
    CHECK(!now.changed);
    key(window, TT_KEY_ENTER, 0);
    CHECK(is_text("\r\n"));
}

/* A button of the program has the keyboard when the user presses it. */
static void check_edit(void)
{
    begin("abc");
    CHECK(tt_set_focus(button) == 0 && tt_select(area, 1, 2) == 0);
    CHECK(tt_edit(area, TT_EDIT_CUT) == 0 && is_text("ac"));
    look();
    CHECK(now.possible & TT_EDIT_PASTE);
    CHECK(tt_edit(area, TT_EDIT_PASTE) == 0 && is_text("abc"));
    CHECK(tt_edit(area, TT_EDIT_PASTE) == 0 && is_text("abbc"));
    CHECK(tt_edit(area, TT_EDIT_SELECT_ALL) == 0 && is_at(0, 4, 4));
    CHECK(tt_edit(area, TT_EDIT_COPY) == 0 && tt_edit(area, TT_EDIT_DELETE) == 0 && is_text(""));
    CHECK(tt_edit(area, TT_EDIT_DELETE) == 0); /* nothing is selected: nothing happens */
    CHECK(tt_edit(area, TT_EDIT_PASTE) == 0 && is_text("abbc"));
    CHECK(tt_set_read_only(area, 1) == 0);
    look();
    CHECK(!(now.possible & (TT_EDIT_PASTE | TT_EDIT_CUT | TT_EDIT_UNDO)));
    CHECK(tt_edit(area, TT_EDIT_PASTE) == 0 && is_text("abbc") && tt_set_read_only(area, 0) == 0);
}

/* A number that nobody leaves takes it at once. */
static void check_number(void)
{
    int number = tt_number(window, 0);
    int value = 0;
    int told = 0;

    CHECK(tt_set_value(number, 5) == 0 && tt_set_focus(button) == 0);
    begin("42");
    CHECK(tt_edit(area, TT_EDIT_SELECT_ALL) == 0 && tt_edit(area, TT_EDIT_COPY) == 0);
    CHECK(tt_edit(number, TT_EDIT_SELECT_ALL) == 0 && tt_edit(number, TT_EDIT_PASTE) == 0);
    CHECK(tt_value(number, &value) == 0 && value == 42);
    while (tt_wait(&event, 0) > 0)
        told += event.type == TT_EVENT_CHANGE && event.item == number;
    CHECK(told == 1);
    /* Nothing at all is no number. */
    CHECK(tt_edit(number, TT_EDIT_SELECT_ALL) == 0 && tt_edit(number, TT_EDIT_DELETE) == 0);
    CHECK(tt_value(number, &value) == 0 && value == 42);
    /* With the keyboard, it counts when it is complete. */
    CHECK(tt_set_focus(number) == 0 && tt_edit(number, TT_EDIT_SELECT_ALL) == 0);
    key(window, '7', 0);
    CHECK(tt_value(number, &value) == 0 && value == 42);
    key(window, TT_KEY_ENTER, 0);
    CHECK(tt_value(number, &value) == 0 && value == 7);
}

static void check_look(void)
{
    char long_line[2001];
    int64_t height;

    memset(long_line, 'a', sizeof long_line - 1);
    long_line[sizeof long_line - 1] = 0;
    begin(long_line);
    CHECK(item()->field->breaks.rows > 10);
    height = item()->content;
    CHECK(tt_set_line_height(area, 40) == 0);
    news();
    CHECK(item()->content > height);
    CHECK(tt_set_line_height(area, 0) == 0);
    news();
    CHECK(item()->content == height);
    CHECK(tt_set_wrap(area, 0) == 0);
    news();
    CHECK(item()->field->breaks.rows == 1);
    look();
    CHECK(now.lines == 1 && now.length == 2000);
    CHECK(tt_set_wrap(area, 1) == 0);
    news();
    CHECK(item()->field->breaks.rows > 10);
}

/* ---- Random ones, against a text in one row of memory ---- */

static void compare(const model *text)
{
    tt_text_info expected = {.line = 1, .lines = 1, .column = 1, .length = text->length};
    const char *end = text->bytes + text->length;
    const char *at = text->bytes;
    int feeds = 0;
    int returns = 0;
    char *all = malloc((size_t)text->length + 1);

    while (item()->field->breaks.unknown > 0)
        tt_wait(&event, 0);
    look();
    if (all == NULL)
        abort();
    CHECK(tt_text_part(area, 0, all, (int)text->length + 1) == text->length);
    CHECK(memcmp(all, text->bytes, (size_t)text->length) == 0);
    free(all);
    while (at < end) {
        const char *here = at;
        int32_t code = tti_next_within(&at, end);
        int is_return = code == '\r' && at < end && *at == '\n';
        expected.invalid += code < 0 && *here != 0;
        returns += is_return;
        feeds += code == '\n';
        if (here - text->bytes >= now.cursor)
            continue;
        expected.line += code == '\n';
        expected.column = code == '\n' ? 1
                          : expected.column + (!is_return && !tti_is_mark(code));
    }
    CHECK(parts_fit());
    CHECK(now.length == expected.length && now.lines == feeds + 1 && now.line == expected.line);
    CHECK(now.column == expected.column && now.invalid == expected.invalid);
    CHECK(now.mixed == (returns > 0 && returns < feeds));
    CHECK(now.from <= now.to && (now.cursor == now.from || now.cursor == now.to));
}

/* The program hears when a long text is looked through, also if nothing in the window looks
 * different then, as with lines that are all equally long. */
static void check_counted(void)
{
    enum { LINES = 300000, LENGTH = 21 };
    static const char line[LENGTH + 1] = "some words in a line\n";
    char *text = malloc(LINES * LENGTH + 1);
    int result;

    CHECK(text != NULL);
    if (text == NULL)
        return;
    for (int i = 0; i < LINES; i++)
        memcpy(text + i * LENGTH, line, LENGTH + 1);
    CHECK(tt_set_text(area, text) == 0);
    free(text);
    CHECK(is_counting());
    look();
    /* On a busy computer, the time can be over before the counting is. Only when nothing is left
     * to count, no event means that none comes. */
    while (now.invalid < 0 && ((result = tt_wait(&event, 1000)) == 1 ||
                               (result == 0 && is_counting())))
        if (event.type == TT_EVENT_CURSOR)
            look();
    CHECK(now.invalid == 0 && now.lines == LINES + 1);
}

/* Returns whether there was a change. */
static int change_at_random(model *text)
{
    enum { MOST = 20 };
    tt_range ranges[MOST];
    model fresh = random_text(below(3) ? below(30) : 0, 1000000); /* its breaks would be adapted */
    int before = item()->field->editor.changes;
    int64_t end = 0;
    int count = 0;

    for (int64_t i = 0; i < fresh.length; i++)
        if (fresh.bytes[i] == 0 || fresh.bytes[i] == '\n' || fresh.bytes[i] == '\r')
            fresh.bytes[i] = 'z';
    fresh.bytes[fresh.length] = 0;
    for (int wanted = 1 + below(MOST); count < wanted; count++) {
        ranges[count].from = end + below((int)text->length / wanted + 1);
        ranges[count].to = ranges[count].from + (below(3) ? below(20) : 0);
        if (ranges[count].to > text->length)
            break;
        end = ranges[count].to;
    }
    CHECK(tt_replace(area, ranges, count, fresh.bytes) == 0);
    for (int i = count - 1; i >= 0; i--)
        replace(text, ranges[i].from, ranges[i].to, &fresh);
    free(fresh.bytes);
    return item()->field->editor.changes != before;
}

static void check_random(int rounds)
{
    for (int i = 0; i < rounds; i++) {
        model text = random_text(below(3) ? below(300) : below(100000), 1 + below(100));
        for (int64_t k = 0; k < text.length; k++)
            if (text.bytes[k] == 0)
                text.bytes[k] = 'z';
        text.bytes[text.length] = 0;
        CHECK(tt_set_text(area, text.bytes) == 0 && tt_set_wrap(area, below(2)) == 0);
        for (int step = 0; step < 8; step++) {
            model before = copy_of(&text);
            int is_changed = change_at_random(&text);
            compare(&text);
            if (is_changed && below(3) == 0 && tt_edit(area, TT_EDIT_UNDO) == 0) {
                free(text.bytes);
                text = copy_of(&before);
                compare(&text);
            }
            if (text.length > 0)
                CHECK(tt_select(area, below((int)text.length), below((int)text.length)) == 0);
            compare(&text);
            free(before.bytes);
        }
        free(text.bytes);
    }
}

/* Only the window that has the keyboard shows a cursor. */
static void check_cursor(int item)
{
    int at = tti_window_find(window);
    int stride, height;
    unsigned char *without;

    CHECK(tt_set_text(item, "text") == 0 && tt_set_focus(item) == 0);
    tti_keyboard_left(at);
    settle();
    stride = tti_windows[at].picture.stride;
    height = tti_windows[at].picture.height;
    without = malloc((size_t)stride * (size_t)height);
    CHECK(without != NULL);
    memcpy(without, tti_windows[at].picture.bits, (size_t)stride * (size_t)height);
    tti_window_focused(at);
    settle();
    CHECK(memcmp(without, tti_windows[at].picture.bits, (size_t)stride * (size_t)height) != 0);
    tti_keyboard_left(at);
    settle();
    CHECK(memcmp(without, tti_windows[at].picture.bits, (size_t)stride * (size_t)height) == 0);
    tti_key(at, TTI_KEY_DOWN, 50, TT_KEY_HOME, 0, "", 0); /* it has it, even if nobody said so */
    tti_key(at, TTI_KEY_UP, 50, TT_KEY_HOME, 0, "", 0);
    settle();
    CHECK(tti_windows[at].has_keyboard);
    free(without);
}

/* The keyboard is in one place only. */
static void check_one_cursor(void)
{
    int at = tti_window_find(window);
    int second = tt_window("Second", 2);
    int question, other;

    CHECK(tt_field(second, "") > 0 && tt_show(second) == 0);
    settle();
    other = tti_window_find(second);
    /* X without a window manager does not say when a window loses it. */
    tti_key(at, TTI_KEY_DOWN, 50, TT_KEY_HOME, 0, "", 0);
    tti_key(at, TTI_KEY_UP, 50, TT_KEY_HOME, 0, "", 0);
    tti_key(other, TTI_KEY_DOWN, 50, TT_KEY_HOME, 0, "", 0);
    tti_key(other, TTI_KEY_UP, 50, TT_KEY_HOME, 0, "", 0);
    settle();
    CHECK(tti_windows[other].has_keyboard && !tti_windows[at].has_keyboard);
    CHECK(tt_close(second) == 0);

    /* What is written into a window arrives in the question in front of it. */
    question = tt_ask_line(window, "Question", "");
    CHECK(question > 0);
    settle();
    tti_window_focused(at);
    settle();
    CHECK(tti_windows[tti_window_find(question)].has_keyboard && !tti_windows[at].has_keyboard);
    CHECK(tt_close(question) == 0);
    tti_window_focused(at);
    settle();
    CHECK(tti_windows[at].has_keyboard);
}

int main(int count, char **arguments)
{
    CHECK(tt_text_state(1, &now) == TT_ERROR_NOT_STARTED);
    CHECK(tt_init(TT_API_1) == 0);
    window = tt_window("Text", 2);
    area = tt_area(window, "");
    button = tt_button(window, "Button");
    CHECK(tt_set_size(window, 500, 300) == 0 && tt_show(window) == 0);
    settle();
    check_errors();
    check_state();
    check_replace();
    check_saved();
    check_news();
    check_counted();
    check_line_ending();
    check_edit();
    check_number();
    check_look();
    check_cursor(area);
    check_cursor(tt_field(window, ""));
    check_one_cursor();
    check_random(count > 1 ? atoi(arguments[1]) : 40);
    tt_quit();
    return CHECK_RESULT();
}
