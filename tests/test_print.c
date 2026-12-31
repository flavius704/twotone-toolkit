/* The whole way of a print: the program is asked for its pages, the user chooses a file, and
 * it is there. And everything that can come between: the user gives up, the program closes
 * the window, a disk is full. */
#include "redraw.h"
#include "user.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

static char root[] = "/tmp/twotone-print-test-XXXXXX";
static int window, plain; /* with all colours, and with two */

/* This stands before the one of the system, also for the library: a disk that takes its time, or
 * that has a fault. The library calls it just before the new file takes its place. */
static pthread_mutex_t disk = PTHREAD_MUTEX_INITIALIZER;
static int is_disk_bad;
static int is_disk_slow;

int fsync(int fd)
{
    (void)fd;
    pthread_mutex_lock(&disk);
    pthread_mutex_unlock(&disk);
    if (is_disk_slow)
        nanosleep(&(struct timespec){0, 200000000}, NULL);
    errno = EIO;
    return is_disk_bad ? -1 : 0;
}

/* The library calls it when all is written, to give the new file the mode of the old one. What
 * could others do with it until then? */
static mode_t mode_before, mode_after;

int fchmod(int fd, mode_t mode)
{
    struct stat about;

    mode_after = mode;
    mode_before = fstat(fd, &about) == 0 ? about.st_mode & 0777 : 0;
    return 0;
}

static const char *in_root(const char *name)
{
    static char path[2][400];
    static int which;

    which = !which;
    snprintf(path[which], sizeof path[which], "%s/%s", root, name);
    return path[which];
}

static int part(int dialog, int kind, int number)
{
    for (int i = tti_item_find(dialog); i >= 0; i = tti_item_after(i))
        if (tti_items[i].kind == kind && number-- == 0)
            return tti_item_handle(i);
    return 0;
}

enum { CANCEL, SAVE };
static int button(int dialog, int which) { return part(dialog, TTI_BUTTON, which); }

static void press(int item)
{
    CHECK(item != 0);
    point(TTI_PRESS, item);
    point(TTI_RELEASE, item);
}

/* The next event of this kind. Others are thrown away. */
static tt_event wait_for(int type)
{
    tt_event next;

    for (int patience = 100; patience > 0; patience--)
        while (tt_wait(&next, 50) > 0)
            if (next.type == type)
                return next;
    /* Without it, nothing of what follows makes sense. */
    fprintf(stderr, "event %d did not come\n", type);
    exit(1);
}

/* The window that a print has opened above itself, or 0. */
static int question_of(int job)
{
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (tti_windows[i].kind != 0 && tti_windows[i].owner == place_of(job))
            return tti_item_handle(tti_windows[i].item);
    return 0;
}

/* Up to the moment when the pages are made. */
static void choose_file(int job, const char *path)
{
    int question;

    press(button(job, SAVE));
    settle();
    question = question_of(job);
    CHECK(question != 0);
    tt_set_text(part(question, TTI_FIELD, 1), path);
    CHECK(tt_set_focus(part(question, TTI_FIELD, 1)) == 0);
    key(question, TT_KEY_ENTER, 0);
}

/* A print for which the number of pages is said already. */
static int start(int in, int count)
{
    int job = tt_print(in, "notes.txt", 0);

    CHECK(job > 0);
    CHECK(wait_for(TT_EVENT_PAPER).item == job);
    CHECK(tt_set_pages(job, count, 0) == 0);
    settle();
    return job;
}

static char *file_text(const char *path)
{
    static char bytes[1 << 20];
    FILE *file = fopen(path, "rb");
    size_t length = file == NULL ? 0 : fread(bytes, 1, sizeof bytes - 1, file);

    if (file != NULL)
        fclose(file);
    for (size_t i = 0; i < length; i++) /* for strstr() */
        if (bytes[i] == '\0')
            bytes[i] = ' ';
    bytes[length] = '\0';
    return bytes;
}

/* Folders with only what belongs there: no part of an unfinished file is left. */
static int is_only(const char *name)
{
    char command[1000];

    snprintf(command, sizeof command, "test \"$(ls -A '%s')\" = '%s'", root, name);
    return system(command) == 0;
}

