/* Large texts in a text area: every random change is compared with a simple text in one row
 * of memory, and the rows with those that a simple loop finds. */
#include "area_rows.h"
#include "check.h"
#include "event.h"
#include "input.h"
#include "layout.h"
#include "look.h"
#include "paint.h"
#include "random.h"
#include "redraw.h"
#include "twotone.h"

#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>

static int below(int most)
{
    return (int)(((unsigned)next_number() << 15 | (unsigned)next_number()) % (unsigned)most);
}

enum { LONG_LINE = 32 * 1024, STEPS = 40 };

typedef struct {
    char *bytes;
    int64_t length;
} model;

static model copy_of(const model *old)
{
    model copy = {malloc((size_t)old->length + 1), old->length};

    if (copy.bytes == NULL)
        abort();
    memcpy(copy.bytes, old->bytes, (size_t)old->length);
    return copy;
}

static void replace(model *text, int64_t from, int64_t to, const model *fresh)
{
    int64_t length = text->length - (to - from) + fresh->length;
    char *bytes = malloc((size_t)length + 1);

    if (bytes == NULL)
        abort();
    memcpy(bytes, text->bytes, (size_t)from);
    memcpy(bytes + from, fresh->bytes, (size_t)fresh->length);
    memcpy(bytes + from + fresh->length, text->bytes + to, (size_t)(text->length - to));
    free(text->bytes);
    *text = (model){bytes, length};
}

/* Letters, words, all kinds of line breaks, and bytes that are nothing. How often a line
 * ends decides what kind of text it is. */
static model random_text(int64_t length, int line)
{
    static const char *const pieces[] = {
        "a",        "word ", " ",  "\t",   "\xC5\xA1", "s\xCC\x8C", "\xFF", "\xC5",
        "\xE2\x82", "\x01",  "\r", "\x80", "\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x94\xA7"};
    model text = {malloc((size_t)length + 1), 0};

    if (text.bytes == NULL)
        abort();
    while (text.length < length) {
        const char *piece = pieces[below(100) < 80 ? below(3) : below(13)];
        int size = (int)strlen(piece);
        if (below(line) == 0) {
            piece = below(4) == 0 ? "\r\n" : "\n";
            size = (int)strlen(piece);
        } else if (below(300) == 0) {
            piece = "";
            size = 1; /* a zero */
        }
        if (text.length + size > length)
            break;
        memcpy(text.bytes + text.length, piece, (size_t)size);
        text.length += size;
    }
    return text;
}

static tti_pieces in_pieces(const model *text)
{
    tti_pieces pieces = {0};

    for (int64_t at = 0; at < text->length;) {
        int64_t length = 1 + below(50000);
        if (length > text->length - at)
            length = text->length - at;
        CHECK(tti_pieces_append(&pieces, text->bytes + at, length) == 0);
        at += length;
    }
    return pieces;
}

/* ---- Without a window ---- */

static int is_same(const tti_editor *editor, const model *text)
{
    static char part[1000];
    int64_t from = text->length > 0 ? below((int)text->length) : 0;
    int64_t length = tti_pieces_copy(&editor->text, from, part, sizeof part);

    return tti_pieces_equal(&editor->text, text->bytes, text->length) &&
           length == (text->length - from < 1000 ? text->length - from : 1000) &&
           memcmp(part, text->bytes + from, (size_t)length) == 0;
}

/* Every part begins after a line break, or in a line that is really long. */
static int are_parts_right(const tti_breaks *breaks, const tti_editor *editor, const model *text)
{
    int64_t at = 0;
    int64_t rows = 0;
    int unknown = 0;

    for (int i = 0; i < breaks->count; i++) {
        const tti_part *part = &breaks->parts[i];
        if (part->length > TTI_VIEW_MOST || part->rows < 1 ||
            (part->length < LONG_LINE && i + 1 < breaks->count))
            return 0;
        if (i > 0 && text->bytes[at - 1] != '\n' &&
            (memchr(text->bytes + at - LONG_LINE, '\n', LONG_LINE) != NULL ||
             tti_editor_whole(editor, at) != at))
            return 0;
        at += part->length;
        rows += part->rows;
        unknown += !part->is_known;
    }
    return at == text->length && rows == breaks->rows && unknown == breaks->unknown;
}

