/* The whole way of a print: the program is asked for its pages, the user chooses a file, and
 * it is there. And everything that can come between: the user gives up, the program closes
 * the window, a disk is full. */
#define _XOPEN_SOURCE 700 /* as in saving.c: with it, NetBSD's fchown() has another name */
#include "carrier.h"
#include "event.h"
#include "image.h"
#include "menu.h"
#include "print_memory.h"
#include "redraw.h"
#include "rows.h"
#include "tabs.h"
#include "user.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

static char root[] = "/tmp/twotone-print-test-XXXXXX";
static char settings[] = "/tmp/twotone-print-settings-XXXXXX"; /* never those of the user */
static int window, plain; /* with all colours, and with two */

/* This stands before the one of the system, also for the library: a disk that takes its time, or
 * that has a fault. The library calls it just before the new file takes its place. */
static pthread_mutex_t disk = PTHREAD_MUTEX_INITIALIZER;
static int is_disk_bad;
static int is_disk_stuck; /* until this is 0 again */
static int is_owner_stuck; /* the same, but only for the owner of a file */

static void set_disk(int is_bad, int is_stuck)
{
    pthread_mutex_lock(&disk);
    is_disk_bad = is_bad;
    is_disk_stuck = is_stuck;
    is_owner_stuck = 0;
    pthread_mutex_unlock(&disk);
}

/* 1 if the disk has a fault. */
static int wait_for_disk(const int *is_stuck)
{
    int must_wait, is_bad;

    do {
        nanosleep(&(struct timespec){0, 1000000L}, NULL);
        pthread_mutex_lock(&disk);
        must_wait = *is_stuck;
        is_bad = is_disk_bad;
        pthread_mutex_unlock(&disk);
    } while (must_wait);
    return is_bad;
}

int fsync(int fd)
{
    int is_bad = wait_for_disk(&is_disk_stuck);

    (void)fd;
    errno = EIO;
    return is_bad ? -1 : 0;
}

/* The library calls it to give the new file the group of the old one. Until then nobody else may
 * read it, and there should be nothing in it. */
static int may_give_group = 1;
static gid_t group_given;
static struct stat before_group;

int fchown(int fd, uid_t user, gid_t group)
{
    CHECK(user == (uid_t)-1 && fstat(fd, &before_group) == 0);
    group_given = group;
    wait_for_disk(&is_owner_stuck);
    errno = EPERM;
    return may_give_group ? 0 : -1;
}

/* The same for the clock, so that a print can last until a certain time is over. */
static time_t set_time; /* 0: the real one */