static int has_words(int job, const char *words)
{
    char text[1000] = "";

    tt_answer(job, text, sizeof text);
    if (strcmp(text, words) == 0)
        return 1;
    fprintf(stderr, "\"%s\" and not \"%s\"\n", text, words);
    return 0;
}

/* ---- */

static void draw(int job, int page)
{
    static const uint32_t red[4] = {0xFF0000, 0xFF0000, 0xFF0000, 0xFF0000};
    char text[100];

    snprintf(text, sizeof text, "This is page %d", page);
    CHECK(tt_draw_text(job, 0, 0, text, -1) == 0);
    CHECK(tt_draw_text(job, 0, 16, "only a part", 4) == 0);
    CHECK(tt_draw_line(job, 0, 40, 100, 40, 0) == 0);
    CHECK(tt_draw_box(job, 0, 50, 100, 20, 2) == 0);
    CHECK(tt_draw_box(job, 0, 80, 100, 20, TT_DRAW_FILLED) == 0);
    CHECK(tt_draw_colour(job, 0xFF0000) == 0);
    CHECK(tt_draw_picture(job, 0, 110, 50, 50, TT_PICTURE_RGB, 2, 2, 8, red) == 0);
    CHECK(tt_draw_picture(job, 60, 110, 50, 50, TT_PICTURE_BITS, 8, 2, 1, "\xF0\x0F") == 0);
}

static void check_way(void)
{
    int job = tt_print(window, "notes.txt", 0);
    tt_paper_info paper;
    const char *text;
    tt_event next;

    CHECK(job > 0);
    next = wait_for(TT_EVENT_PAPER);
    CHECK(next.item == job && next.window == window);
    CHECK(tt_paper(job, &paper) == 0);
    CHECK(paper.real_width == 180000 && paper.real_height == 267000);
    CHECK(paper.width == 680 && paper.height == 1009 && paper.selection == 0);
    /* Before the number is said, there is nothing to save. */
    CHECK(tt_draw_width(job, "abc", -1) == 24);
    CHECK(tt_draw_text(job, 0, 0, "too early", -1) == TT_ERROR_VALUE);
    CHECK(tt_page_done(job) == TT_ERROR_VALUE);
    settle();
    CHECK(state(button(job, SAVE)) & TTI_DISABLED);
    CHECK(tt_draw_font(job, "", 32) == 0 && tt_draw_width(job, "abc", 2) == 32);
    CHECK(tt_draw_font(job, "", 16) == 0 && tt_draw_width(job, "abc", 1000) == 24);
    CHECK(tt_set_pages(job, 0, 0) == 0 && (state(button(job, SAVE)) & TTI_DISABLED));
    CHECK(tt_set_pages(job, 3, 2) == 0 && !(state(button(job, SAVE)) & TTI_DISABLED));
    CHECK(is_drawn_completely());
    choose_file(job, in_root("a.pdf"));
    for (int page = 1; page <= 3; page++) {
        next = wait_for(TT_EVENT_PAGE);
        CHECK(next.item == job && next.window == window && next.value == page);
        CHECK(has_words(job, ""));
        draw(job, page);
        CHECK(is_drawn_completely());
        CHECK(tt_page_done(job) == 0 && tt_page_done(job) == TT_ERROR_VALUE);
    }
    next = wait_for(TT_EVENT_PRINTED);
    CHECK(next.item == job && next.window == window && next.value == 1);
    CHECK(has_words(job, in_root("a.pdf")));
    CHECK(tt_wait(&next, 0) == 0);
    CHECK(tt_paper(job, &paper) == TT_ERROR_HANDLE);
    CHECK(is_only("a.pdf"));
    text = file_text(in_root("a.pdf"));
    CHECK(strstr(text, "[(This is page 1)]TJ") != NULL && strstr(text, "(This is page 3)") != NULL);
    CHECK(strstr(text, "[(only)]TJ") != NULL && strstr(text, "/Count 3") != NULL);
    CHECK(strstr(text, "1 0 0 rg 1 0 0 RG") != NULL && strstr(text, "%%EOF") != NULL);
}