/* The same rows, found from the beginning of each part in the simple text. */
static int are_rows_right(tti_breaks *breaks, const tti_editor *editor, const model *text)
{
    tti_row row;
    int64_t number = 0;
    int64_t at = 0;

    for (int i = 0; i < breaks->count; i++)
        if (!breaks->parts[i].is_known)
            tti_breaks_count(breaks, editor, i);
    if (breaks->unknown != 0 || breaks->next != breaks->count)
        return 0;
    row = tti_row_numbered(breaks, editor, 0);
    for (int i = 0; i < breaks->count; i++) {
        int length = breaks->parts[i].length;
        int next = 0;
        while (next >= 0) {
            int start = next;
            int used = tti_edited_row(text->bytes + at, length, start, breaks->width, &next);
            if (next == length && i + 1 < breaks->count)
                next = -1;
            if (row.part != i || row.start != start || row.length != used ||
                row.number != number || row.part_at != at)
                return 0;
            number++;
            if (!tti_row_next(breaks, editor, &row) &&
                !(next < 0 && i + 1 == breaks->count))
                return 0;
        }
        at += length;
    }
    if (number != breaks->rows)
        return 0;
    /* In any order, the same rows are found: by their number and by a place in them. */
    for (int i = 0; i < 20; i++) {
        tti_row other;
        row = tti_row_numbered(breaks, editor, below((int)breaks->rows));
        at = row.part_at + row.start + (row.length > 0 ? below(row.length) : 0);
        tti_row_numbered(breaks, editor, below((int)breaks->rows));
        other = tti_row_at(breaks, editor, at);
        if (other.number != row.number || other.start != row.start || other.part != row.part ||
            other.length != row.length || other.next != row.next)
            return 0;
    }
    return 1;
}

static void check_changes(int64_t length, int line)
{
    tti_editor editor = {0};
    tti_breaks breaks = {0};
    model history[STEPS + 1];
    model fresh = random_text(length, line);
    tti_pieces pieces = in_pieces(&fresh);
    int done = 0;
    int first;

    editor.most = INT64_MAX;
    CHECK(tti_editor_append(&editor, &pieces) == 0 && is_same(&editor, &fresh));
    tti_pieces_free(&pieces);
    history[0] = fresh;
    CHECK(tti_breaks_set(&breaks, &editor) == 0);
    tti_breaks_fit(&breaks, 100 + below(900));
    CHECK(are_parts_right(&breaks, &editor, &fresh) && are_rows_right(&breaks, &editor, &fresh));
    while (done < STEPS) {
        static const int sizes[] = {1, 3, 200, 40000, 300000};
        model text = copy_of(&history[done]);
        int64_t from, to;
        int before = editor.changes;
        tti_editor_move(&editor, below((int)text.length + 1), 0);
        if (below(3) == 0)
            tti_editor_move(&editor, below((int)text.length + 1), 1);
        else if (below(2) == 0)
            tti_editor_move(&editor, editor.cursor + below(100), 1);
        from = tti_editor_from(&editor);
        to = tti_editor_to(&editor);
        fresh = random_text(below(sizes[below(5)]), line);
        if (below(3) == 0)
            fresh.length = 0;
        pieces = in_pieces(&fresh);
        CHECK(tti_breaks_reserve(&breaks, fresh.length) == 0);
        CHECK(tti_editor_insert(&editor, &pieces) == 0);
        tti_pieces_free(&pieces);
        replace(&text, from, to, &fresh);
        free(fresh.bytes);
        CHECK(is_same(&editor, &text));
        if (editor.changes == before) { /* nothing to do */
            free(text.bytes);
            continue;
        }
        tti_breaks_change(&breaks, &editor, &first);
        CHECK(are_parts_right(&breaks, &editor, &text));
        CHECK(below(4) != 0 || are_rows_right(&breaks, &editor, &text));
        history[++done] = text;
    }
    for (int round = 0; round < 2; round++) {
        for (int i = STEPS - 1; i >= 0; i--) {
            CHECK(tti_breaks_reserve(&breaks, 2 * history[i].length + 1000000) == 0);
            CHECK(tti_editor_undo(&editor) == 0 && is_same(&editor, &history[i]));
            tti_breaks_change(&breaks, &editor, &first);
            CHECK(are_parts_right(&breaks, &editor, &history[i]));
        }
        for (int i = 1; i <= STEPS; i++) {
            CHECK(tti_breaks_reserve(&breaks, 2 * history[i].length + 1000000) == 0);
            CHECK(tti_editor_redo(&editor) == 0 && is_same(&editor, &history[i]));
            tti_breaks_change(&breaks, &editor, &first);
            CHECK(are_parts_right(&breaks, &editor, &history[i]));
        }
    }
    CHECK(are_rows_right(&breaks, &editor, &history[STEPS]));
    for (int i = 0; i <= STEPS; i++)
        free(history[i].bytes);
    tti_editor_free(&editor);
    tti_breaks_free(&breaks);
}