time_t time(time_t *result)
{
    struct timespec now;
    time_t seconds = set_time;

    if (seconds == 0 && clock_gettime(CLOCK_REALTIME, &now) == 0)
        seconds = now.tv_sec;
    if (result != NULL)
        *result = seconds;
    return seconds;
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

/* What a label or a button says. */
static int says(int item, const char *wanted)
{
    char text[1000] = "";

    tt_text(item, text, sizeof text);
    return strcmp(text, wanted) == 0;
}

static int value_of(int item)
{
    int value = -1;

    CHECK(tt_value(item, &value) == 0);
    return value;
}

/* Of the print window. */
enum { CANCEL, SAVE };
static int button(int job, int which)
{
    int item = 0;

    for (int i = 0; (item = part(job, TTI_BUTTON, i)) != 0; i++)
        if (which == CANCEL ? says(item, "Cancel") : says(item, "Print") || says(item, "Save..."))
            return item;
    return 0;
}

/* The line at the bottom. */
static int line_of(int job)
{
    int count = 0;

    while (part(job, TTI_LABEL, count) != 0)
        count++;
    return part(job, TTI_LABEL, count - 1);
}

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

/* The preview has the program draw what is seen, until nothing is missing there. Returns how many
 * pages that were. */
static int draw_preview(int job)
{
    tt_event next;
    int count = 0;

    while (tt_wait(&next, 60) > 0)
        if (next.type == TT_EVENT_PAGE && next.item == job) {
            CHECK(tt_draw_text(job, 0, 0, "Preview", -1) == 0 && tt_page_done(job) == 0);
            count++;
        }
    return count;
}

/* A print for which the number of pages is said already. */
static int start(int in, int count)
{
    int job = tt_print(in, "notes.txt", 0);

    CHECK(job > 0);
    CHECK(wait_for(TT_EVENT_PAPER).item == job);
    settle();
    CHECK(tt_set_pages(job, count, 0) == 0);
    CHECK(draw_preview(job) > 0);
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
    CHECK(draw_preview(job) == 1 && is_drawn_completely());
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

/* The page that the preview wants next. It is empty. */
static int seen_page(int job)
{
    int page = wait_for(TT_EVENT_PAGE).value;

    CHECK(tt_page_done(job) == 0);
    settle();
    return page;
}

/* The arrows turn the sheets over, and only the page that is seen is drawn. */
static void check_preview(int in)
{
    int job = start(in, 3);
    int back = part(job, TTI_BUTTON, 0), forward = part(job, TTI_BUTTON, 1);
    int place = part(job, TTI_LABEL, 2);
    tt_event next;

    CHECK(says(back, "<") && says(forward, ">") && says(place, "Side 1 of 3"));
    CHECK((state(back) & TTI_DISABLED) && !(state(forward) & TTI_DISABLED));
    press(forward);
    CHECK(seen_page(job) == 2 && says(place, "Side 2 of 3") && !(state(back) & TTI_DISABLED));
    press(forward);
    CHECK(seen_page(job) == 3 && says(place, "Side 3 of 3") && (state(forward) & TTI_DISABLED));
    press(back);
    CHECK(seen_page(job) == 2);
    /* Quicker than the program: the page on the way is finished, and then the right one comes. */
    press(back);
    CHECK(wait_for(TT_EVENT_PAGE).value == 1);
    press(forward);
    CHECK(tt_page_done(job) == 0 && seen_page(job) == 2);
    CHECK(tt_wait(&next, 0) == 0 && is_drawn_completely());
    /* The third page is gone, and the second one can look different now. */
    press(forward);
    CHECK(seen_page(job) == 3);
    CHECK(tt_set_pages(job, 2, 0) == 0);
    CHECK(seen_page(job) == 2 && says(place, "Side 2 of 2"));
    CHECK(tt_set_pages(job, 0, 0) == 0);
    settle();
    CHECK(says(place, "No page"));
    press(button(job, CANCEL));
    CHECK(wait_for(TT_EVENT_PRINTED).value == 0);
    settle();
}

/* Nobody knows how many there are, until one is wanted that does not exist. */
static void check_unknown_preview(void)
{
    int job = start(window, -1);
    int forward = part(job, TTI_BUTTON, 1), place = part(job, TTI_LABEL, 2);

    CHECK(says(place, "Side 1"));
    press(forward);
    CHECK(seen_page(job) == 2 && says(place, "Side 2"));
    press(forward);
    CHECK(wait_for(TT_EVENT_PAGE).value == 3);
    CHECK(tt_set_pages(job, 2, 0) == 0 && tt_page_done(job) == 0);
    CHECK(seen_page(job) == 2 && says(place, "Side 2 of 2") && (state(forward) & TTI_DISABLED));
    press(button(job, CANCEL));
    CHECK(wait_for(TT_EVENT_PRINTED).value == 0);
    settle();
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
        press(part(question_of(question), TTI_BUTTON, 0));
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
    press(part(question_of(question_of(job)), TTI_BUTTON, 0)); /* "Replace" */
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
    press(part(question_of(question_of(job)), TTI_BUTTON, 0));
    CHECK(wait_for(TT_EVENT_PAGE).value == 1 && tt_page_done(job) == 0);
    CHECK(wait_for(TT_EVENT_PRINTED).value == 1);
    settle();
    CHECK(is_only("old.pdf") && strncmp(file_text(in_root("old.pdf")), "%PDF", 4) == 0);
    unlink(in_root("old.pdf"));
}

/* The new file is for those who could read the old one, and for nobody else, at any time. */
static void check_access(void)
{
    static const struct {
        mode_t old, with_group, without;
    } modes[] = {{0640, 0640, 0600}, {0666, 0666, 0606}, {0604, 0604, 0600}, {0600, 0600, 0600}};
    struct stat old, new;

    for (size_t i = 0; i < 2 * sizeof modes / sizeof *modes; i++) {
        mode_t wanted = i % 2 ? modes[i / 2].without : modes[i / 2].with_group;
        int fd = open(in_root("old.pdf"), O_WRONLY | O_CREAT, 0600);
        CHECK(fd >= 0 && close(fd) == 0 && chmod(in_root("old.pdf"), modes[i / 2].old) == 0);
        CHECK(stat(in_root("old.pdf"), &old) == 0);
        may_give_group = i % 2 == 0;
        group_given = (gid_t)-1;
        CHECK(print_into(in_root("old.pdf")) == 1 && stat(in_root("old.pdf"), &new) == 0);
        CHECK(group_given == old.st_gid && (new.st_mode & 0777) == wanted);
        CHECK((before_group.st_mode & 077) == 0 && before_group.st_size == 0);
        unlink(in_root("old.pdf"));
    }
    may_give_group = 1;
}

/* What is set for one page is not there on the next, and that is the bundled font again, also if
 * the first one that the program asked for was another. */
static void check_first_font(void)
{
    int job = start(window, 2);

    choose_file(job, in_root("fonts.pdf"));
    CHECK(wait_for(TT_EVENT_PAGE).value == 1);
    if (tt_draw_font(job, "sans", 20) != 0)
        fprintf(stderr, "No other font here: this part is left out\n");
    CHECK(tt_draw_text(job, 0, 0, "one", -1) == 0 && tt_page_done(job) == 0);
    CHECK(wait_for(TT_EVENT_PAGE).value == 2 && tt_draw_width(job, "iiii", -1) == 32);
    CHECK(tt_draw_fitting(job, "iiii", -1, 16) == 2);
    CHECK(tt_draw_text(job, 0, 0, "two", -1) == 0 && tt_page_done(job) == 0);
    CHECK(wait_for(TT_EVENT_PRINTED).value == 1);
    settle();
    unlink(in_root("fonts.pdf"));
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
    set_disk(1, 0);
    CHECK(print_into(in_root("old.pdf")) == TT_ERROR_SYSTEM);
    set_disk(0, 0);
    CHECK(is_only("old.pdf") && strcmp(file_text(in_root("old.pdf")), "old") == 0);
    /* A link stays one, and the file behind it is new. */
    CHECK(symlink("old.pdf", in_root("link.pdf")) == 0);
    CHECK(print_into(in_root("link.pdf")) == 1);
    CHECK(lstat(in_root("link.pdf"), &about) == 0 && S_ISLNK(about.st_mode));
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

/* The program has as many files open as it may. That is a fault with a reason, not a want of
 * memory. */
static void check_too_many_files(void)
{
    static int taken[5000];
    int job = start(window, 1);
    struct rlimit before = {0}, now;
    int count = 0;
    int next_file;

    choose_file(job, in_root("many.pdf"));
    CHECK(wait_for(TT_EVENT_PAGE).value == 1);
    next_file = dup(0);
    CHECK(next_file > 0 && close(next_file) == 0 && getrlimit(RLIMIT_NOFILE, &before) == 0);
    now = before;
    now.rlim_cur = (rlim_t)next_file;
    CHECK(setrlimit(RLIMIT_NOFILE, &now) == 0);
    /* The Hurd only looks at the limit when its table is full. */
    while (count < 5000 && (taken[count] = dup(0)) >= 0)
        count++;
    CHECK(count < 5000);
    CHECK(tt_page_done(job) == 0);
    CHECK(wait_for(TT_EVENT_PRINTED).value == TT_ERROR_SYSTEM);
    while (count > 0)
        close(taken[--count]);
    CHECK(setrlimit(RLIMIT_NOFILE, &before) == 0 && is_only(""));
    settle();
}

#ifdef RLIMIT_NPROC
static void *do_nothing(void *unused) { return unused; }

/* The same if there can be no more threads. Not every system counts them, and not for root. */
static void check_too_many_threads(void)
{
    int job = start(window, 1);
    struct rlimit before = {0}, now;
    pthread_t thread;

    choose_file(job, in_root("many.pdf"));
    CHECK(wait_for(TT_EVENT_PAGE).value == 1);
    CHECK(getrlimit(RLIMIT_NPROC, &before) == 0);
    now = before;
    now.rlim_cur = 1;
    CHECK(setrlimit(RLIMIT_NPROC, &now) == 0);
    if (pthread_create(&thread, NULL, do_nothing, NULL) == 0) {
        pthread_join(thread, NULL);
        fprintf(stderr, "Threads have no limit here: this part is left out\n");
        CHECK(tt_close(job) == 0);
    } else {
        CHECK(tt_page_done(job) == 0);
        CHECK(wait_for(TT_EVENT_PRINTED).value == TT_ERROR_SYSTEM);
    }
    CHECK(setrlimit(RLIMIT_NPROC, &before) == 0 && is_only(""));
    settle();
}
#else
static void check_too_many_threads(void) {}
#endif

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
        draw_preview(job);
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

/* The program ends while the file is written: nothing half stays behind. The disk goes on as soon
 * as nobody wants the file any more, or only when the program has given up waiting for it. */
static void check_quit(int is_stuck)
{
    int job = start(window, 1);

    choose_file(job, in_root("quit.pdf"));
    CHECK(wait_for(TT_EVENT_PAGE).value == 1);
    set_disk(0, 1);
    CHECK(tt_page_done(job) == 0);
    for (int i = 0; i < 100 && is_only(""); i++) /* until the thread writes */
        tt_wait(&event, 20);
    CHECK(!is_only(""));
    if (!is_stuck) {
        CHECK(tt_close(job) == 0);
        set_disk(0, 0);
    }
    tt_quit();
    CHECK(is_only(""));
    set_disk(0, 0);
    nanosleep(&(struct timespec){0, 300000000}, NULL); /* now the thread goes on */
    CHECK(is_only(""));
}

/* The same, but the disk is stuck when the new file has only just been made. */
static void check_quit_early(void)
{
    int fd = open(in_root("old.pdf"), O_WRONLY | O_CREAT, 0600);
    int job;

    CHECK(fd >= 0 && write(fd, "old", 3) == 3 && close(fd) == 0);
    job = start(window, 1);
    choose_file(job, in_root("old.pdf"));
    settle();
    press(part(question_of(question_of(job)), TTI_BUTTON, 0)); /* "Replace" */
    CHECK(wait_for(TT_EVENT_PAGE).value == 1);
    pthread_mutex_lock(&disk);
    is_owner_stuck = 1;
    pthread_mutex_unlock(&disk);
    CHECK(tt_page_done(job) == 0);
    for (int i = 0; i < 100 && is_only("old.pdf"); i++)
        tt_wait(&event, 20);
    CHECK(!is_only("old.pdf"));
    tt_quit();
    CHECK(is_only("old.pdf"));
    set_disk(0, 0);
    nanosleep(&(struct timespec){0, 300000000}, NULL);
    CHECK(is_only("old.pdf") && strcmp(file_text(in_root("old.pdf")), "old") == 0);
    unlink(in_root("old.pdf"));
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
            draw_preview(job); /* nobody can press a button that is not there yet */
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
            press(part(question_of(question_of(job)), TTI_BUTTON, 0));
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

/* ---- With printers ---- */

/* Until nothing comes for this time. The pages for the preview stay empty. */
static int count_papers(int milliseconds)
{
    int papers = 0;

    while (tt_wait(&event, milliseconds) > 0) {
        papers += event.type == TT_EVENT_PAPER;
        if (event.type == TT_EVENT_PAGE)
            CHECK(tt_page_done(event.item) == 0);
    }
    return papers;
}

/* The helper is a program of its own, so it takes a moment. Returns how often the paper has
 * changed meanwhile. */
static int wait_until_says(int item, const char *wanted)
{
    char text[1000] = "";
    int papers = 0;

    for (int patience = 400; patience > 0 && !says(item, wanted); patience--)
        papers += count_papers(50);
    papers += count_papers(0);
    if (!says(item, wanted)) {
        tt_text(item, text, sizeof text);
        fprintf(stderr, "\"%s\" and not \"%s\"\n", text, wanted);
    }
    CHECK(says(item, wanted));
    return papers;
}

enum { STATE = 1 }; /* a label */

/* The printer looks at the settings before the button can be pressed. */
static void wait_until_ready(int job)
{
    for (int patience = 400; patience > 0 && (state(button(job, SAVE)) & TTI_DISABLED); patience--)
        count_papers(50);
    CHECK(!(state(button(job, SAVE)) & TTI_DISABLED));
}

/* Opens the list, and chooses with this key. */
static void choose_printer(int job, int symbol)
{
    CHECK(tt_set_focus(part(job, TTI_DROPDOWN, 0)) == 0);
    key(job, ' ', 0);
    settle();
    key(job, symbol, 0);
    key(job, TT_KEY_ENTER, 0);
}

/* A print with 2 pages, when it is known what the usual printer can do. */
static int start_ready(const char *state)
{
    int job;

    tti_memory_forget(); /* this one begins as usual */
    job = tt_print(window, "notes.txt", 0);
    CHECK(wait_for(TT_EVENT_PAPER).item == job && tt_set_pages(job, 2, 0) == 0);
    CHECK(wait_until_says(part(job, TTI_LABEL, STATE), state) == 0);
    draw_preview(job);
    if (strncmp(state, "Ready", 5) == 0)
        wait_until_ready(job);
    return job;
}

static void draw_pages(int job, int count)
{
    for (int page = 1; page <= count; page++) {
        CHECK(wait_for(TT_EVENT_PAGE).value == page);
        draw(job, page);
        CHECK(tt_page_done(job) == 0);
    }
}

static void check_two_printers(void)
{
    static const char ready[] = "Ready. Nothing is waiting.";
    int job = start_ready(ready);
    int list = part(job, TTI_DROPDOWN, 0);
    int value;
    tt_paper_info paper;
    tt_event end;

    /* The usual one is taken, although the other one was found first. */
    CHECK(tt_count(list) == 3 && tt_value(list, &value) == 0 && value == 1);
    CHECK(says(button(job, SAVE), "Print") && !(state(button(job, SAVE)) & TTI_DISABLED));
    CHECK(says(line_of(job), "2 pages on 2 sheets of A4, now."));
    CHECK(is_drawn_completely());
    /* The keyboard is there from the beginning, although the button was disabled at first. */
    CHECK(tti_input_has_focus(tti_item_find(button(job, SAVE))));
    press(button(job, SAVE));
    draw_pages(job, 2);
    end = wait_for(TT_EVENT_PRINTED);
    CHECK(end.value == 1 && has_words(job, "The first, \xC4\x85"));
    CHECK(strstr(file_text(in_root("job.pdf")), "/Count 2") != NULL);
    CHECK(strcmp(file_text(in_root("job")), "media a4\nprinted\n") == 0);
    unlink(in_root("job.pdf"));
    unlink(in_root("job"));
    settle();

    /* The other one has another paper, and is gone when it should print. */
    job = start_ready(ready);
    choose_printer(job, TT_KEY_UP);
    CHECK(wait_until_says(part(job, TTI_LABEL, STATE),
                          "Stopped: media empty, toner low. 2 jobs are waiting.") == 1);
    CHECK(tt_paper(job, &paper) == 0 && paper.real_width == 215900 - 30000 - 10000 &&
          paper.real_height == 279400 - 15000 - 15000);
    CHECK(state(button(job, SAVE)) & TTI_DISABLED); /* the pages are not counted again yet */
    CHECK(tt_set_pages(job, 1, 0) == 0);
    CHECK(says(line_of(job), "1 page on 1 sheet of US Letter, now."));
    CHECK(draw_preview(job) == 1);
    wait_until_ready(job);
    press(button(job, SAVE));
    draw_pages(job, 1);
    end = wait_for(TT_EVENT_PRINTED);
    CHECK(end.value == TT_ERROR_SYSTEM &&
          has_words(job, "This printer does not exist any more"));
    CHECK(is_only("job"));
    unlink(in_root("job"));
    settle();

    /* A file, although there are printers. */
    job = start_ready(ready);
    choose_printer(job, TT_KEY_DOWN);
    draw_preview(job);
    CHECK(says(button(job, SAVE), "Save...") && says(part(job, TTI_LABEL, STATE), ""));
    choose_file(job, in_root("a.pdf"));
    draw_pages(job, 2);
    CHECK(wait_for(TT_EVENT_PRINTED).value == 1);
    settle();
    CHECK(is_only("a.pdf"));
    unlink(in_root("a.pdf"));
}

static int count_of(int wanted, int time)
{
    int64_t end = tti_clock_ms() + time;
    tt_event next;
    int count = 0;

    while (tti_clock_ms() < end)
        if (tt_wait(&next, 50) > 0 && next.type == wanted)
            count++;
    return count;
}

/* The user takes a file before it is known what the printer can do. That does not matter any
 * more then, and least of all if it cannot be reached. */
static void check_late_answer(const char *how)
{
    tt_paper_info before, now;
    int job;

    setenv("BAD_HELPER", how, 1);
    job = start_ready("Asking the printer...");
    choose_printer(job, TT_KEY_END);
    settle();
    CHECK(says(button(job, SAVE), "Save...") && tt_paper(job, &before) == 0);
    CHECK(count_of(TT_EVENT_PAPER, 1500) == 0);
    CHECK(tt_paper(job, &now) == 0 && memcmp(&now, &before, sizeof now) == 0);
    CHECK(says(button(job, SAVE), "Save...") && !(state(button(job, SAVE)) & TTI_DISABLED));
    tt_close(job);
    settle();

    job = start_ready("Asking the printer...");
    choose_printer(job, TT_KEY_END);
    settle();
    choose_file(job, in_root("a.pdf"));
    CHECK(wait_for(TT_EVENT_PAGE).value == 1);
    CHECK(count_of(TT_EVENT_PRINTED, 1500) == 0);
    draw(job, 1);
    CHECK(tt_page_done(job) == 0);
    CHECK(wait_for(TT_EVENT_PAGE).value == 2);
    draw(job, 2);
    CHECK(tt_page_done(job) == 0 && wait_for(TT_EVENT_PRINTED).value == 1);
    settle();
    unlink(in_root("a.pdf"));
}

/* The second half of a double click is on its way already when the first one begins the job. */
static void check_double_press(void)
{
    static const char ready[] = "Ready. Nothing is waiting.";
    int job;
    int windows = 0;

    setenv("BAD_HELPER", "two", 1);
    job = start_ready(ready);
    press(button(job, SAVE));
    press(button(job, SAVE));
    CHECK(count_of(TT_EVENT_PAGE, 300) == 1); /* begun once */
    draw(job, 1);
    CHECK(tt_page_done(job) == 0 && wait_for(TT_EVENT_PAGE).value == 2);
    draw(job, 2);
    CHECK(tt_page_done(job) == 0);
    CHECK(wait_for(TT_EVENT_PRINTED).value == 1);
    CHECK(strcmp(file_text(in_root("job")), "media a4\nprinted\n") == 0);
    unlink(in_root("job.pdf"));
    unlink(in_root("job"));
    settle();

    job = start_ready(ready);
    choose_printer(job, TT_KEY_END);
    settle();
    press(button(job, SAVE));
    press(button(job, SAVE));
    settle();
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        windows += tti_windows[i].kind != 0 && tti_windows[i].owner == place_of(job);
    CHECK(windows == 1);
    CHECK(tt_close(job) == 0);
    settle();
}

/* Another printer, chosen just before the window for the file opens: that comes too late, and the
 * list does not claim otherwise. */
static void check_late_choice(void)
{
    int job, list, value;

    setenv("BAD_HELPER", "two", 1);
    job = start_ready("Ready. Nothing is waiting.");
    list = part(job, TTI_DROPDOWN, 0);
    choose_printer(job, TT_KEY_END);
    settle();
    press(button(job, SAVE));
    CHECK(tt_set_focus(list) == 0); /* and all of this before anybody looks at the press */
    key(job, ' ', 0);
    key(job, TT_KEY_HOME, 0);
    key(job, TT_KEY_ENTER, 0);
    settle();
    CHECK(tt_value(list, &value) == 0 && value == tt_count(list) - 1);
    CHECK(says(button(job, SAVE), "Save..."));
    CHECK(tt_close(job) == 0);
    settle();
}

/* A printer that stops answering at the worst moment, and one that never begins to. */
static void check_no_answers(void)
{
    int job;

    setenv("BAD_HELPER", "busy", 1);
    job = start_ready("Ready. Nothing is waiting.");
    press(button(job, SAVE));
    draw_pages(job, 2);
    settle();
    CHECK(says(line_of(job), "Handing it over to the printer"));
    press(button(job, CANCEL));
    CHECK(wait_for(TT_EVENT_PRINTED).value == 0);
    unlink(in_root("job"));
    settle();

    /* No room for the pages: the printers are there, and the reason is not theirs. */
    setenv("TMPDIR", "/nowhere", 1);
    setenv("BAD_HELPER", "two", 1);
    job = start_ready("Ready. Nothing is waiting.");
    press(button(job, SAVE));
    CHECK(wait_for(TT_EVENT_PRINTED).value == TT_ERROR_SYSTEM);
    CHECK(has_words(job, strerror(ENOENT)));
    unsetenv("TMPDIR");
    settle();

    setenv("BAD_HELPER", "silent", 1);
    job = start_ready("Looking for printers...");
    CHECK(tt_count(part(job, TTI_DROPDOWN, 0)) == 1 && (state(button(job, SAVE)) & TTI_DISABLED));
    choose_printer(job, TT_KEY_HOME);
    settle();
    CHECK(says(button(job, SAVE), "Save...") && !(state(button(job, SAVE)) & TTI_DISABLED));
    press(button(job, CANCEL));
    CHECK(wait_for(TT_EVENT_PRINTED).value == 0);

    setenv("TT_PRINT_HELPER", "/nowhere/at/all", 1);
    job = start_ready("The program twotone-print is missing");
    CHECK(tt_count(part(job, TTI_DROPDOWN, 0)) == 1 && says(button(job, SAVE), "Save..."));
    CHECK(tt_close(job) == 0);
}

/* ---- The tabs ---- */

/* The first item of this kind after a label with this text. */
static int beside(int job, const char *label, int kind)
{
    int is_after = 0;

    for (int i = tti_item_find(job); i >= 0; i = tti_item_after(i)) {
        if (tti_items[i].kind == TTI_LABEL && says(tti_item_handle(i), label))
            is_after = 1;
        else if (is_after && tti_items[i].kind == kind)
            return tti_item_handle(i);
    }
    return 0;
}

static int check_box(int job, const char *text)
{
    for (int i = 0; part(job, TTI_CHECK, i) != 0; i++)
        if (says(part(job, TTI_CHECK, i), text))
            return part(job, TTI_CHECK, i);
    return 0;
}

/* The program has 2 pages whatever the paper is, and what it draws does not matter here. */
static void answer(int job)
{
    for (int quiet = 0; quiet < 3;) {
        quiet = tt_wait(&event, 50) > 0 ? 0 : quiet + 1;
        if (quiet == 0 && event.type == TT_EVENT_PAPER)
            CHECK(tt_set_pages(job, 2, 1) == 0);
        if (quiet == 0 && event.type == TT_EVENT_PAGE)
            CHECK(tt_page_done(job) == 0);
    }
}

/* Until the button can be pressed. The printer takes its time, and if it has another paper, the
 * pages are counted again. */
static void answer_until_ready(int job)
{
    for (int patience = 60; patience > 0 && (state(button(job, SAVE)) & TTI_DISABLED); patience--)
        answer(job);
    CHECK(!(state(button(job, SAVE)) & TTI_DISABLED));
}

/* To the item by keyboard alone: first to its tab, and then from one item to the next. Whoever
 * is there already goes round once, so that a field begins anew. */
static void go_to(int job, int tab, int item)
{
    int patience = 100;
    int away = tab - value_of(part(job, TTI_PAGES, 0));

    for (int i = 0; i < abs(away); i++)
        key(job, away > 0 ? TT_KEY_PAGE_DOWN : TT_KEY_PAGE_UP, TT_CTRL);
    settle();
    do
        key(job, TT_KEY_TAB, 0);
    while (tti_windows[place_of(job)].focus != tti_item_find(item) && patience-- > 0);
    CHECK(has_frame(item));
}

/* The user presses these keys there: v is down, > right, { left, ^ one more,
 * < backspace, ~ the first one, ! enter. */
static void use(int job, int tab, int item, const char *keys)
{
    go_to(job, tab, item);
    for (; *keys != '\0'; keys++)
        key(job, *keys == 'v'   ? TT_KEY_DOWN
                 : *keys == '>' ? TT_KEY_RIGHT
                 : *keys == '{' ? TT_KEY_LEFT
                 : *keys == '^' ? TT_KEY_UP
                 : *keys == '<' ? TT_KEY_BACKSPACE
                 : *keys == '~' ? TT_KEY_HOME
                 : *keys == '!' ? TT_KEY_ENTER
                                : *keys,
            *keys == '^' ? TT_CTRL : 0);
    answer(job);
}

static int is_line(int job, const char *wanted)
{
    char text[1000] = "";

    for (int patience = 60; patience > 0 && !says(line_of(job), wanted); patience--)
        answer(job);
    tt_text(line_of(job), text, sizeof text);
    if (strcmp(text, wanted) != 0)
        fprintf(stderr, "\"%s\" and not \"%s\"\n", text, wanted);
    return strcmp(text, wanted) == 0;
}

enum { GENERAL, PAPER, LAYOUT, JOB, PRINTER }; /* the tabs */

/* Draws the page that the preview wants: a red box in its upper left corner. Then: 0 if that is
 * in the upper left quarter of the picture, 1 if it is in the lower right one, or -1. */
static int corner_of_red(int job)
{
    const tti_image *image = tti_items[tti_item_find(part(job, TTI_PICTURE, 0))].image;
    int first = 0, last = 0;

    CHECK(wait_for(TT_EVENT_PAGE).value == 1);
    CHECK(tt_draw_colour(job, 0xFF0000) == 0);
    CHECK(tt_draw_box(job, 0, 0, 100, 100, TT_DRAW_FILLED) == 0 && tt_page_done(job) == 0);
    settle();
    for (int y = 0; y < image->height; y++)
        for (int x = 0; x < image->width; x++)
            if ((image->pixels[y * image->width + x] & 0xFFFFFF) == 0xFF0000) {
                first += x < image->width / 2 && y < image->height / 2;
                last += x >= image->width / 2 && y >= image->height / 2;
            }
    return first > 100 && last == 0 ? 0 : last > 100 && first == 0 ? 1 : -1;
}

/* The paper on its head, and back. */
static void check_turned_preview(void)
{
    int job = tt_print(window, "notes.txt", 0);

    wait_for(TT_EVENT_PAPER);
    CHECK(tt_set_pages(job, 1, 0) == 0);
    CHECK(corner_of_red(job) == 0);
    go_to(job, PAPER, check_box(job, "Upside down"));
    key(job, ' ', 0);
    CHECK(corner_of_red(job) == 1);
    key(job, ' ', 0);
    CHECK(corner_of_red(job) == 0);
    CHECK(tt_close(job) == 0);
    settle();
}

/* A print of 2 pages. The paper is told at once, and again if the printer has another one, however
 * long it takes to say so. */
static int start_again(const char *name)
{
    int job = tt_print(window, name, 0);

    answer_until_ready(job);
    return job;
}

/* The same, but what was chosen in the last one is forgotten. */
static int start_with_printer(const char *name)
{
    tti_memory_forget();
    return start_again(name);
}

/* On a printer that can do much. */
static int start_office(void)
{
    int job;

    setenv("BAD_HELPER", "office", 1);
    job = start_with_printer("notes.txt");
    CHECK(says(part(job, TTI_LABEL, STATE), "Ready. Nothing is waiting."));
    CHECK(is_line(job, "2 pages on 2 sheets of A4, now."));
    return job;
}

static void choose_by_keyboard(int job)
{
    use(job, GENERAL, beside(job, "Copies", TTI_NUMBER), "^^");
    CHECK(is_line(job, "2 pages on 2 sheets of A4, 3 times, now."));
    use(job, GENERAL, check_box(job, "Sort copies: 1 2 3, 1 2 3"), " ");
    use(job, GENERAL, check_box(job, "Last page first"), " ");
    use(job, PAPER, beside(job, "Tray", TTI_DROPDOWN), " v!");
    use(job, PAPER, beside(job, "Type", TTI_DROPDOWN), " v!");
    use(job, PAPER, beside(job, "Direction", TTI_OPTIONS), "> ");
    use(job, PAPER, beside(job, "Left", TTI_NUMBER), "^");
    use(job, LAYOUT, beside(job, "Both sides", TTI_OPTIONS), ">> ");
    CHECK(is_line(job, "2 pages on 1 sheet of A4, both sides, 3 times, now."));
    use(job, JOB, beside(job, "Print", TTI_OPTIONS), ">> ");
    CHECK(is_line(job, "2 pages on 1 sheet of A4, both sides, 3 times, at the weekend."));
    use(job, JOB, beside(job, "Priority", TTI_SLIDER), ">");
    use(job, JOB, beside(job, "Cover after", TTI_DROPDOWN), " vv!");
    use(job, JOB, beside(job, "Account", TTI_FIELD), "me");
    use(job, PRINTER, part(job, TTI_TABLE, 0), "vv");
    use(job, PRINTER, beside(job, "Darkness", TTI_DROPDOWN), " v!");
    CHECK(is_drawn_completely());
    answer_until_ready(job);
    key(job, TT_KEY_ENTER, 0);
}

static void click(int place, tti_rect rect)
{
    int x = rect.x + rect.width / 2;
    int y = rect.y + rect.height / 2;

    tti_pointer(place, TTI_MOVE, x, y, 0);
    tti_pointer(place, TTI_PRESS, x, y, 0);
    tti_pointer(place, TTI_RELEASE, x, y, 0);
}

static void click_tab(int job, int tab)
{
    int pages = tti_item_find(part(job, TTI_PAGES, 0));
    tti_rect rect = tti_items[pages].rect;
    int page = -1;

    for (int i = tti_items[pages].first; i >= 0 && tab-- >= 0; i = tti_items[i].next)
        page = i;
    for (int x = rect.x; x < rect.x + rect.width; x++) {
        int found;
        if (tti_tabs_at(pages, x, rect.y + 10, &found) != TTI_NO_TAB && found == page) {
            click(place_of(job), (tti_rect){x, rect.y, 20, 20});
            break;
        }
    }
    settle();
}

/* One of the options, a row of a list or of a table, or the end of a slider; or the item itself. */
static void click_on(int job, int item, int number)
{
    const tti_item *it = &tti_items[tti_item_find(item)];
    int place = place_of(job);

    CHECK(item != 0 && !(state(item) & TTI_DISABLED) && it->rect.height > 0);
    if (it->kind == TTI_OPTIONS) {
        click(place, tti_layout_option(it, number));
    } else if (it->kind == TTI_TABLE) {
        click(place, tti_rows_rect(it, number));
    } else if (it->kind == TTI_DROPDOWN) {
        click(place, it->rect);
        settle();
        CHECK(tti_menu_window() >= 0);
        click(tti_menu_window(), tti_layout_row(it, number));
    } else {
        click(place, it->rect);
    }
    answer(job);
}

/* How a number becomes one more: with its button, or with the wheel. */
static void more(int job, int item)
{
    const tti_item *it = &tti_items[tti_item_find(item)];
    tti_rect rect = it->rect;
    int before = value_of(item);

    if (it->is_plain) {
        click(place_of(job), rect);
        tti_wheel(place_of(job), rect.x + 5, rect.y + 5, -TTI_WHEEL_STEP, 0);
    } else {
        click(place_of(job), (tti_rect){rect.x + rect.width - 10, rect.y, 10, rect.height});
    }
    CHECK(value_of(item) > before);
    answer(job);
}

/* Only the name of the account has to be typed. */
static void choose_by_mouse(int job)
{
    int slider = beside(job, "Priority", TTI_SLIDER);
    tti_rect rect;

    click_tab(job, GENERAL);
    more(job, beside(job, "Copies", TTI_NUMBER));
    more(job, beside(job, "Copies", TTI_NUMBER));
    press(check_box(job, "Sort copies: 1 2 3, 1 2 3"));
    press(check_box(job, "Last page first"));
    click_tab(job, PAPER);
    click_on(job, beside(job, "Tray", TTI_DROPDOWN), 1);
    click_on(job, beside(job, "Type", TTI_DROPDOWN), 1);
    click_on(job, beside(job, "Direction", TTI_OPTIONS), 1);
    more(job, beside(job, "Left", TTI_NUMBER));
    click_tab(job, LAYOUT);
    click_on(job, beside(job, "Both sides", TTI_OPTIONS), 2);
    click_tab(job, JOB);
    click_on(job, beside(job, "Print", TTI_OPTIONS), 2);
    CHECK(is_line(job, "2 pages on 1 sheet of A4, both sides, 3 times, at the weekend."));
    /* The handle, one pixel after the other, until it is one more. */
    rect = tti_items[tti_item_find(slider)].rect;
    rect = tti_slider_handle(rect, (tti_measure){1, 100, 50});
    tti_pointer(place_of(job), TTI_PRESS, rect.x + 5, rect.y + 5, 0);
    for (int x = rect.x + 5; value_of(slider) == 50 && x < rect.x + 100; x++)
        tti_pointer(place_of(job), TTI_MOVE, x, rect.y + 5, 0);
    tti_pointer(place_of(job), TTI_RELEASE, rect.x + 5, rect.y + 5, 0);
    CHECK(value_of(slider) > 50);
    click_on(job, beside(job, "Cover after", TTI_DROPDOWN), 2);
    click_on(job, beside(job, "Account", TTI_FIELD), 0);
    key(job, 'm', 0);
    key(job, 'e', 0);
    click_tab(job, PRINTER);
    click_on(job, part(job, TTI_TABLE, 0), 2);
    click_on(job, beside(job, "Darkness", TTI_DROPDOWN), 4);
    CHECK(is_drawn_completely());
    answer_until_ready(job);
    press(button(job, SAVE));
}

/* Everything that was chosen arrives, and nothing else. */
static void check_tabs(void (*choose)(int job))
{
    int job = start_office();
    const char *pdf;

    choose(job);
    CHECK(wait_for(TT_EVENT_PAGE).value == 1); /* the last sheet first, and there is only one */
    draw(job, 1);
    CHECK(tt_page_done(job) == 0 && wait_for(TT_EVENT_PAGE).value == 2);
    draw(job, 2);
    CHECK(tt_page_done(job) == 0 && wait_for(TT_EVENT_PRINTED).value == 1);
    /* It lies across, so turned like a calendar means along the long edge. */
    CHECK(strcmp(file_text(in_root("job")),
                 "media a4\n"
                 "sides two-sided-long-edge\n"
                 "copies 3\n"
                 "darkness 5\n"
                 "job-account-id me\n"
                 "job-hold-until weekend\n"
                 "job-priority 51\n"
                 "job-sheets none,secret\n"
                 "media-source tray-1\n"
                 "media-type labels\n"
                 "multiple-document-handling separate-documents-uncollated-copies\n"
                 "printed\n") == 0);
    /* The paper stands, and what is on it lies. */
    pdf = file_text(in_root("job.pdf"));
    CHECK(strstr(pdf, "/MediaBox [0 0 595.276 841.89 ]") != NULL);
    CHECK(strstr(pdf, "0 1 -1 0 595.276 0 cm") != NULL);
    unlink(in_root("job.pdf"));
    unlink(in_root("job"));
    settle();
}

/* Which tab the item is in, or -1. */
static int tab_of(int job, int item)
{
    int pages = tti_item_find(part(job, TTI_PAGES, 0));
    int inside = tti_item_find(item);
    int tab = 0;

    while (inside >= 0 && tti_items[inside].parent != pages)
        inside = tti_items[inside].parent;
    for (int i = tti_items[pages].first; inside >= 0 && i != inside; i = tti_items[i].next)
        tab++;
    return inside < 0 ? -1 : tab;
}

/* Everything that can be used in any of the tabs is reached with the keyboard, and seen, so that
 * the pointer finds it, too. */
static void check_reach(void)
{
    static const int kinds[] = {TTI_CHECK, TTI_OPTIONS, TTI_DROPDOWN, TTI_FIELD,
                                TTI_NUMBER, TTI_SLIDER, TTI_TABLE};
    int job = start_office();
    int count = 0;

    for (size_t kind = 0; kind < sizeof kinds / sizeof *kinds; kind++)
        for (int i = 0, item; (item = part(job, kinds[kind], i)) != 0; i++) {
            const tti_item *it = &tti_items[tti_item_find(item)];
            int tab = tab_of(job, item);
            if (tab < 0 || (state(item) & TTI_DISABLED))
                continue;
            go_to(job, tab, item);
            settle();
            CHECK(tti_rect_contains(it->view, it->rect.x, it->rect.y));
            CHECK(tti_rect_contains(it->view, it->rect.x + it->rect.width - 1,
                                    it->rect.y + it->rect.height - 1));
            count++;
        }
    CHECK(count > 25);
    CHECK(tt_close(job) == 0);
    settle();
}

/* The line at the bottom says why nothing can be printed, and the button waits. */
static void check_what_is_wrong(void)
{
    int job = start_office();
    int go = button(job, SAVE);
    int these = beside(job, "Pages", TTI_FIELD), at = beside(job, "Print", TTI_FIELD);
    int turn = beside(job, "Both sides", TTI_OPTIONS);

    use(job, GENERAL, these, "5-2");
    CHECK((state(go) & TTI_DISABLED) && !says(line_of(job), "2 pages on 2 sheets of A4, now."));
    use(job, GENERAL, these, "<<<9");
    CHECK(is_line(job, "None of these pages exists.") && (state(go) & TTI_DISABLED));
    use(job, GENERAL, these, "<2");
    CHECK(is_line(job, "1 page on 1 sheet of A4, now."));
    answer_until_ready(job);

    use(job, JOB, at, "2");
    CHECK(is_line(job, "The time to print is no time, such as 22:30.") &&
          (state(go) & TTI_DISABLED));
    use(job, JOB, at, "22:30");
    CHECK(is_line(job, "1 page on 1 sheet of A4, at 22:30."));
    answer_until_ready(job);

    /* Both are said, and none of them is changed by itself. */
    use(job, PRINTER, part(job, TTI_TABLE, 0), "v");
    use(job, PRINTER, beside(job, "Finishings", TTI_DROPDOWN), " v!");
    CHECK(is_line(job, "1 page on 1 sheet of A4, at 22:30."));
    use(job, LAYOUT, turn, "> ");
    CHECK(is_line(job, "Both sides and Finishings exclude each other. Change one of them."));
    CHECK(state(go) & TTI_DISABLED);
    use(job, LAYOUT, turn, "{ ");
    CHECK(is_line(job, "1 page on 1 sheet of A4, at 22:30."));
    answer_until_ready(job);

    /* A file has no use for the tabs of the printer, and for what it can do. */
    use(job, JOB, at, "x");
    choose_printer(job, TT_KEY_END);
    answer(job);
    CHECK(is_line(job, "1 page of A4.") && says(go, "Save...") && !(state(go) & TTI_DISABLED));
    CHECK(tt_value(part(job, TTI_PAGES, 0), &(int){0}) == 0);
    CHECK((state(beside(job, "Copies", TTI_NUMBER)) & TTI_DISABLED) &&
          (state(beside(job, "Tray", TTI_DROPDOWN)) & TTI_DISABLED) &&
          (state(turn) & TTI_DISABLED));
    CHECK(tt_close(job) == 0);
    settle();
}

/* "Print" pressed at once after a change, while the printer still looks at it: nothing is lost,
 * and what was just changed counts. */
static void check_quick_press(void)
{
    int job = start_office();
    int copies = beside(job, "Copies", TTI_NUMBER);

    use(job, GENERAL, check_box(job, "Last page first"), " ");
    answer_until_ready(job);
    CHECK(tt_set_focus(copies) == 0);
    key(job, TT_KEY_UP, TT_CTRL);
    press(button(job, SAVE));
    CHECK(wait_for(TT_EVENT_PAGE).value == 2); /* the last one first */
    draw(job, 2);
    CHECK(tt_page_done(job) == 0 && wait_for(TT_EVENT_PAGE).value == 1);
    draw(job, 1);
    CHECK(tt_page_done(job) == 0 && wait_for(TT_EVENT_PRINTED).value == 1);
    CHECK(strstr(file_text(in_root("job")), "copies 2\n") != NULL);
    unlink(in_root("job.pdf"));
    unlink(in_root("job"));
    settle();

    /* But not if it turns out to be impossible, not even when it is put right later. */
    job = start_office();
    use(job, PRINTER, part(job, TTI_TABLE, 0), "v");
    use(job, PRINTER, beside(job, "Finishings", TTI_DROPDOWN), " v!");
    answer_until_ready(job);
    CHECK(tt_set_value(part(job, TTI_PAGES, 0), LAYOUT) == 0);
    settle();
    CHECK(tt_set_focus(beside(job, "Both sides", TTI_OPTIONS)) == 0);
    key(job, TT_KEY_RIGHT, 0);
    key(job, ' ', 0);
    press(button(job, SAVE));
    CHECK(is_line(job, "Both sides and Finishings exclude each other. Change one of them."));
    use(job, LAYOUT, beside(job, "Both sides", TTI_OPTIONS), "{ ");
    answer_until_ready(job);
    CHECK(count_of(TT_EVENT_PAGE, 300) == 0);
    CHECK(tt_close(job) == 0);
    settle();
}

/* At this time of a day in the user's own place. */
static time_t day_at(int hours, int minutes, int seconds)
{
    struct tm day = {.tm_year = 126, .tm_mon = 5, .tm_mday = 15, .tm_isdst = -1};

    day.tm_hour = hours;
    day.tm_min = minutes;
    day.tm_sec = seconds;
    return mktime(&day);
}

/* "At 22:30", pressed at one time, and the pages are there at another one. What CUPS is told. */
static const char *held_until(time_t pressed, time_t made)
{
    static char until[20];
    int job = start_office();
    const char *line;

    use(job, GENERAL, beside(job, "Pages", TTI_FIELD), "1");
    use(job, JOB, beside(job, "Print", TTI_FIELD), "22:30");
    answer_until_ready(job);
    set_time = pressed;
    press(button(job, SAVE));
    CHECK(wait_for(TT_EVENT_PAGE).value == 1);
    set_time = made;
    draw(job, 1);
    CHECK(tt_page_done(job) == 0 && wait_for(TT_EVENT_PRINTED).value == 1);
    set_time = 0;
    line = strstr(file_text(in_root("job")), "job-hold-until ");
    CHECK(line != NULL && sscanf(line, "job-hold-until %19s", until) == 1);
    unlink(in_root("job.pdf"));
    unlink(in_root("job"));
    settle();
    return until;
}

/* What counts is when "Print" was pressed: the next 22:30 after that. If it is over when the pages
 * are there, the job must not wait until tomorrow. */
static void check_time(void)
{
    time_t then = day_at(22, 30, 0);
    char utc[20];

    strftime(utc, sizeof utc, "%H:%M", gmtime(&then));
    CHECK(strcmp(held_until(day_at(12, 0, 0), day_at(12, 0, 5)), utc) == 0);
    CHECK(strcmp(held_until(day_at(22, 29, 58), day_at(22, 30, 3)), "no-hold") == 0);
    CHECK(strcmp(held_until(day_at(22, 30, 3), day_at(22, 30, 8)), utc) == 0); /* tomorrow */
}

/* The user chooses another printer and presses "Print" before we have seen the first of it. What
 * that printer can do is not known then, and the button is not for it. The preview may ask for its
 * page meanwhile, but nothing is printed, also when all is known: another printer can be chosen. */
static void check_early_press(void)
{
    int job;

    setenv("BAD_HELPER", "two", 1);
    job = start_ready("Ready. Nothing is waiting.");
    choose_printer(job, TT_KEY_UP);
    press(button(job, SAVE));
    answer(job);
    answer_until_ready(job);
    CHECK(says(part(job, TTI_LABEL, STATE),
               "Stopped: media empty, toner low. 2 jobs are waiting."));
    CHECK(!(state(part(job, TTI_DROPDOWN, 0)) & TTI_DISABLED));
    CHECK(tt_close(job) == 0);
    settle();
}

/* A printer that never says whether the settings go together: the window says what it waits for.
 * It prints on one side only, and does not offer more. */
static void check_slow_printer(void)
{
    int job;

    setenv("BAD_HELPER", "slow", 1);
    job = start_with_printer("notes.txt");
    CHECK(is_line(job, "2 pages on 2 sheets of A4, now."));
    CHECK(state(beside(job, "Both sides", TTI_OPTIONS)) & TTI_DISABLED);
    press(button(job, SAVE));
    CHECK(is_line(job, "Asking the printer...") && count_of(TT_EVENT_PAGE, 300) == 0);
    use(job, GENERAL, beside(job, "Pages", TTI_FIELD), "1");
    CHECK(is_line(job, "1 page on 1 sheet of A4, now."));
    CHECK(tt_close(job) == 0);
    settle();
}

/* A paper of a millimetre, on its head: nothing is drawn beside it. */
static void check_tiny_paper(void)
{
    int job;

    setenv("BAD_HELPER", "label", 1);
    job = start_with_printer("notes.txt");
    CHECK(is_line(job, "2 pages on 2 sheets of Dot, now."));
    use(job, PAPER, check_box(job, "Upside down"), " ");
    use(job, LAYOUT, beside(job, "Pages a sheet", TTI_OPTIONS), "> ");
    CHECK(is_line(job, "2 pages on 1 sheet of Dot, now."));
    CHECK(tt_close(job) == 0);
    settle();
}

/* A box on a tab, switched after "Print" or "Save..." was pressed: too late, and it does not claim
 * otherwise. */
static void check_late_box(int is_file)
{
    int job, box, value;

    setenv("BAD_HELPER", "two", 1);
    job = start_ready("Ready. Nothing is waiting.");
    if (is_file)
        choose_printer(job, TT_KEY_END);
    settle();
    box = check_box(job, "Last page first");
    press(button(job, SAVE));
    CHECK(tt_set_focus(box) == 0); /* before anybody looks at the press */
    key(job, ' ', 0);
    CHECK(tt_value(box, &value) == 0 && value == 1);
    if (!is_file)
        CHECK(wait_for(TT_EVENT_PAGE).value == 1);
    settle();
    CHECK(tt_value(box, &value) == 0 && value == 0);
    if (!is_file)
        CHECK((state(box) & TTI_DISABLED) != 0);
    CHECK(tt_close(job) == 0);
    settle();
}

/* A file that lies across is as wide as it looks. */
static void check_wide_file(void)
{
    int job = start_office();

    use(job, PAPER, beside(job, "Direction", TTI_OPTIONS), "> ");
    choose_printer(job, TT_KEY_END);
    answer(job);
    choose_file(job, in_root("wide.pdf"));
    draw_pages(job, 2);
    CHECK(wait_for(TT_EVENT_PRINTED).value == 1);
    CHECK(strstr(file_text(in_root("wide.pdf")), "/MediaBox [0 0 841.89 595.276 ]") != NULL);
    unlink(in_root("wide.pdf"));
    settle();
}

/* Opens this list and takes the first one that begins like that. */
static void take(int job, int tab, int list, const char *wanted)
{
    char keys[100] = " ~";
    char text[200] = "";
    int count = tt_count(list);

    for (int i = 0; i < count && i < 90; i++) {
        tt_cell(list, i, 0, text, sizeof text);
        if (strncmp(text, wanted, strlen(wanted)) == 0) {
            use(job, tab, list, strcat(keys, "!"));
            return;
        }
        strcat(keys, "v");
    }
    fprintf(stderr, "There is no \"%s\"\n", wanted);
    CHECK(!"it is in the list");
}

static void take_printer(int job, const char *name)
{
    take(job, GENERAL, part(job, TTI_DROPDOWN, 0), name);
}

/* What the user chooses, one after the other. What a file does not have is left out for one. */
static void choose_things(int job, const char *how, int is_file)
{
    for (; *how != '\0'; how++) {
        if (*how == 'A')
            take(job, PAPER, beside(job, "Paper", TTI_DROPDOWN), "A4");
        if (*how == 'O') {
            take(job, PAPER, beside(job, "Paper", TTI_DROPDOWN), "Own size");
            use(job, PAPER, beside(job, "Own size, mm", TTI_NUMBER), "123");
            use(job, PAPER, beside(job, "x", TTI_NUMBER), "234");
            use(job, PAPER, beside(job, "Paper", TTI_DROPDOWN), ""); /* now that counts, too */
        }
        if (*how == '-')
            use(job, PAPER, beside(job, "Direction", TTI_OPTIONS), "> ");
        if (*how == '2')
            use(job, LAYOUT, beside(job, "Pages a sheet", TTI_OPTIONS), "> ");
        if (is_file)
            continue;
        if (*how == 'B' || *how == 'C')
            use(job, LAYOUT, beside(job, "Both sides", TTI_OPTIONS), *how == 'B' ? "> " : ">> ");
        if (*how == 'T') {
            take(job, PAPER, beside(job, "Tray", TTI_DROPDOWN), "Manual");
            take(job, PAPER, beside(job, "Type", TTI_DROPDOWN), "Labels");
            use(job, GENERAL, beside(job, "Copies", TTI_NUMBER), "^");
        }
    }
}

/* Once on the printer and once into a file, for check_printed.py. */
static void print_twice(const char *how, const char *printer, const char *name)
{
    char path[1000];
    int job;

    for (int is_file = 0; is_file < 2; is_file++) {
        job = start_with_printer(name);
        take_printer(job, is_file ? "Save as PDF" : printer);
        if (!is_file)
            answer_until_ready(job);
        choose_things(job, how, is_file);
        if (is_file) {
            snprintf(path, sizeof path, "%s/%s.pdf", getenv("CUPS_ROOT"), name);
            choose_file(job, path);
        } else {
            answer_until_ready(job);
            press(button(job, SAVE));
        }
        draw_pages(job, 2);
        CHECK(wait_for(TT_EVENT_PRINTED).value == 1);
        settle();
    }
}

/* In with-cups.sh: all of it, up to the printer. */
static void check_cups(void)
{
    char path[1000];
    int job = tt_print(window, "notes.txt", 0);
    const char *settings;
    int legal = getenv("OWN_SIZE") != NULL;

    wait_until_says(part(job, TTI_LABEL, STATE), "Ready. Nothing is waiting.");
    CHECK(tt_set_pages(job, 2, 0) == 0);
    CHECK(tt_count(part(job, TTI_DROPDOWN, 0)) == (getenv("OWN_SIZE") == NULL ? 2 : 3));
    CHECK(draw_preview(job) == 1);
    wait_until_ready(job);
    /* What check_printed.py has set for the whole server is shown, and is what is printed. */
    CHECK(is_line(job, legal ? "2 pages on 2 sheets of US Legal, now."
                             : "2 pages on 2 sheets of US Letter, now."));
    press(button(job, SAVE));
    draw_pages(job, 2);
    CHECK(wait_for(TT_EVENT_PRINTED).value == 1);
    CHECK(has_words(job, "test"));
    snprintf(path, sizeof path, "%s/jobs/1.options", getenv("CUPS_ROOT"));
    for (int patience = 200; patience > 0 && *file_text(path) == '\0'; patience--)
        nanosleep(&(struct timespec){0, 50000000}, NULL);
    settings = file_text(path);
    CHECK(strstr(settings, legal ? "PageSize=Legal" : "PageSize=Letter") != NULL);
    CHECK(strstr(settings, "number-up=1") != NULL);

    /* A4, standing or - lying, as a Book or a Calendar, 2 pages on each side, Tray and type */
    print_twice("AB", "test", "book");
    print_twice("AC", "test", "calendar");
    print_twice("A-B", "test", "lying-book");
    print_twice("A-C", "test", "lying-calendar");
    print_twice("A2T", "test", "two");
    if (getenv("OWN_SIZE") != NULL) {
        print_twice("O", "own", "own");
        print_twice("O-", "own", "lying-own");
    }
}

/* On 640 x 480, with the title of a window manager, the preview goes and all the rest stays. */
static void check_small_screen(void)
{
    enum { WIDTH = 640, HEIGHT = 455 };
    int job = start_office();
    const tti_window *w = &tti_windows[tti_window_find(job)];
    const tti_rect *line = &tti_items[tti_item_find(line_of(job))].rect;
    int preview = tti_item_find(part(job, TTI_PICTURE, 0));
    int wide = w->width;
    int high = w->height;

    CHECK(!w->is_narrow && tti_items[preview].view.width > 0);
    resize_to(job, WIDTH, HEIGHT);
    CHECK(w->is_narrow && tti_items[preview].view.width == 0);
    for (int tab = GENERAL; tab <= PRINTER; tab++) {
        CHECK(tt_set_value(part(job, TTI_PAGES, 0), tab) == 0);
        settle();
        CHECK(w->least_width <= WIDTH && w->least_height <= HEIGHT);
        for (int i = tti_item_find(job); i >= 0; i = tti_item_after(i)) {
            tti_rect rect = tti_items[i].rect;
            CHECK(tti_items[i].view.width == 0 || rect.x + rect.width <= WIDTH);
        }
        CHECK(line->y + line->height <= HEIGHT);
    }
    CHECK(tt_set_value(part(job, TTI_PAGES, 0), GENERAL) == 0);
    resize_to(job, wide, high);
    CHECK(!w->is_narrow && tti_items[preview].view.width > 0);
    press(button(job, CANCEL));
    wait_for(TT_EVENT_PRINTED);
}

/* ---- What is remembered ---- */

static const char TO_REMEMBER[] = "Remember all this for this printer";

static void finish(int job)
{
    answer_until_ready(job);
    press(button(job, SAVE));
    draw_pages(job, 2);
    CHECK(wait_for(TT_EVENT_PRINTED).value == 1);
    unlink(in_root("job.pdf"));
    unlink(in_root("job"));
    settle();
}

static void give_up(int job)
{
    press(button(job, CANCEL));
    CHECK(wait_for(TT_EVENT_PRINTED).value == 0);
    settle();
}

/* The next print, here or in another program, begins with this line. */
static void check_next(int is_other_program, const char *line)
{
    int job;

    if (is_other_program)
        tti_memory_forget();
    job = start_again("other.txt");
    CHECK(is_line(job, line));
    CHECK(check_box(job, TO_REMEMBER) != 0 && value_of(check_box(job, TO_REMEMBER)) == 0);
    give_up(job);
}

static void add_copy(int job)
{
    use(job, GENERAL, beside(job, "Copies", TTI_NUMBER), "^");
}

static const char *remembered_in(const char *name)
{
    static char path[100];

    snprintf(path, sizeof path, "%s/twotone/print/%s", settings, name);
    return path;
}

static void forget_files(void)
{
    unlink(remembered_in("file"));
    unlink(remembered_in("printer-first"));
}

static void write_remembered(const char *name, const char *text)
{
    FILE *file = fopen(remembered_in(name), "w");

    CHECK(file != NULL && fputs(text, file) >= 0 && fclose(file) == 0);
}

static void check_remembering(void)
{
    static const char once[] = "2 pages on 2 sheets of A4, now.";
    static const char twice[] = "2 pages on 2 sheets of A4, 2 times, now.";
    static const char thrice[] = "2 pages on 2 sheets of A4, 3 times, now.";
    int job = start_office();

    /* Cancelled, also with the box and when the first pages are there: nothing has changed. */
    add_copy(job);
    press(check_box(job, TO_REMEMBER));
    give_up(job);
    check_next(0, once);
    job = start_again("notes.txt");
    add_copy(job);
    press(check_box(job, TO_REMEMBER));
    answer_until_ready(job);
    press(button(job, SAVE));
    CHECK(wait_for(TT_EVENT_PAGE).value == 1 && tt_page_done(job) == 0);
    CHECK(wait_for(TT_EVENT_PAGE).value == 2);
    give_up(job);
    unlink(in_root("job"));
    check_next(0, once);

    /* Without the box only this program knows it. */
    job = start_again("notes.txt");
    add_copy(job);
    finish(job);
    check_next(0, twice);
    check_next(1, once);

    /* With it, all of them do; by keyboard alone. */
    job = start_again("notes.txt");
    add_copy(job);
    use(job, GENERAL, check_box(job, TO_REMEMBER), " ");
    CHECK(value_of(check_box(job, TO_REMEMBER)) == 1);
    finish(job);
    check_next(0, twice);
    check_next(1, twice);

    /* Something else for once: the other programs keep what they have. */
    job = start_again("notes.txt");
    CHECK(value_of(beside(job, "Copies", TTI_NUMBER)) == 2);
    add_copy(job);
    finish(job);
    check_next(0, thrice);
    check_next(1, twice);

    /* Which pages is a matter of the document. */
    job = start_again("notes.txt");
    CHECK(tt_set_value(part(job, TTI_PAGES, 0), GENERAL) == 0);
    use(job, GENERAL, beside(job, "Of these", TTI_DROPDOWN), " v!");
    CHECK(is_line(job, "1 page on 1 sheet of A4, 2 times, now."));
    use(job, GENERAL, check_box(job, TO_REMEMBER), " ");
    answer_until_ready(job);
    press(button(job, SAVE));
    draw_pages(job, 1);
    CHECK(wait_for(TT_EVENT_PRINTED).value == 1);
    unlink(in_root("job.pdf"));
    unlink(in_root("job"));
    settle();
    check_next(1, twice);
    forget_files();
}

/* Each printer has its own, and so have the files. What was changed just now goes along. */
static void check_remembering_each(void)
{
    char *old = tti_text_copy(getenv("BAD_HELPER"));
    int job;

    setenv("BAD_HELPER", "two", 1);
    job = start_with_printer("notes.txt");
    take_printer(job, "Save as PDF");
    CHECK(check_box(job, "Remember all this for PDF files") != 0);
    use(job, LAYOUT, beside(job, "Pages a sheet", TTI_OPTIONS), "> ");
    press(check_box(job, "Remember all this for PDF files"));
    CHECK(is_line(job, "2 pages on 1 side of A4."));
    /* No name for the file, and then no print: the next one begins as usual. */
    press(button(job, SAVE));
    settle();
    CHECK(question_of(job) != 0);
    key(question_of(job), TT_KEY_ESCAPE, 0);
    settle();
    CHECK(question_of(job) == 0);
    give_up(job);
    job = start_again("notes.txt");
    take_printer(job, "Save as PDF");
    CHECK(value_of(beside(job, "Pages a sheet", TTI_OPTIONS)) == 0);
    use(job, LAYOUT, beside(job, "Pages a sheet", TTI_OPTIONS), "> ");
    press(check_box(job, "Remember all this for PDF files"));
    CHECK(is_line(job, "2 pages on 1 side of A4."));
    choose_file(job, in_root("a.pdf"));
    draw_pages(job, 2);
    CHECK(wait_for(TT_EVENT_PRINTED).value == 1);
    settle();
    CHECK(is_only("a.pdf"));
    unlink(in_root("a.pdf"));

    /* The printer did not learn that, and the file still knows it. */
    tti_memory_forget();
    job = start_again("notes.txt");
    CHECK(value_of(beside(job, "Pages a sheet", TTI_OPTIONS)) == 0);
    take_printer(job, "Save as PDF");
    CHECK(value_of(beside(job, "Pages a sheet", TTI_OPTIONS)) == 1);
    take_printer(job, "The first, \xC4\x85");
    CHECK(value_of(beside(job, "Pages a sheet", TTI_OPTIONS)) == 0);
    /* A change of the user's own is not lost on the way. */
    use(job, LAYOUT, beside(job, "Pages a sheet", TTI_OPTIONS), ">> ");
    take_printer(job, "Save as PDF");
    CHECK(value_of(beside(job, "Pages a sheet", TTI_OPTIONS)) == 2);
    take_printer(job, "The first, \xC4\x85");
    CHECK(value_of(beside(job, "Pages a sheet", TTI_OPTIONS)) == 2);
    give_up(job);

    /* Something is remembered that this printer does not have any more. That it is left out is no
     * change of the user's own. */
    write_remembered("printer-first", "pages-a-side 4\ncups finishings 4\n");
    tti_memory_forget();
    job = start_again("notes.txt");
    CHECK(value_of(beside(job, "Pages a sheet", TTI_OPTIONS)) == 2);
    take_printer(job, "Save as PDF");
    CHECK(value_of(beside(job, "Pages a sheet", TTI_OPTIONS)) == 1);
    give_up(job);
    setenv("BAD_HELPER", old, 1);
    free(old);
    forget_files();
}

/* Something else was only tried. That is no change that would go along to PDF files and hide what
 * is remembered for them. */
static void check_trying(void)
{
    int job, turn, paper;

    forget_files();
    write_remembered("file", "pages-a-side 2\n");
    tti_memory_forget();
    job = start_office();
    turn = beside(job, "Both sides", TTI_OPTIONS);
    paper = beside(job, "Paper", TTI_DROPDOWN);
    use(job, LAYOUT, turn, ">> ");
    CHECK(value_of(turn) == 2);
    use(job, LAYOUT, turn, "{{ ");
    CHECK(value_of(turn) == 0);
    use(job, PAPER, paper, " v!");
    CHECK(value_of(paper) == 1);
    use(job, PAPER, paper, " ^!");
    CHECK(value_of(paper) == 0);
    take_printer(job, "Save as PDF");
    CHECK(value_of(beside(job, "Pages a sheet", TTI_OPTIONS)) == 1);
    give_up(job);

    /* The same the other way round. */
    write_remembered("printer-first", "pages-a-side 2\n");
    write_remembered("file", "pages-a-side 4\n");
    tti_memory_forget();
    job = start_again("notes.txt");
    take_printer(job, "Save as PDF");
    CHECK(value_of(beside(job, "Pages a sheet", TTI_OPTIONS)) == 2);
    paper = beside(job, "Paper", TTI_DROPDOWN);
    take(job, PAPER, paper, "A5");
    take(job, PAPER, paper, "A4");
    take_printer(job, "The first, \xC4\x85");
    CHECK(value_of(beside(job, "Pages a sheet", TTI_OPTIONS)) == 1);
    give_up(job);

    /* A paper that no PDF file can have here. */
    write_remembered("file", "own-width 2000\nown-height 2000\n");
    tti_memory_forget();
    job = start_again("notes.txt");
    take_printer(job, "Save as PDF");
    CHECK(is_line(job, "2 pages of A4."));
    give_up(job);
    forget_files();
}

/* The box, switched after "Print" was pressed: too late, and it does not claim otherwise. */
static void check_late_remember(void)
{
    int job = start_office();
    int box = check_box(job, TO_REMEMBER);

    answer_until_ready(job);
    press(button(job, SAVE));
    CHECK(tt_set_focus(box) == 0); /* before anybody looks at the press */
    key(job, ' ', 0);
    CHECK(value_of(box) == 1);
    CHECK(wait_for(TT_EVENT_PAGE).value == 1);
    settle();
    CHECK(value_of(box) == 0);
    give_up(job);
}

/* The window says so, and the second press prints all the same. */
static void check_not_remembered(void)
{
    char line[200];
    int job = start_office();

    CHECK(fclose(fopen(in_root("taken"), "w")) == 0);
    setenv("XDG_CONFIG_HOME", in_root("taken"), 1);
    add_copy(job);
    press(check_box(job, TO_REMEMBER));
    answer_until_ready(job);
    press(button(job, SAVE));
    snprintf(line, sizeof line, "This cannot be remembered: %s.", strerror(ENOTDIR));
    CHECK(is_line(job, line));
    CHECK(value_of(check_box(job, TO_REMEMBER)) == 0);
    CHECK(count_of(TT_EVENT_PAGE, 300) == 0);
    /* The user has read it, and goes on. */
    add_copy(job);
    CHECK(is_line(job, "2 pages on 2 sheets of A4, 3 times, now."));
    finish(job);
    check_next(0, "2 pages on 2 sheets of A4, 3 times, now.");
    setenv("XDG_CONFIG_HOME", settings, 1);
    unlink(in_root("taken"));

    /* It was possible when the print began, and is not any more: then at least this program
     * remembers it. */
    job = start_office();
    add_copy(job);
    press(check_box(job, TO_REMEMBER));
    answer_until_ready(job);
    press(button(job, SAVE));
    CHECK(wait_for(TT_EVENT_PAGE).value == 1);
    CHECK(mkdir(remembered_in("printer-first"), 0700) == 0);
    CHECK(tt_page_done(job) == 0);
    CHECK(wait_for(TT_EVENT_PAGE).value == 2 && tt_page_done(job) == 0);
    CHECK(wait_for(TT_EVENT_PRINTED).value == 1);
    unlink(in_root("job"));
    settle();
    check_next(0, "2 pages on 2 sheets of A4, 2 times, now.");
    check_next(1, "2 pages on 2 sheets of A4, now.");
    CHECK(rmdir(remembered_in("printer-first")) == 0);
}

static void check_choosing(void)
{
    check_two_printers();
    check_reach();
    check_tabs(choose_by_keyboard);
    check_tabs(choose_by_mouse);
    check_small_screen();
    check_what_is_wrong();
}

static void check_small_things(void)
{
    check_quick_press();
    check_time();
    check_slow_printer();
    check_tiny_paper();
    check_late_box(1);
    check_late_box(0);
    check_wide_file();
    check_remembering();
}

static void check_late_things(void)
{
    check_remembering_each();
    check_trying();
    check_late_remember();
    check_not_remembered();
    check_late_answer("late");
    check_late_answer("gone");
    check_early_press();
    check_double_press();
    check_late_choice();
    check_no_answers();
}

/* It waits for short times very often. In parts, a busy computer does not make it too long. */
static void check_printers(const char *helper, const char *part)
{
    setenv("TT_PRINT_HELPER", helper, 1);
    setenv("BAD_HELPER", "two", 1);
    setenv("HELPER_JOB", in_root("job"), 1);
    if (strcmp(part, "1") == 0)
        check_choosing();
    else if (strcmp(part, "2") == 0)
        check_small_things();
    else if (strcmp(part, "3") == 0)
        check_late_things();
    else
        CHECK(!"there is no such part");
}

static void open_windows(void)
{
    if (tt_init(TT_API_1) != 0)
        exit(2);
    window = tt_window("Print", TT_COLOURS_FULL);
    plain = tt_window("Print in two colours", TT_COLOURS_2);
    tt_label(window, "Something to print");
    tt_label(plain, "Something to print");
    CHECK(tt_show(window) == 0 && tt_show(plain) == 0);
    settle();
}

/* Nothing is left of the prints, and of the settings at most the folders. */
static void clean_up(void)
{
    char path[100];

    CHECK(rmdir(root) == 0);
    rmdir(remembered_in(""));
    snprintf(path, sizeof path, "%s/twotone", settings);
    rmdir(path);
    CHECK(rmdir(settings) == 0);
}

/* Usage: test_print               without any printer
 *        test_print HELPER PART   with bad_helper.sh, 1 to 3
 *        test_print cups          in with-cups.sh */
int main(int argc, char **argv)
{
    if (mkdtemp(root) == NULL || mkdtemp(settings) == NULL)
        return 2;
    setenv("XDG_CONFIG_HOME", settings, 1);
    CHECK(tt_print(1, "x", 0) == TT_ERROR_NOT_STARTED);
    CHECK(tt_page_done(1) == TT_ERROR_HANDLE);
    open_windows();
    if (argc > 1) {
        if (strcmp(argv[1], "cups") == 0)
            check_cups();
        else
            check_printers(argv[1], argc > 2 ? argv[2] : "");
        tt_quit();
        clean_up();
        return CHECK_RESULT();
    }
    check_way();
    check_unknown();
    check_preview(window);
    check_preview(plain);
    check_unknown_preview();
    check_turned_preview();
    check_nothing();
    check_styles();
    check_first_font();
    check_giving_up();
    check_closing();
    check_late_cancel();
    check_files();
    check_access();
    check_too_many_files();
    check_too_many_threads();
    check_names();
    check_errors();
    check_quit(0);
    open_windows();
    check_quit(1);
    open_windows();
    check_quit_early();
    clean_up();
    return CHECK_RESULT();
}