/* The program finds out at the end how many there are. */
static void check_unknown(void)
{
    int job = start(window, -1);
    tt_event next = {.value = 0};

    choose_file(job, in_root("b.pdf"));
    while (next.value < 5) {
        int before = next.value;
        next = wait_for(TT_EVENT_PAGE);
        CHECK(next.value == before + 1);
        if (next.value == 5)
            CHECK(tt_set_pages(job, 4, 0) == 0);
        else
            CHECK(tt_draw_text(job, 0, 0, "x", -1) == 0);
        CHECK(tt_page_done(job) == 0);
    }
    CHECK(wait_for(TT_EVENT_PRINTED).value == 1);
    CHECK(strstr(file_text(in_root("b.pdf")), "/Count 4") != NULL);
    settle();
    unlink(in_root("b.pdf"));
}

/* A PDF file must have a page. The old file is not replaced by nothing. */
static void check_nothing(void)
{
    int job = start(window, -1);
    tt_event next;

    choose_file(job, in_root("none.pdf"));
    CHECK(wait_for(TT_EVENT_PAGE).value == 1);
    CHECK(tt_set_pages(job, 0, 0) == 0 && tt_page_done(job) == 0);
    next = wait_for(TT_EVENT_PRINTED);
    CHECK(next.value == TT_ERROR_VALUE && has_words(job, "There is no page to print"));
    settle();
    CHECK(is_only("a.pdf"));
}

/* One page into this file, from beginning to end. Returns the result. */
static int print_into(const char *path)
{
    int job = start(window, 1);
    int question;
    int result;

    choose_file(job, path);
    settle();
    question = question_of(job); /* the file is there already */
    if (question != 0 && question_of(question) != 0) {
        press(button(question_of(question), 0));
        CHECK(wait_for(TT_EVENT_PAGE).value == 1);
    }
    CHECK(tt_page_done(job) == 0);
    result = wait_for(TT_EVENT_PRINTED).value;
    settle();
    return result;
}

/* What is set before the first page holds at the start of each one. */
static void check_styles(void)
{
    int job = start(window, 2);
    const char *text;
    char *second;

    CHECK(tt_draw_area(job, 1800, 2670) == 0 && tt_draw_font(job, "", 40) == 0);
    CHECK(tt_draw_colour(job, 0x0000FF) == 0);
    choose_file(job, in_root("c.pdf"));
    for (int page = 0; page < 2; page++) {
        CHECK(wait_for(TT_EVENT_PAGE).item == job);
        CHECK(tt_draw_text(job, 0, 0, "first", -1) == 0);
        CHECK(tt_draw_area(job, 0, 0) == 0 && tt_draw_font(job, "", 16) == 0);
        CHECK(tt_draw_colour(job, 0) == 0 && tt_draw_width(job, "12", -1) == 16);
        CHECK(tt_draw_text(job, 0, 0, "then", -1) == 0);
        CHECK(tt_page_done(job) == 0);
        CHECK(tt_draw_width(job, "12", -1) == 40);
    }
    CHECK(wait_for(TT_EVENT_PRINTED).value == 1);
    text = file_text(in_root("c.pdf"));
    CHECK(strstr(text, "0.283464567 0 0 -0.283464567") != NULL);
    second = strstr(text, "(then)");
    CHECK(second != NULL && strstr(second, "0 0 1 rg") != NULL &&
          strstr(second, "/F0 40 Tf[(first)]TJ") != NULL);
    settle();
    unlink(in_root("c.pdf"));
}