/* Forwards and backwards through all kinds of bytes, one meets the same letters. */
static void check_letters(void)
{
    model text = random_text(20000, 20);
    tti_pieces pieces = in_pieces(&text);
    tti_editor editor = {0};
    int64_t *places = malloc(20001 * sizeof *places);
    int count = 0;

    CHECK(places != NULL && tti_editor_append(&editor, &pieces) == 0);
    for (int64_t at = 0; at < text.length; at = tti_editor_after(&editor, at)) {
        places[count++] = at;
        CHECK(!(at > 0 && text.bytes[at] == '\n' && text.bytes[at - 1] == '\r'));
    }
    for (int64_t at = text.length; at > 0 && count > 0;) {
        int64_t before = at;
        at = tti_editor_before(&editor, at);
        CHECK(at == places[--count]);
        for (int64_t inside = at; inside < before; inside++)
            CHECK(tti_editor_whole(&editor, inside) == at);
    }
    CHECK(count == 0);
    free(places);
    free(text.bytes);
    tti_pieces_free(&pieces);
    tti_editor_free(&editor);
}

/* A paste gets the line breaks of the text, and nothing else changes. */
static void check_breaks(void)
{
    static const char *const cases[][3] = {
        {"a\n", "x\r\ny\rz\r\r\n\n", "x\ny\rz\r\n\n"},
        {"a\r\n", "x\r\ny\rz\r\r\n\n\r", "x\r\ny\rz\r\r\n\r\n\r"},
        {"none", "\r\n\r\n", "\n\n"},
        {"\n\r\n", "\r\n", "\n"},
        {"a\r\nb\n", "\n", "\r\n"},
        {"a\r\n", "no break\r", "no break\r"}};

    for (int i = 0; i < 6; i++) {
        for (int cut = 0; cut <= (int)strlen(cases[i][1]); cut++) {
            tti_editor editor = {0};
            tti_pieces text = {0};
            editor.most = INT64_MAX;
            CHECK(tti_editor_set(&editor, cases[i][0], (int64_t)strlen(cases[i][0])) == 0);
            /* In two blocks, cut anywhere. */
            CHECK(tti_pieces_append(&text, cases[i][1], cut) == 0);
            tti_block_leave(text.spare);
            text.spare = NULL;
            CHECK(tti_pieces_append(&text, cases[i][1] + cut,
                                    (int64_t)strlen(cases[i][1]) - cut) == 0);
            CHECK(tti_editor_adapt(&editor, &text) == 0);
            CHECK(tti_pieces_equal(&text, cases[i][2], (int64_t)strlen(cases[i][2])));
            tti_pieces_free(&text);
            tti_editor_free(&editor);
        }
    }
}

