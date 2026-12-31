/* Large texts in the text area of a window. What needs no window is in test_rows.c. */
#include "area_rows.h"
#include "check.h"
#include "event.h"
#include "input.h"
#include "layout.h"
#include "look.h"
#include "model.h"
#include "paint.h"
#include "redraw.h"
#include "twotone.h"

#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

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
    CHECK(pipe(ends) == 0 && tt_read_text(area, ends[0]) == 0);
    while (tt_wait(&event, 50) > 0)
        CHECK(event.type == TT_EVENT_CURSOR);
    CHECK(tt_set_text(area, "mine") == 0);
    CHECK(write(ends[1], "late", 4) == 4 && close(ends[1]) == 0);
    while (tt_wait(&event, 100) > 0)
        CHECK(event.type == TT_EVENT_CURSOR);
    CHECK(tti_pieces_equal(&item()->field->editor.text, "mine", 4));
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
/* The Hurd does not count what malloc() gets from brk(), and its heap has a hole afterwards.
 * So this is tried in a process of its own. */
static int is_memory_limited(void)
{
    int status = 0;
    pid_t child = fork();

    if (child == 0) {
        struct rlimit little;
        void *volatile held;

        getrlimit(RLIMIT_AS, &little);
        little.rlim_cur = 16 * 1000 * 1000;
        setrlimit(RLIMIT_AS, &little);
        held = malloc(60 * 1000 * 1000);
        _exit(held == NULL);
    }
    CHECK(child > 0 && waitpid(child, &status, 0) == child);
    return WIFEXITED(status) && WEXITSTATUS(status) == 1;
}

static void check_little_memory(void)
{
    enum { LARGE = 200 * 1000 * 1000, SOME = 60 * 1000 * 1000 };
    struct rlimit before, less;
    int fd;
    void *volatile held; /* or the compiler leaves both calls out */

    if (!is_memory_limited())
        return;
    fd = file_with("", 0);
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
int main(int argc, char **argv)
{
    /* The first one asks how much memory is left, so nobody may have freed much before. */
    static void (*const checks[])(void) = {
        check_little_memory, check_reading, check_turns, check_slow_reading, check_reading_again,
        check_log, check_cut_letters, check_keys, check_quiet, check_far};

    setenv("TT_SCALE", "1", 1);
    for (int i = 0; i < (int)(sizeof checks / sizeof checks[0]); i++) {
        if (!is_in_part(argc, argv, i))
            continue;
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