/* The old file stays as it is until the new one is complete. */
static void check_giving_up(void)
{
    tt_event next;
    FILE *file = fopen(in_root("old.pdf"), "wb");
    int job;

    unlink(in_root("a.pdf"));
    CHECK(file != NULL && fputs("old", file) >= 0 && fclose(file) == 0);
    CHECK(chmod(in_root("old.pdf"), 0640) == 0);

    /* At once, with the button, with Escape, and in the question. */
    for (int way = 0; way < 3; way++) {
        job = start(window, 1);
        if (way == 0) {
            press(button(job, CANCEL));
        } else if (way == 1) {
            key(job, TT_KEY_ESCAPE, 0);
        } else {
            press(button(job, SAVE));
            settle();
            key(question_of(job), TT_KEY_ESCAPE, 0);
            settle();
            CHECK(place_of(job) >= 0 && question_of(job) == 0);
            key(job, TT_KEY_ESCAPE, 0);
        }
        next = wait_for(TT_EVENT_PRINTED);
        CHECK(next.item == job && next.value == 0 && has_words(job, ""));
        settle();
        CHECK(place_of(job) < 0);
    }

    /* While a thousand pages are being made. The user is heard between two of them. */
    job = start(window, 1000);
    choose_file(job, in_root("old.pdf"));
    settle();
    press(button(question_of(question_of(job)), 0)); /* "Replace" */
    for (int page = 1; page <= 10; page++) {
        CHECK(wait_for(TT_EVENT_PAGE).value == page);
        if (page == 10)
            press(button(job, CANCEL));
        CHECK(tt_page_done(job) == 0);
    }
    CHECK(wait_for(TT_EVENT_PRINTED).value == 0);
    settle();
    CHECK(is_only("old.pdf") && strcmp(file_text(in_root("old.pdf")), "old") == 0);

    /* And now to the end. Whoever could read the old one can read the new one. */
    job = start(window, 1);
    choose_file(job, in_root("old.pdf"));
    settle();
    press(button(question_of(question_of(job)), 0));
    CHECK(wait_for(TT_EVENT_PAGE).value == 1 && tt_page_done(job) == 0);
    CHECK(wait_for(TT_EVENT_PRINTED).value == 1);
    settle();
    CHECK(is_only("old.pdf") && strncmp(file_text(in_root("old.pdf")), "%PDF", 4) == 0);
    CHECK(mode_after == 0640);
    unlink(in_root("old.pdf"));
}

/* Cancelled at the last moment, by a program that is slow after that. */
static void check_late_cancel(void)
{
    int job = start(window, 1);

    choose_file(job, in_root("late.pdf"));
    CHECK(wait_for(TT_EVENT_PAGE).value == 1);
    pthread_mutex_lock(&disk);
    CHECK(tt_page_done(job) == 0);
    for (int i = 0; i < 100 && is_only(""); i++) /* until the thread writes */
        tt_wait(&event, 20);
    press(button(job, CANCEL));
    CHECK(wait_for(TT_EVENT_PRINTED).value == 0);
    pthread_mutex_unlock(&disk);
    nanosleep(&(struct timespec){0, 300000000}, NULL);
    CHECK(is_only(""));
    settle();
}

static void check_files(void)
{
    char name[300];
    struct stat about;
    int fd;

    /* A disk with a fault: the old file is still the old one. */
    fd = open(in_root("old.pdf"), O_WRONLY | O_CREAT, 0600);
    CHECK(fd >= 0 && write(fd, "old", 3) == 3 && close(fd) == 0);
    is_disk_bad = 1;
    CHECK(print_into(in_root("old.pdf")) == TT_ERROR_SYSTEM);
    is_disk_bad = 0;
    CHECK(is_only("old.pdf") && strcmp(file_text(in_root("old.pdf")), "old") == 0);
    /* A link stays one, and the file behind it is new. */
    CHECK(symlink("old.pdf", in_root("link.pdf")) == 0);
    CHECK(print_into(in_root("link.pdf")) == 1);
    CHECK(lstat(in_root("link.pdf"), &about) == 0 && S_ISLNK(about.st_mode) && mode_before == 0600);
    CHECK(strncmp(file_text(in_root("old.pdf")), "%PDF", 4) == 0);
    CHECK(stat(in_root("old.pdf"), &about) == 0 && (about.st_mode & 0777) == 0600);
    unlink(in_root("old.pdf")); /* now it leads nowhere */
    CHECK(print_into(in_root("link.pdf")) == TT_ERROR_SYSTEM);
    CHECK(is_only("link.pdf"));
    unlink(in_root("link.pdf"));
    /* The longest name that there can be. */
    memset(name, 'x', 255);
    memcpy(name + 251, ".pdf", 5);
    CHECK(print_into(in_root(name)) == 1 && is_only(name));
    unlink(in_root(name));
}