/* A row that is found by going on from the one before is the same as one that is counted,
 * also if a letter with many accents lies where only the start of a long row is looked at. */
static void check_long_letters(void)
{
    char text[2000] = "x\n";
    tti_editor editor = {0};
    tti_breaks breaks = {0};
    tti_row row;

    memset(text + 2, 'a', 100);
    text[102] = ' ';
    memset(text + 103, 'b', 100);
    for (int i = 203; i < 1300; i += 2)
        memcpy(text + i, "\xCC\x81", 2);
    editor.most = INT64_MAX;
    for (int i = 0; i < 2; i++) { /* and one byte further */
        CHECK(tti_editor_set(&editor, text, (int64_t)strlen(text)) == 0);
        CHECK(tti_breaks_set(&breaks, &editor) == 0);
        tti_breaks_fit(&breaks, (201 + i) * 8); /* it just fits */
        tti_breaks_count(&breaks, &editor, 0);
        CHECK(breaks.rows == 2);
        row = tti_row_numbered(&breaks, &editor, 0);
        CHECK(tti_row_next(&breaks, &editor, &row) && !tti_row_next(&breaks, &editor, &row));
        memmove(text + 3, text + 2, strlen(text + 2) + 1);
    }
    tti_editor_free(&editor);
    tti_breaks_free(&breaks);
}

/* ---- In a window ---- */

static int window;
static int area;
static tt_event event;

static tti_item *item(void) { return &tti_items[tti_item_find(area)]; }

static void settle(void)
{
    while (tt_wait(&event, 0) > 0)
        ;
}

/* Until all rows are counted, as a program with its own loop does it. */
static void finish_item(int index)
{
    int descriptors[2];

    for (;;) {
        struct pollfd waiting[2];
        settle();
        if (tti_items[index].field->breaks.unknown == 0)
            return;
        CHECK(tt_descriptors(descriptors, 2) == 2);
        waiting[0] = (struct pollfd){descriptors[0], POLLIN, 0};
        waiting[1] = (struct pollfd){descriptors[1], POLLIN, 0};
        CHECK(poll(waiting, 2, 5000) > 0); /* otherwise nobody would go on */
    }
}

static void finish(void) { finish_item(tti_item_find(area)); }

static void key(int symbol, int modifiers)
{
    tti_key(tti_items[tti_item_find(window)].window, TTI_KEY_DOWN, 50, symbol, modifiers, "", 0);
}

/* A file with this text, open at its beginning. */
static int file_with(const char *bytes, int64_t length)
{
    char name[] = "/tmp/twotone-text-XXXXXX";
    int fd = mkstemp(name);

    CHECK(fd >= 0 && unlink(name) == 0);
    for (int64_t at = 0; at < length;) {
        ssize_t count = write(fd, bytes + at, (size_t)(length - at));
        if (count <= 0)
            abort();
        at += count;
    }
    CHECK(lseek(fd, 0, SEEK_SET) == 0);
    return fd;
}

/* What the event says, or 99 if it does not come. Without memory, a picture may fail before, and
 * tt_wait() says that; a program goes on then. */
static int loaded(void)
{
    int result;

    while ((result = tt_wait(&event, 5000)) > 0 || result == TT_ERROR_MEMORY)
        if (result > 0 && event.type == TT_EVENT_LOADED)
            return event.item == area && event.window == window ? event.value : 98;
    return 99;
}

static void check_reading(void)
{
    static const int64_t sizes[] = {0, 1, 65535, 65536, 65537, 9000000};
    char name[] = "/tmp/twotone-folder-XXXXXX";
    int ends[2];
    int fd;

    CHECK(tt_read_text(window, 0) == TT_ERROR_HANDLE && tt_read_text(area, -1) == TT_ERROR_VALUE);
    for (int i = 0; i < 6; i++) {
        model text = random_text(sizes[i], 12);
        fd = file_with(text.bytes, text.length);
        CHECK(tt_set_text(area, "old") == 0);
        CHECK(tt_read_text(area, fd) == 0 && close(fd) == 0);
        key('v', TT_CTRL); /* nothing can be changed yet */
        key(TT_KEY_DELETE, 0);
        CHECK(loaded() == 0);
        CHECK(tti_pieces_equal(&item()->field->editor.text, text.bytes, text.length));
        CHECK(item()->field->editor.cursor == 0);
        finish();
        CHECK(is_broken_right(tti_item_find(area)));
        free(text.bytes);
    }
    /* From the middle of a file. */
    fd = file_with("one two", 7);
    CHECK(lseek(fd, 4, SEEK_SET) == 4 && tt_read_text(area, fd) == 0 && loaded() == 0);
    CHECK(tti_pieces_equal(&item()->field->editor.text, "two", 3));
    /* Not possible: a folder. What was there is gone, and nothing half is left. */
    CHECK(mkdtemp(name) != NULL && close(fd) == 0 && (fd = open(name, O_RDONLY)) >= 0);
    CHECK(tt_read_text(area, fd) == 0 && loaded() == TT_ERROR_SYSTEM);
    CHECK(tt_text(area, NULL, 0) == 0 && close(fd) == 0 && rmdir(name) == 0);
    /* A pipe that brings nothing yet does not stop anybody. */
    CHECK(pipe(ends) == 0 && tt_read_text(area, ends[0]) == 0 && tt_wait(&event, 50) == 0);
    CHECK(tt_set_text(area, "mine") == 0);
    CHECK(write(ends[1], "late", 4) == 4 && close(ends[1]) == 0);
    CHECK(tt_wait(&event, 100) == 0 && tti_pieces_equal(&item()->field->editor.text, "mine", 4));
    CHECK(close(ends[0]) == 0);
    /* Closed in the middle of it. */
    CHECK(pipe(ends) == 0 && tt_read_text(area, ends[0]) == 0 && tt_close(window) == 0);
    CHECK(close(ends[1]) == 0 && close(ends[0]) == 0 && tt_wait(&event, 50) == 0);
}

/* How often a program with its own loop is woken up in this time. */
static int wakes_in(int milliseconds)
{
    int64_t end = tti_clock_ms() + milliseconds;
    int descriptors[2];
    int wakes = 0;

    for (;; wakes++) {
        struct pollfd waiting[2];
        int left = (int)(end - tti_clock_ms());
        settle();
        CHECK(tt_descriptors(descriptors, 2) == 2);
        waiting[0] = (struct pollfd){descriptors[0], POLLIN, 0};
        waiting[1] = (struct pollfd){descriptors[1], POLLIN, 0};
        if (left <= 0 || poll(waiting, 2, left) == 0)
            return wakes;
    }
}

/* What a slow file has brought is there, and nobody works while nothing more comes. */
static void check_slow_reading(void)
{
    static char block[65536];
    const tti_editor *editor = &item()->field->editor;
    int ends[2];

    memset(block, 'a', sizeof block);
    memcpy(block + sizeof block - 1, "\xC4", 1); /* the first half of a letter */
    CHECK(pipe(ends) == 0 && tt_read_text(area, ends[0]) == 0);
    CHECK(write(ends[1], block, sizeof block) == (ssize_t)sizeof block);
    CHECK(wakes_in(400) < 20 && editor->text.length == sizeof block);
    CHECK(wakes_in(200) < 3);
    /* What the user has selected stays, and the cursor stands between letters. */
    key('a', TT_CTRL);
    CHECK(write(ends[1], "\x8D rest", 6) == 6 && wakes_in(600) < 20);
    CHECK(editor->text.length == sizeof block + 6);
    CHECK(editor->mark == 0 && editor->cursor == sizeof block - 1);
    CHECK(close(ends[1]) == 0 && loaded() == 0 && close(ends[0]) == 0);
}