static void check_names(void)
{
    static const char *const names[][2] = {
        {"notes.txt", "notes.pdf"},       {"Dr. Smith's letter", "Dr. Smith's letter.pdf"},
        {"2024.12.31", "2024.12.31.pdf"}, {"", "Document.pdf"},
        {"..", "Document.pdf"},           {".profile", "profile.pdf"},
        {"a/b.c", "a-b.pdf"}};
    char text[1100];

    for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
        int job = tt_print(window, names[i][0], 0);
        CHECK(wait_for(TT_EVENT_PAPER).item == job && tt_set_pages(job, 1, 0) == 0);
        settle();
        press(button(job, SAVE));
        settle();
        tt_text(part(question_of(job), TTI_FIELD, 1), text, sizeof text);
        CHECK(strcmp(text, names[i][1]) == 0);
        CHECK(tt_close(job) == 0);
        settle();
    }
    memset(text, 'x', 1000);
    text[1000] = '\0';
    CHECK(tt_close(tt_print(window, text, 0)) == 0);
}

/* The program ends while the file is written: nothing half stays behind. */
static void check_quit(void)
{
    int job = start(window, 1);

    choose_file(job, in_root("quit.pdf"));
    CHECK(wait_for(TT_EVENT_PAGE).value == 1);
    is_disk_slow = 1;
    CHECK(tt_page_done(job) == 0);
    for (int i = 0; i < 100 && is_only(""); i++) /* until the thread writes */
        tt_wait(&event, 20);
    CHECK(!is_only(""));
    tt_quit();
    CHECK(is_only(""));
}

/* The program takes it back, at every step. No event comes afterwards. */
static void check_closing(void)
{
    for (int step = 0; step < 6; step++) {
        int other = tt_window("Other", TT_COLOURS_FULL);
        int job;
        CHECK(tt_show(other) == 0);
        settle();
        job = tt_print(other, "", TT_PRINT_SELECTION);
        CHECK(job > 0);
        if (step > 0)
            wait_for(TT_EVENT_PAPER);
        if (step > 1) {
            CHECK(tt_set_pages(job, 1, 0) == 0);
            settle(); /* nobody can press a button that is not there yet */
            choose_file(job, in_root("closed.pdf"));
        }
        if (step > 2)
            wait_for(TT_EVENT_PAGE);
        if (step > 3)
            CHECK(tt_draw_text(job, 0, 0, "x", -1) == 0);
        if (step > 4)
            CHECK(tt_page_done(job) == 0);
        CHECK(tt_close(step % 2 ? job : other) == 0);
        CHECK(tt_page_done(job) == TT_ERROR_HANDLE);
        while (tt_wait(&event, 100) > 0)
            CHECK(event.item != job);
        if (step % 2)
            CHECK(tt_close(other) == 0);
    }
    unlink(in_root("closed.pdf"));
}