/* While a large file comes, a program that does not wait, or not for long, gets its turn. */
static void check_turns(void)
{
    enum { LARGE = 60 * 1000 * 1000 };
    int fd = file_with("", 0);

    CHECK(ftruncate(fd, LARGE) == 0);
    for (int patience = 0; patience < 3; patience += 2) {
        int64_t before = -1;
        int turns = 0;
        int is_there = 0;
        CHECK(lseek(fd, 0, SEEK_SET) == 0 && tt_read_text(area, fd) == 0);
        while (!is_there) {
            int64_t length;
            is_there = tt_wait(&event, patience) > 0 && event.type == TT_EVENT_LOADED;
            length = item()->field->editor.text.length;
            turns += length != before && length < LARGE;
            before = length;
        }
        CHECK(turns >= 3 && before == LARGE);
    }
    CHECK(close(fd) == 0 && tt_set_text(area, "") == 0);
}

/* Nothing of before is left when a file comes: no Undo, no kind of line break, and no news
 * of another file. */
static void check_reading_again(void)
{
    int ends[2];
    int fd = file_with("one\ntwo\n", 8);
    int other = tt_area(window, "");
    int seen = 0;

    CHECK(tt_set_text(area, "a\r\nb") == 0);
    key('a', TT_CTRL);
    key(TT_KEY_DELETE, 0);
    CHECK(tt_read_text(area, fd) == 0 && loaded() == 0);
    key('z', TT_CTRL);
    key(TT_KEY_ENTER, 0);
    CHECK(tti_pieces_equal(&item()->field->editor.text, "\none\ntwo\n", 9));
    /* Both are read, and the event of the second one waits already. */
    CHECK(lseek(fd, 0, SEEK_SET) == 0 && tt_read_text(area, fd) == 0);
    CHECK(pipe(ends) == 0 && tt_read_text(other, ends[0]) == 0);
    CHECK(write(ends[1], "x", 1) == 1 && close(ends[1]) == 0);
    poll(NULL, 0, 300);
    while (tt_wait(&event, 100) > 0) {
        if (event.type != TT_EVENT_LOADED)
            continue;
        CHECK(++seen == 1);
        CHECK(tt_set_text(event.item == area ? other : area, "mine") == 0);
    }
    CHECK(seen == 1 && close(fd) == 0 && close(ends[0]) == 0);
}

/* Rows of more than 2^31 pixels. */
static void check_far(void)
{
    enum { FEEDS = 100000000 };
    char *text = malloc(FEEDS + 1);
    tti_rect rect;
    int64_t before;

    if (text == NULL)
        abort();
    memset(text, '\n', FEEDS);
    text[FEEDS] = '\0';
    CHECK(tt_set_text(area, text) == 0);
    free(text);
    rect = item()->rect;
    key(TT_KEY_END, TT_CTRL);
    key(TT_KEY_PAGE_UP, 0);
    before = item()->offset;
    CHECK(before > INT32_MAX);
    tti_wheel(tti_items[tti_item_find(window)].window, rect.x + 50, rect.y + 50, -24, 0);
    CHECK(item()->offset == before - 24);
    CHECK(tt_set_text(area, "") == 0);
}

/* A log whose oldest lines go: the user goes on reading the same ones. */
static void check_log(void)
{
    int log = tt_log(window, 9000);
    tti_item *it = &tti_items[tti_item_find(log)];

    settle();
    for (int round = 0; round < 2; round++) {
        int64_t top;
        int64_t rest;
        char before[8] = "", after[8] = "";
        for (int i = 0; i < 9000; i++) {
            char line[120];
            snprintf(line, sizeof line, "%05d %*s", i, 60 + i % 40, "words words words");
            CHECK(tt_add(log, line) == 0);
        }
        settle();
        tti_input_scroll_to(tti_item_find(log), round == 0 ? it->offset - 3 * TTI_LOG_LINE - 5
                                                           : it->content / 3 + 5);
        if (round == 1) { /* then most rows are not counted */
            it->field->breaks.width = 100;
            tti_field_fit(tti_item_find(log));
            CHECK(it->field->breaks.unknown > 0);
        }
        rest = it->offset % TTI_LOG_LINE;
        top = row_start(it->field, it->offset / TTI_LOG_LINE);
        tti_pieces_copy(&it->field->editor.text, top, before, 5);
        CHECK(tt_add(log, "1\n2\n3\n4\n5\n6\n7\n8\n9\n10") == 0);
        top = row_start(it->field, it->offset / TTI_LOG_LINE);
        tti_pieces_copy(&it->field->editor.text, top, after, 5);
        CHECK(strcmp(before, after) == 0 && before[0] != '\0');
        CHECK(rest == it->offset % TTI_LOG_LINE);
        settle();
        CHECK(is_drawn_completely());
        finish_item(tti_item_find(log));
        CHECK(is_broken_right(tti_item_find(log)));
    }
}

/* A file that is larger than what the program may have. A sanitizer needs all addresses for
 * itself, so there it is left out. */
#if defined __SANITIZE_ADDRESS__ || defined __SANITIZE_THREAD__ || !defined RLIMIT_AS
static void check_little_memory(void) {}
#else
static void check_little_memory(void)
{
    enum { LARGE = 200 * 1000 * 1000, SOME = 60 * 1000 * 1000 };
    struct rlimit before, less;
    int fd = file_with("", 0);
    void *volatile held; /* or the compiler leaves both calls out */

    CHECK(ftruncate(fd, LARGE) == 0);
    CHECK(getrlimit(RLIMIT_AS, &before) == 0);
    /* As much as is in use now, and some more. Found by asking until it is refused. */
    less = before;
    for (rlim_t most = 16 * 1000 * 1000;; most += most / 4) {
        less.rlim_cur = most;
        if (setrlimit(RLIMIT_AS, &less) != 0)
            break;
        held = malloc(SOME);
        if (held != NULL) {
            free(held);
            break;
        }
    }
    CHECK(tt_read_text(area, fd) == 0);
    CHECK(loaded() == TT_ERROR_MEMORY && tt_text(area, NULL, 0) == 0);
    CHECK(setrlimit(RLIMIT_AS, &before) == 0);
    key(TT_KEY_ENTER, 0); /* it goes on living */
    settle();
    CHECK(tt_text(area, NULL, 0) == 1);
    CHECK(is_drawn_completely()); /* this looks at a second picture, which needs memory */
    CHECK(lseek(fd, LARGE - 1000, SEEK_SET) > 0 && tt_read_text(area, fd) == 0);
    CHECK(close(fd) == 0 && loaded() == 0 && tt_text(area, NULL, 0) == 1000);
}
#endif

/* What is at the top of the area now, as a place in the text. */
static int64_t at_top(void)
{
    return row_start(item()->field, item()->offset / TTI_AREA_LINE);
}

/* A letter that is cut at the very end: nothing behind it may be read. Texts of all lengths,
 * because only some of them fill their memory completely. The sanitizer sees it. */
static void check_cut_letters(void)
{
    static const char *const ends[] = {"\xC4", "\xE2", "\xE2\x86", "\xF0\x9F\x98"};
    char text[300];

    for (int length = 0; length < 260; length++) {
        const char *end = ends[length % 4];
        memset(text, 'a', sizeof text);
        memcpy(text + length, end, strlen(end) + 1);
        CHECK(tt_set_text(area, text) == 0);
        settle();
        key(TT_KEY_END, TT_CTRL);
        settle();
        CHECK(is_drawn_completely());
    }
}