static void check_errors(void)
{
    static const uint32_t pixel = 0;
    char long_name[2000];
    tt_paper_info paper;
    tt_event next;
    int job;

    memset(long_name, 'x', sizeof long_name);
    long_name[sizeof long_name - 1] = '\0';
    CHECK(tt_print(window, NULL, 0) == TT_ERROR_VALUE);
    CHECK(tt_print(window, long_name, 0) == TT_ERROR_VALUE); /* 1999 bytes */
    CHECK(tt_print(window, "x", 2) == TT_ERROR_VALUE);
    CHECK(tt_print(0, "x", 0) == TT_ERROR_HANDLE);
    CHECK(tt_paper(window, &paper) == TT_ERROR_HANDLE);
    CHECK(tt_draw_text(window, 0, 0, "x", -1) == TT_ERROR_HANDLE);

    job = start(plain, 1);
    CHECK(tt_paper(job, NULL) == TT_ERROR_VALUE);
    CHECK(tt_set_pages(job, -2, 0) == TT_ERROR_VALUE && tt_set_pages(job, 3, 4) == TT_ERROR_VALUE);
    CHECK(tt_draw_area(job, 5, 0) == TT_ERROR_VALUE && tt_draw_area(job, -1, -1) == TT_ERROR_VALUE);
    CHECK(tt_draw_font(job, NULL, 16) == TT_ERROR_VALUE);
    CHECK(tt_draw_font(job, "", 0) == TT_ERROR_VALUE);
    CHECK(tt_draw_font(job, "exact:No such font:Bold", 20) == 1);
    CHECK(tt_draw_width(job, NULL, 0) == TT_ERROR_VALUE);
    CHECK(tt_draw_width(job, "x", -2) == TT_ERROR_VALUE);
    CHECK(tt_draw_fitting(job, "x", 1, -1) == TT_ERROR_VALUE);
    CHECK(tt_draw_colour(job, 0xFF0000) == TT_ERROR_COLOURS && tt_draw_colour(job, 0xFFFFFF) == 0);
    CHECK(tt_draw_colour(job, -1) == TT_ERROR_VALUE && tt_draw_colour(job, 0) == 0);
    if (access("/dev/full", W_OK) == 0) {
        choose_file(job, "/dev/full");
        settle();
        if (question_of(job) != 0 && question_of(question_of(job)) != 0)
            press(button(question_of(question_of(job)), 0));
    } else {
        choose_file(job, in_root("x.pdf"));
    }
    CHECK(wait_for(TT_EVENT_PAGE).value == 1);
    CHECK(tt_draw_line(job, 0, 0, 0, 0, -1) == TT_ERROR_VALUE);
    CHECK(tt_draw_box(job, 0, 0, -1, 0, 0) == TT_ERROR_VALUE);
    CHECK(tt_draw_box(job, 0, 0, 1, 1, -2) == TT_ERROR_VALUE);
    CHECK(tt_draw_picture(job, 0, 0, 1, 1, TT_PICTURE_RGB, 1, 1, 4, &pixel) == TT_ERROR_COLOURS);
    CHECK(tt_draw_picture(job, 0, 0, 1, 1, TT_PICTURE_BITS, 9, 1, 1, &pixel) == TT_ERROR_VALUE);
    CHECK(tt_draw_picture(job, 0, 0, 1, 1, 0, 1, 1, 1, &pixel) == TT_ERROR_VALUE);
    CHECK(tt_draw_picture(job, 0, 0, 1, 1, TT_PICTURE_BITS, 1, 1, 1, NULL) == TT_ERROR_VALUE);
    CHECK(tt_page_done(job) == 0);
    next = wait_for(TT_EVENT_PRINTED);
    if (access("/dev/full", W_OK) == 0)
        CHECK(next.value == TT_ERROR_SYSTEM && has_words(job, strerror(ENOSPC)));
    settle();
    unlink(in_root("x.pdf"));
}

int main(void)
{
    if (mkdtemp(root) == NULL)
        return 2;
    CHECK(tt_print(1, "x", 0) == TT_ERROR_NOT_STARTED);
    CHECK(tt_page_done(1) == TT_ERROR_HANDLE);
    if (tt_init(TT_API_1) != 0)
        return 2;
    window = tt_window("Print", TT_COLOURS_FULL);
    plain = tt_window("Print in two colours", TT_COLOURS_2);
    tt_label(window, "Something to print");
    tt_label(plain, "Something to print");
    CHECK(tt_show(window) == 0 && tt_show(plain) == 0);
    settle();
    check_way();
    check_unknown();
    check_nothing();
    check_styles();
    check_giving_up();
    check_closing();
    check_late_cancel();
    check_files();
    check_names();
    check_errors();
    check_quit();
    CHECK(rmdir(root) == 0);
    return CHECK_RESULT();
}