/* While the rest of the text is counted, nothing on the screen moves. */
static void check_quiet(void)
{
    model text = random_text(6000000, 30);
    int bar = 0;

    text.bytes[text.length] = '\0';
    for (int64_t i = 0; i < text.length; i++)
        text.bytes[i] = text.bytes[i] == '\0' ? '0' : text.bytes[i];
    for (int round = 0; round < 6; round++) {
        int64_t place;
        int64_t offset;
        CHECK(tt_set_text(area, "") == 0 && tt_set_text(area, text.bytes) == 0);
        CHECK(item()->field->breaks.unknown > 0);
        if (round == 1)
            key(TT_KEY_END, TT_CTRL);
        else if (round == 2)
            tti_input_scroll_to(tti_item_find(area), item()->content / 2);
        else if (round == 3)
            tti_input_scroll_to(tti_item_find(area), item()->content);
        else if (round >= 4) {
            key(TT_KEY_END, TT_CTRL);
            for (int i = 0; i < (round == 4 ? 300 : 7); i++)
                key(TT_KEY_PAGE_UP, 0);
        }
        CHECK(item()->field->breaks.unknown > 0);
        place = at_top();
        offset = item()->offset % TTI_AREA_LINE;
        finish();
        CHECK(at_top() == place && item()->offset % TTI_AREA_LINE == offset);
        CHECK(item()->content == item()->field->breaks.rows * TTI_AREA_LINE + 2 * TTI_AREA_ABOVE);
        CHECK(is_drawn_completely());
        if (round == 1 || round == 3)
            CHECK(item()->offset == item()->content - item()->seen);
        bar += item()->offset > 0;
    }
    CHECK(bar == 5);
    free(text.bytes);
}

/* Keys in a text with everything in it, and drawn as it should be. */
static void check_keys(void)
{
    static const int keys[] = {TT_KEY_UP,   TT_KEY_DOWN,  TT_KEY_LEFT,    TT_KEY_RIGHT,
                               TT_KEY_HOME, TT_KEY_END,   TT_KEY_PAGE_UP, TT_KEY_PAGE_DOWN,
                               TT_KEY_ENTER, TT_KEY_DELETE, TT_KEY_BACKSPACE, 'c', 'x', 'v', 'z',
                               'y', 'a'};
    model text = random_text(700000, 200);
    int fd = file_with(text.bytes, text.length);

    CHECK(tt_read_text(area, fd) == 0 && loaded() == 0 && close(fd) == 0);
    for (int i = 0; i < 1500; i++) {
        int number = below(200) == 0 ? 16 : below(16);
        int ctrl = number > 10 || below(9) == 0;
        int modifiers = ctrl ? TT_CTRL : below(3) == 0 ? TT_SHIFT : 0;
        key(keys[number], modifiers);
        if (i % 50 == 0) {
            settle();
            CHECK(is_drawn_completely());
        }
        CHECK(item()->offset >= 0 && item()->offset <= item()->content);
    }
    while (item()->field->editor.done.count > 0)
        key('z', TT_CTRL);
    finish();
    CHECK(is_drawn_completely());
    free(text.bytes);
}

/* How many rounds of random changes can be given. */
int main(int count, char **arguments)
{
    int rounds = count > 1 ? atoi(arguments[1]) : 1;
    static void (*const checks[])(void) = {
        check_reading, check_turns, check_slow_reading, check_reading_again, check_log,
        check_cut_letters,
        check_quiet, check_keys, check_far, check_little_memory};

    check_letters();
    check_long_letters();
    check_breaks();
    for (int i = 0; i < rounds; i++) {
        check_changes(300000, 10);         /* short lines */
        check_changes(600000, 20000);      /* some that are very long */
        check_changes(400000, 2000000000); /* none at all */
        check_changes(100, 5);
        check_changes(200000, 1);          /* only line breaks */
    }
    setenv("TT_SCALE", "1", 1);
    for (int i = 0; i < (int)(sizeof checks / sizeof checks[0]); i++) {
        CHECK(tt_init(TT_API_1) == 0);
        window = tt_window("Area", 2);
        area = tt_area(window, "");
        CHECK(tt_show(window) == 0);
        for (int j = 0; j < 100 && item()->seen == 0; j++)
            tt_wait(&event, 50); /* a Wayland server says a moment later how large it is */
        CHECK(item()->seen > 0);
        settle();
        CHECK(tt_set_focus(area) == 0);
        checks[i]();
        tt_quit();
    }
    return CHECK_RESULT();
}
