/* Questions: their answers, and the file chooser with a small tree of folders. */
#define _XOPEN_SOURCE 700 /* for realpath() */
#include "event.h"
#include "field.h"
#include "folder.h"
#include "menu.h"
#include "places.h"
#include "redraw.h"
#include "rows.h"
#include "user.h"

#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static int window;
static tt_event answer;
static char root[200]; /* the folder of this test */

/* The item of this kind in a window that was made first, second... */
static int part(int dialog, int kind, int number)
{
    for (int i = tti_item_find(dialog); i >= 0; i = tti_item_after(i))
        if (tti_items[i].kind == kind && number-- == 0)
            return tti_item_handle(i);
    return 0;
}

static tti_item *it(int item) { return &tti_items[tti_item_find(item)]; }

static int value(int item)
{
    int result = -100;

    CHECK(tt_value(item, &result) == 0);
    return result;
}

static int has(int item, const char *text)
{
    char buffer[2000];

    if (tt_text(item, buffer, sizeof buffer) >= 0 && strcmp(buffer, text) == 0)
        return 1;
    fprintf(stderr, "\"%s\" and not \"%s\"\n", buffer, text);
    return 0;
}

static void click(int button)
{
    settle();
    point(TTI_PRESS, button);
    point(TTI_RELEASE, button);
}

/* Waits for an answer. 1 if one came. */
static int is_answered(void)
{
    while (tt_wait(&event, 300) > 0)
        if (event.type == TT_EVENT_ANSWER) {
            answer = event;
            return 1;
        }
    return 0;
}

static int is_open(int question) { return tti_window_find(question) >= 0; }

/* ---- Messages and lines ---- */

static void check_messages(void)
{
    char text[20];
    int question;

    CHECK(tt_ask(0, "x", "x", "x", NULL, NULL) == TT_ERROR_HANDLE);
    CHECK(tt_ask(window, NULL, "x", "x", NULL, NULL) == TT_ERROR_VALUE);
    CHECK(tt_ask(window, "x", NULL, "x", NULL, NULL) == TT_ERROR_VALUE);
    CHECK(tt_ask(window, "x", "x", NULL, NULL, NULL) == TT_ERROR_VALUE);
    CHECK(tt_ask(window, "x", "x", "x", "", NULL) == TT_ERROR_VALUE);
    CHECK(tt_ask(window, "x", "x", "x", NULL, "x") == TT_ERROR_VALUE);
    for (int i = 0; i < 3; i++) {
        question = tt_ask(window, "Message", "Save it?", "Cancel", "Do not save", "Save");
        CHECK(question > 0);
        settle();
        CHECK(is_drawn_completely() && has_frame(part(question, TTI_BUTTON, 2)));
        CHECK(tt_answer(question, text, 20) == TT_ERROR_HANDLE);
        click(part(question, TTI_BUTTON, i));
        /* A second press comes too late. */
        point(TTI_PRESS, part(question, TTI_BUTTON, 2 - i));
        point(TTI_RELEASE, part(question, TTI_BUTTON, 2 - i));
        CHECK(tt_wait(&event, 0) == 1 && event.type == TT_EVENT_ANSWER);
        CHECK(event.item == question && event.window == window && event.value == i + 1);
        CHECK(is_open(question));
        CHECK(tt_wait(&event, 0) == 0 && !is_open(question));
    }

    question = tt_ask(window, "Message", "Done.", "OK", NULL, NULL);
    settle();
    /* A key that nothing uses is for the program, for instance to stop something. */
    key(question, TT_KEY_F1 + 11, 0);
    CHECK(tt_wait(&event, 0) == 1 && event.type == TT_EVENT_KEY && event.window == question);
    key(question, TT_KEY_ESCAPE, 0);
    CHECK(is_answered() && answer.value == 0 && answer.item == question);
    settle();

    /* Enter presses the button with the frame. */
    question = tt_ask(window, "Message", "Done?", "No", "Yes", NULL);
    settle();
    key(question, TT_KEY_ENTER, 0);
    CHECK(is_answered() && answer.value == 2);
    settle();

    /* The program takes it back. */
    question = tt_ask(window, "Message", "Done?", "No", "Yes", NULL);
    CHECK(tt_close(question) == 0 && !is_answered());

    /* One above the other: each has its own answer. */
    question = tt_ask(window, "Message", "Really?", "No", "Yes", NULL);
    settle();
    {
        int above = tt_ask(question, "Message", "Really really?", "No", "Yes", NULL);
        CHECK(above > 0);
        click(part(above, TTI_BUTTON, 0));
        CHECK(is_answered() && answer.item == above && answer.window == question);
        CHECK(answer.value == 1);
        settle();
        CHECK(!is_open(above) && is_open(question));
        click(part(question, TTI_BUTTON, 1));
        CHECK(is_answered() && answer.item == question && answer.value == 2);
    }
    settle();
}

static void check_lines(void)
{
    char text[40];
    int question = tt_ask_line(window, "Name", "doors (2)");

    CHECK(question > 0 && tt_ask_line(window, "Name", NULL) == TT_ERROR_VALUE);
    settle();
    CHECK(is_drawn_completely());
    /* All of it is selected, so typing replaces it. */
    key(question, 'x', 0);
    key(question, TT_KEY_ENTER, 0);
    CHECK(is_answered() && answer.value == 1 && answer.item == question);
    CHECK(tt_answer(question, text, sizeof text) == 1 && strcmp(text, "x") == 0);
    CHECK(tt_answer(question, NULL, 0) == 1);
    settle();
    CHECK(tt_answer(question, text, sizeof text) == TT_ERROR_HANDLE);

    question = tt_ask_line(window, "Name", "");
    click(part(question, TTI_BUTTON, 0));
    CHECK(is_answered() && answer.value == 0);
    settle();
}

/* ---- The file chooser ---- */

static const char *in_root(const char *name)
{
    static char paths[4][500];
    static int last;

    last = (last + 1) % 4;
    snprintf(paths[last], sizeof paths[last], "%s/%s", root, name);
    return paths[last];
}

static void make_file(const char *name, int size)
{
    int file = open(in_root(name), O_WRONLY | O_CREAT, 0600);

    CHECK(file >= 0 && ftruncate(file, size) == 0);
    close(file);
}

static int table_of(int question) { return part(question, TTI_TABLE, 0); }

/* Until the folder has been read. */
static void wait_for_rows(int question)
{
    char text[40];

    for (int i = 0; i < 100; i++) {
        settle();
        if (tt_cell(table_of(question), 0, 0, text, sizeof text) < 0 ||
            strncmp(text, "Reading", 7) != 0)
            return;
    }
    CHECK(!"the folder was never read");
}

/* The names in the table, from above. */
static int shows(int question, const char *wanted)
{
    int table = table_of(question);
    char all[1000] = "";

    wait_for_rows(question);
    for (int i = 0; i < tt_count(table); i++) {
        char name[200];
        tt_cell(table, tti_entries_at(it(table)->entries, i), 0, name, sizeof name);
        snprintf(all + strlen(all), sizeof all - strlen(all), "%s%s", i > 0 ? "|" : "", name);
    }
    if (strcmp(all, wanted) == 0)
        return 1;
    fprintf(stderr, "%s and not %s\n", all, wanted);
    return 0;
}

static int row_of(int question, const char *name)
{
    int table = table_of(question);
    char text[200];

    for (int i = 0; i < tt_count(table); i++)
        if (tt_cell(table, i, 0, text, sizeof text) >= 0 && strcmp(text, name) == 0)
            return i;
    CHECK(!"no such row");
    return 0;
}

static void press_row(int question, const char *name, int clicks)
{
    tti_rect at = tti_rows_rect(it(table_of(question)), row_of(question, name));

    for (int i = 0; i < clicks; i++) {
        tti_pointer(place_of(question), TTI_PRESS, at.x + 20, at.y + 5, (uint32_t)(5000 + i));
        tti_pointer(place_of(question), TTI_RELEASE, at.x + 20, at.y + 5, (uint32_t)(5000 + i));
    }
}

static int is_path(const char *wanted)
{
    char path[400];
    int length = tt_answer(answer.item, path, sizeof path);

    if (answer.value == 1 && length == (int)strlen(wanted) && strcmp(path, wanted) == 0)
        return 1;
    fprintf(stderr, "answer %d: \"%s\" and not \"%s\"\n", answer.value, path, wanted);
    return 0;
}

/* The message that stands above the file chooser, or 0. */
static int message_now(int question)
{
    settle();
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (tti_windows[i].kind != 0 && tti_windows[i].owner == place_of(question))
            return tti_item_handle(tti_windows[i].item);
    return 0;
}

/* On a slow computer, a thread may need so long for a folder that the user is told so. That
 * message closes itself, and is not the one that we wait for. */
static int message_of(int question)
{
    char text[600] = "";
    int message = message_now(question);

    for (int i = 0; i < 100 && message != 0; i++) {
        tt_text(part(message, TTI_LABEL, 0), text, sizeof text);
        if (strstr(text, "has not answered yet") == NULL)
            break;
        tt_wait(&event, 100);
        message = message_now(question);
    }
    return message;
}

/* The buttons of a file chooser, in their order. */
enum { UP, NEW_FOLDER, CANCEL, CONFIRM }; /* in this order from the left */

static void check_opening(void)
{
    static const char filters[] = "Programs (*.nc *.gcode)\nPictures (*.pbm)\nAll files (*)";
    int question = tt_ask_file(window, TT_FILE_OPEN, "Open", in_root(""), filters);
    char text[60];

    CHECK(question > 0);
    CHECK(shows(question, "[ .hidden ]|[ archive ]|[ Kitchen ]|bad?name.nc|Doors.NC|edge.nc"));
    CHECK(is_drawn_completely());
    CHECK(value(part(question, TTI_CHECK, 0)) == 1);
    CHECK(tt_cell(table_of(question), row_of(question, "Doors.NC"), 1, text, 60) > 0);
    CHECK(strcmp(text, "1.1 MB") == 0 || strcmp(text, "1,1 MB") == 0);
    CHECK(tt_cell(table_of(question), row_of(question, "edge.nc"), 1, text, 60) > 0);
    CHECK(strcmp(text, "12 KB") == 0);
    CHECK(tt_cell(table_of(question), row_of(question, "edge.nc"), 2, text, 60) > 0);
    CHECK(strncmp(text, "Today, ", 7) == 0);
    click(part(question, TTI_CHECK, 0));
    CHECK(shows(question, "[ archive ]|[ Kitchen ]|bad?name.nc|Doors.NC|edge.nc"));

    /* By size, the folders stay above. */
    {
        tti_rect at = tti_rows_heading(it(table_of(question)), 1);
        tti_pointer(place_of(question), TTI_PRESS, at.x + at.width / 2, at.y + 5, 0);
        tti_pointer(place_of(question), TTI_RELEASE, at.x + at.width / 2, at.y + 5, 0);
        CHECK(shows(question, "[ archive ]|[ Kitchen ]|bad?name.nc|edge.nc|Doors.NC"));
    }

    /* Another filter. */
    tti_menu_open(tti_item_find(part(question, TTI_DROPDOWN, 0)), 0);
    settle();
    key(question, TT_KEY_DOWN, 0);
    key(question, TT_KEY_ENTER, 0);
    CHECK(shows(question, "[ archive ]|[ Kitchen ]|snail.pbm"));

    /* Into a folder and out again: the row the user came from is chosen. */
    press_row(question, "[ Kitchen ]", 2);
    CHECK(shows(question, ""));
    CHECK(has(part(question, TTI_FIELD, 0), in_root("Kitchen/")));
    key(question, TT_KEY_UP, TT_ALT);
    CHECK(shows(question, "[ archive ]|[ Kitchen ]|snail.pbm"));
    CHECK(value(table_of(question)) == row_of(question, "[ Kitchen ]"));
    tt_set_focus(table_of(question));
    press_row(question, "[ Kitchen ]", 2);
    wait_for_rows(question);
    key(question, TT_KEY_BACKSPACE, 0);
    CHECK(shows(question, "[ archive ]|[ Kitchen ]|snail.pbm"));

    /* A typed path, and one that leads nowhere. */
    CHECK(tt_set_text(part(question, TTI_FIELD, 0), in_root("nothing")) == 0);
    tt_set_focus(part(question, TTI_FIELD, 0));
    key(question, TT_KEY_ENTER, 0);
    CHECK(message_of(question) > 0);
    CHECK(is_drawn_completely());
    key(message_of(question), TT_KEY_ENTER, 0);
    CHECK(message_of(question) == 0 && is_open(question));
    CHECK(tt_set_text(part(question, TTI_FIELD, 0), in_root("archive/../archive//./")) == 0);
    key(question, TT_KEY_ENTER, 0);
    CHECK(shows(question, "[ old ]"));
    CHECK(has(part(question, TTI_FIELD, 0), in_root("archive/")));

    /* The path of a file: its folder, with the file chosen. */
    CHECK(tt_set_text(part(question, TTI_FIELD, 0), in_root("snail.pbm")) == 0);
    key(question, TT_KEY_ENTER, 0);
    CHECK(shows(question, "[ archive ]|[ Kitchen ]|snail.pbm"));
    CHECK(value(table_of(question)) == row_of(question, "snail.pbm"));
    CHECK(has(part(question, TTI_FIELD, 1), "snail.pbm"));
    click(part(question, TTI_BUTTON, CONFIRM));
    CHECK(is_answered() && is_path(in_root("snail.pbm")));
    CHECK(answer.window == window && answer.age == -1);
    settle();
    CHECK(!is_open(question));
}

/* What is chosen is the name that the system has, not the one that is shown. */
static void check_names(void)
{
    int question = tt_ask_file(window, TT_FILE_OPEN, "Open", NULL, NULL); /* where we were */

    wait_for_rows(question);
    press_row(question, "bad?name.nc", 2);
    CHECK(is_answered() && is_path(in_root("bad\xFFname.nc")));
    settle();

    question = tt_ask_file(window, TT_FILE_OPEN, "Open", in_root("locked/"), NULL);
    wait_for_rows(question);
    if (geteuid() != 0) { /* nothing is locked for root */
        char text[200];
        CHECK(tt_cell(table_of(question), 0, 0, text, sizeof text) > 0);
        CHECK(strncmp(text, "This folder cannot be read: ", 28) == 0);
        tt_set_value(table_of(question), 0);
        click(part(question, TTI_BUTTON, CONFIRM));
        CHECK(!is_answered());
    }
    key(question, TT_KEY_ESCAPE, 0);
    CHECK(is_answered() && answer.value == 0);
    settle();
    CHECK(tt_ask_file(window, TT_FILE_OPEN, "Open", "some/where", NULL) == TT_ERROR_VALUE);
    CHECK(tt_ask_file(window, 4, "Open", NULL, NULL) == TT_ERROR_VALUE);
    CHECK(tt_ask_file(0, TT_FILE_OPEN, "Open", NULL, NULL) == TT_ERROR_HANDLE);
}

static int is_list(const char *list, const char *const *paths, int count)
{
    const char *at = NULL;

    for (int i = 0; i < count; i++)
        if ((at = tti_next_path(list, at)) == NULL || strcmp(at, paths[i]) != 0) {
            fprintf(stderr, "%s and not %s\n", at == NULL ? "nothing" : at, paths[i]);
            return 0;
        }
    return count == 0 ? tti_next_path(list, NULL) == NULL : tti_next_path(list, at) == NULL;
}

/* Two names that look the same in part, or have something that cannot be seen. */
static void check_strange_names(void)
{
    static const char *const names[] = {"a.nc", "a\xEF\xBB\xBF.nc", "b\xC2\x85.nc", "c\n.nc"};
    static const char *const seen[] = {"a.nc", "a?.nc", "b?.nc", "c?.nc"};
    int question;

    CHECK(mkdir(in_root("strange"), 0700) == 0);
    for (int i = 0; i < 4; i++) {
        char path[60];
        snprintf(path, sizeof path, "strange/%s", names[i]);
        make_file(path, 0);
    }
    for (int i = 0; i < 4; i++) {
        char path[60];
        question = tt_ask_file(window, TT_FILE_OPEN, "Open", in_root("strange/"), NULL);
        CHECK(shows(question, "a.nc|a?.nc|b?.nc|c?.nc"));
        press_row(question, seen[i], i % 2 + 1);
        if (i % 2 == 0)
            click(part(question, TTI_BUTTON, CONFIRM));
        snprintf(path, sizeof path, "strange/%s", names[i]);
        CHECK(is_answered() && is_path(in_root(path)));
        settle();
    }
    for (int i = 0; i < 4; i++) {
        char path[60];
        snprintf(path, sizeof path, "strange/%s", names[i]);
        unlink(in_root(path));
    }
    CHECK(rmdir(in_root("strange")) == 0);
}

/* Numbers by their value, for files and folders, in both directions. */
static void check_numbers(void)
{
    static const char *const files[] = {"photo10.jpg", "photo2.jpg", "photo1.jpg", "Photo3.jpg"};
    static const char *const folders[] = {"2025-10", "2025-9"};
    char path[60];
    tti_rect heading;
    int question;

    CHECK(mkdir(in_root("numbers"), 0700) == 0);
    for (int i = 0; i < 4; i++) {
        snprintf(path, sizeof path, "numbers/%s", files[i]);
        make_file(path, 0);
    }
    for (int i = 0; i < 2; i++) {
        snprintf(path, sizeof path, "numbers/%s", folders[i]);
        CHECK(mkdir(in_root(path), 0700) == 0);
    }
    question = tt_ask_file(window, TT_FILE_OPEN, "Open", in_root("numbers/"), NULL);
    CHECK(shows(question, "[ 2025-9 ]|[ 2025-10 ]|photo1.jpg|photo2.jpg|Photo3.jpg|photo10.jpg"));
    heading = tti_rows_heading(it(table_of(question)), 0);
    tti_pointer(place_of(question), TTI_PRESS, heading.x + 20, heading.y + 5, 0);
    tti_pointer(place_of(question), TTI_RELEASE, heading.x + 20, heading.y + 5, 0);
    CHECK(shows(question, "[ 2025-10 ]|[ 2025-9 ]|photo10.jpg|Photo3.jpg|photo2.jpg|photo1.jpg"));
    key(question, TT_KEY_ESCAPE, 0);
    CHECK(is_answered() && answer.value == 0);
    settle();
    for (int i = 0; i < 4; i++) {
        snprintf(path, sizeof path, "numbers/%s", files[i]);
        unlink(in_root(path));
    }
    for (int i = 0; i < 2; i++) {
        snprintf(path, sizeof path, "numbers/%s", folders[i]);
        rmdir(in_root(path));
    }
    CHECK(rmdir(in_root("numbers")) == 0);
}

/* Links: what is looked at is what will be opened. */
static void check_links(void)
{
    int question;
    char text[60];

    CHECK(symlink(in_root("archive/old"), in_root("link")) == 0);
    CHECK(symlink("nowhere", in_root("dangling")) == 0);
    question = tt_ask_file(window, TT_FILE_OPEN, "Open", in_root(""), NULL);
    wait_for_rows(question);
    /* Without a date, it does not say 1970. */
    CHECK(tt_cell(table_of(question), row_of(question, "dangling"), 2, text, 60) == 0);
    tt_set_text(part(question, TTI_FIELD, 0), in_root("link/../Kitchen"));
    tt_set_focus(part(question, TTI_FIELD, 0));
    key(question, TT_KEY_ENTER, 0);
    wait_for_rows(question);
    CHECK(message_of(question) == 0 && has(part(question, TTI_FIELD, 0), in_root("Kitchen/")));
    tt_close(question);
    settle();
    unlink(in_root("link"));
    unlink(in_root("dangling"));
}

/* Where nothing can be saved, that is said. */
static void check_nowhere(void)
{
    static const char *const typed[] = {"nodir/x.nc", "new.nc/", "edge.nc/foo", "edge.nc/"};
    char text[300];

    for (int i = 0; i < 4; i++) {
        int question = tt_ask_file(window, TT_FILE_SAVE, "Save", in_root(""), NULL);
        int name;
        wait_for_rows(question);
        name = part(question, TTI_FIELD, 1);
        tt_set_text(name, typed[i]);
        tt_set_focus(name);
        key(question, TT_KEY_ENTER, 0);
        CHECK(!is_answered() && message_of(question) > 0);
        tt_text(part(message_of(question), TTI_LABEL, 0), text, sizeof text);
        CHECK(strstr(text, i < 3 ? "There is no folder" : "is not a folder") != NULL);
        /* The program's own keys work above it, too, and name the question that it knows. */
        while (tt_wait(&event, 0) > 0)
            ;
        key(message_of(question), TT_KEY_F1 + 11, 0);
        CHECK(tt_wait(&event, 0) == 1 && event.type == TT_EVENT_KEY && event.window == question);
        tt_close(question);
        settle();
    }
}

/* This stands before the one of the system, also for the library: a disk that does not
 * answer must never hold up the window. */
static pthread_t main_thread;
static int made_in_main_thread;

int mkdir(const char *path, mode_t mode)
{
    made_in_main_thread += pthread_equal(pthread_self(), main_thread) != 0;
    return mkdirat(AT_FDCWD, path, mode);
}

/* Answers the question for the name of a new folder. */
static void name_folder(int question, const char *name)
{
    int line;

    click(part(question, TTI_BUTTON, NEW_FOLDER));
    line = message_of(question);
    CHECK(line > 0 && has_frame(part(line, TTI_FIELD, 0)));
    CHECK(tt_set_text(part(line, TTI_FIELD, 0), name) == 0);
    key(line, TT_KEY_ENTER, 0);
    message_of(question); /* until the folder is made, or cannot be made */
    CHECK(!is_open(line));
}

/* The message says this, and goes. */
static int is_told(int question, const char *part_of_it)
{
    int message = message_of(question);
    char text[600] = "";

    if (message == 0)
        return 0;
    tt_text(part(message, TTI_LABEL, 0), text, sizeof text);
    key(message, TT_KEY_ENTER, 0);
    settle();
    return strstr(text, part_of_it) != NULL && message_of(question) == 0;
}

/* The second half of a double click is on its way already when the first one opens a window. */
static void check_double_press(void)
{
    int question = tt_ask_file(window, TT_FILE_OPEN, "Ask", in_root(""), NULL);
    int button, line;

    wait_for_rows(question);
    settle();
    button = part(question, TTI_BUTTON, NEW_FOLDER);
    for (int i = 0; i < 2; i++) {
        point(TTI_PRESS, button);
        point(TTI_RELEASE, button);
    }
    line = message_of(question);
    CHECK(line > 0);
    key(line, TT_KEY_ESCAPE, 0);
    CHECK(message_of(question) == 0); /* there was only one */
    CHECK(tt_close(question) == 0);
    settle();
}

static void check_new_folder(void)
{
    static const char *const starts[] = {"", "new/", "new/K\xC4\x97 2/"};
    static const char *const made[] = {"new", "new/K\xC4\x97 2", "new/K\xC4\x97 2/..."};
    static const int kinds[] = {TT_FILE_OPEN, TT_FILE_SAVE, TT_FILE_FOLDER};

    main_thread = pthread_self();
    made_in_main_thread = 0;
    for (int i = 0; i < 3; i++) {
        struct stat about;
        int question = tt_ask_file(window, kinds[i], "Ask", in_root(starts[i]), NULL);
        wait_for_rows(question);
        if (kinds[i] == TT_FILE_SAVE)
            tt_set_text(part(question, TTI_FIELD, 1), "part.nc");
        name_folder(question, strrchr(in_root(made[i]), '/') + 1);
        CHECK(message_of(question) == 0 && !is_answered());
        CHECK(stat(in_root(made[i]), &about) == 0 && S_ISDIR(about.st_mode));
        /* The user is in it now, and goes on. */
        CHECK(shows(question, ""));
        CHECK(is_drawn_completely());
        if (kinds[i] == TT_FILE_SAVE) {
            CHECK(has_frame(part(question, TTI_FIELD, 1)));
            CHECK(has(part(question, TTI_FIELD, 1), "part.nc"));
            key(question, TT_KEY_ENTER, 0);
            CHECK(is_answered() && is_path(in_root("new/K\xC4\x97 2/part.nc")));
        } else if (kinds[i] == TT_FILE_FOLDER) {
            click(part(question, TTI_BUTTON, CONFIRM));
            CHECK(is_answered() && is_path(in_root(made[i])));
        } else {
            /* What cannot be made. Nothing else happens then. */
            key(question, TT_KEY_UP, TT_ALT);
            name_folder(question, "new");
            CHECK(is_told(question, "There is a \"new\" already."));
            name_folder(question, "edge.nc");
            CHECK(is_told(question, "There is a \"edge.nc\" already."));
            name_folder(question, "..");
            CHECK(is_told(question, "already"));
            name_folder(question, "a/b");
            CHECK(is_told(question, "cannot be a name"));
            name_folder(question, "");
            CHECK(message_of(question) == 0);
            click(part(question, TTI_BUTTON, NEW_FOLDER));
            key(message_of(question), 'x', 0);
            key(message_of(question), TT_KEY_ESCAPE, 0);
            settle();
            CHECK(message_of(question) == 0 && stat(in_root("x"), &about) != 0);
            if (geteuid() != 0) { /* nothing is locked for root */
                CHECK(chmod(in_root("new"), 0500) == 0);
                press_row(question, "[ new ]", 2);
                wait_for_rows(question);
                name_folder(question, "x");
                CHECK(is_told(question, "The folder cannot be made: "));
                CHECK(chmod(in_root("new"), 0700) == 0);
            }
            /* The folder goes away while the name is typed. */
            tt_set_text(part(question, TTI_FIELD, 0), in_root("new"));
            tt_set_focus(part(question, TTI_FIELD, 0));
            key(question, TT_KEY_ENTER, 0);
            wait_for_rows(question);
            CHECK(rename(in_root("new"), in_root("old")) == 0);
            name_folder(question, "x");
            CHECK(is_told(question, "The folder cannot be made: "));
            CHECK(rename(in_root("old"), in_root("new")) == 0);
            /* The line says another folder than what is shown: first it goes there. */
            tt_set_text(part(question, TTI_FIELD, 0), in_root(""));
            click(part(question, TTI_BUTTON, NEW_FOLDER));
            CHECK(message_of(question) == 0 && has(part(question, TTI_FIELD, 0), in_root("")));
            name_folder(question, "here");
            CHECK(rmdir(in_root("here")) == 0);
            tt_close(question);
        }
        settle();
    }
    for (int i = 2; i >= 0; i--)
        CHECK(rmdir(in_root(made[i])) == 0);
    CHECK(made_in_main_thread == 0);
}

/* The line for the folder says something else than what is shown: first it goes there. */
static void check_line_for_folder(void)
{
    static const int kinds[] = {TT_FILE_SAVE, TT_FILE_FOLDER, TT_FILE_OPEN};
    static const char *const answers[] = {"archive/part.nc", "archive", "archive/part.nc"};

    for (int i = 0; i < 3; i++) {
        int question = tt_ask_file(window, kinds[i], "Ask", in_root("Kitchen/part.nc"), NULL);
        wait_for_rows(question);
        if (kinds[i] == TT_FILE_OPEN)
            make_file("archive/part.nc", 0);
        tt_set_text(part(question, TTI_FIELD, 0), in_root("archive"));
        click(part(question, TTI_BUTTON, CONFIRM));
        CHECK(!is_answered() && message_of(question) == 0);
        CHECK(has(part(question, TTI_FIELD, 0), in_root("archive/")));
        if (kinds[i] == TT_FILE_OPEN)
            press_row(question, "part.nc", 1);
        click(part(question, TTI_BUTTON, CONFIRM));
        CHECK(is_answered() && is_path(in_root(answers[i])));
        settle();
    }
    unlink(in_root("archive/part.nc"));
}

/* A row that is pressed twice is clear, whatever the line for the folder says. */
static void check_row_and_line(void)
{
    int question = tt_ask_file(window, TT_FILE_OPEN, "Open", in_root("Kitchen/"), NULL);

    make_file("Kitchen/clear.nc", 0);
    tt_close(question);
    settle();
    question = tt_ask_file(window, TT_FILE_OPEN, "Open", in_root("Kitchen/"), NULL);
    wait_for_rows(question);
    tt_set_text(part(question, TTI_FIELD, 0), in_root("arch"));
    press_row(question, "clear.nc", 2);
    CHECK(is_answered() && is_path(in_root("Kitchen/clear.nc")));
    settle();
    unlink(in_root("Kitchen/clear.nc"));
}

/* However often the threads ring, the program's own wake-up comes through. */
static void check_wake(void)
{
    int bell = tti_bell();
    int woken = 0;

    settle();
    for (int i = 0; i < 100000; i++)
        tti_ring(bell);
    CHECK(tt_wake() == 0);
    while (tt_wait(&event, 0) > 0)
        woken += event.type == TT_EVENT_WAKE;
    CHECK(woken == 1);
    for (int i = 0; i < 1000; i++)
        tti_ring(bell);
    CHECK(tt_wait(&event, 0) == 0); /* and this is not one */
    close(bell);
}

/* The next question begins where the last answer was, however the user went there. */
static void check_last_folder(void)
{
    int question = tt_ask_file(window, TT_FILE_OPEN, "Open", in_root("Kitchen/"), NULL);

    make_file("archive/f.nc", 1);
    wait_for_rows(question);
    tt_set_text(part(question, TTI_FIELD, 1), in_root("archive/f.nc"));
    tt_set_focus(part(question, TTI_FIELD, 1));
    key(question, TT_KEY_ENTER, 0);
    CHECK(is_answered() && is_path(in_root("archive/f.nc")));
    settle();
    question = tt_ask_file(window, TT_FILE_OPEN, "Open", NULL, NULL);
    CHECK(has(part(question, TTI_FIELD, 0), in_root("archive/")));
    tt_close(question);
    settle();
    unlink(in_root("archive/f.nc"));
}

/* So many names that the thread has to wait until somebody has read the first ones. */
enum { MANY = 1500 };

static void make_many(void)
{
    char name[250];

    CHECK(mkdir(in_root("many"), 0700) == 0);
    for (int i = 0; i < MANY; i++) {
        snprintf(name, sizeof name, "many/%0200d", i);
        make_file(name, 0);
    }
}

static void remove_many(void)
{
    char name[250];

    for (int i = 0; i < MANY; i++) {
        snprintf(name, sizeof name, "many/%0200d", i);
        unlink(in_root(name));
    }
    CHECK(rmdir(in_root("many")) == 0);
}

/* The program's list of descriptors stays the same: it may have given them to the system
 * once, for good. */
static void check_other_loop(void)
{
    int before[4];
    int after[4];
    int question;

    CHECK(tt_descriptors(before, 4) == 2);
    question = tt_ask_file(window, TT_FILE_OPEN, "Open", in_root("many/"), NULL);
    for (int i = 0; i < 1000 && tt_count(table_of(question)) != MANY; i++) {
        struct pollfd both[2] = {{before[0], POLLIN, 0}, {before[1], POLLIN, 0}};
        while (tt_wait(&event, 0) > 0)
            CHECK(event.type != TT_EVENT_WAKE); /* this was not the program */
        CHECK(tt_descriptors(after, 4) == 2 && after[0] == before[0] && after[1] == before[1]);
        if (tt_count(table_of(question)) != MANY && poll(both, 2, 3000) == 0)
            break;
    }
    CHECK(tt_count(table_of(question)) == MANY);
    tt_close(question);
    settle();
}

/* The thread that reads a folder is in the middle of it when the program calls fork(). The
 * end of the list has to come although the new process has the thread's end open. */
static void check_fork(void)
{
    char bytes[4096];
    int ours[2];
    int list;
    int is_ended = 0;
    pid_t child;

    settle();
    CHECK(tt_descriptors(ours, 2) == 2);
    list = tti_folder_list(in_root("many"));
    CHECK(list >= 0);
    /* It rings already now, not only at its end. Otherwise both would wait for ever. */
    CHECK(poll(&(struct pollfd){ours[1], POLLIN, 0}, 1, 10000) == 1);
    poll(NULL, 0, 200); /* it waits now: nobody has read what it has sent */
    child = fork();
    if (child == 0) {
        sleep(20);
        _exit(0);
    }
    while (!is_ended && poll(&(struct pollfd){list, POLLIN, 0}, 1, 3000) == 1)
        is_ended = read(list, bytes, sizeof bytes) == 0;
    CHECK(is_ended);
    tti_folder_stop(list);
    kill(child, SIGKILL);
    waitpid(child, NULL, 0);
}

/* Where a path leads is found out step by step, and never by asking a distant disk. */
static void check_near(void)
{
    static const struct {
        const char *link, *target, *path;
        int is_near;
    } ways[] = {
        {"one", "archive", "one/old", 1},
        {"one", "Kitchen", "one", 0},
        {"one", "Kitchen", "one/more", 0},
        {"one", "./archive/../archive/.././Kitchen/x", "one", 0},
        {"one", "archive/../edge.nc", "one", 1},
        {"one", "Kitchen/../edge.nc", "one", 0}, /* the system would ask there, too */
        {"one", "archive//..//Kitchen//", "one", 0},
        {"one", "one", "one", 0}, /* round and round */
        {"one", "", "Kitchens", 1},
        {"one", "", "archive/../../../../../../../..", 1},
    };
    char mounts[300];
    char target[400];
    char *distant;
    char *base = realpath(root, NULL);

    snprintf(mounts, sizeof mounts, "/dev/sda1 / ext4 rw\nnas:/x %s/Kitchen nfs4 rw\n", base);
    distant = tti_distant_in(mounts);
    for (size_t i = 0; i < sizeof ways / sizeof *ways; i++) {
        for (int absolute = 0; absolute < 2; absolute++) {
            snprintf(target, sizeof target, "%s%s%s", absolute ? base : "", absolute ? "/" : "",
                     ways[i].target);
            if (ways[i].target[0] != '\0')
                CHECK(symlink(target, in_root(ways[i].link)) == 0);
            snprintf(target, sizeof target, "%s/%s", base, ways[i].path);
            CHECK(tti_is_near(target, base, distant) == ways[i].is_near);
            unlink(in_root(ways[i].link));
        }
    }
    /* Who is there already may go on asking. */
    snprintf(target, sizeof target, "%s/Kitchen/x", base);
    CHECK(tti_is_near(target, base, distant) == 0);
    snprintf(mounts, sizeof mounts, "%s/Kitchen", base);
    CHECK(tti_is_near(target, mounts, distant) == 1);
    free(distant);
    free(base);
    distant = tti_distant_in("/dev/sda1 / ext4\nnas:/x /a nfs4\n//nas/x /b strange\n"
                             "pool:x/y /c zfs\nhost@tcp:/x /d lustre\nx /e fuse.rclone\n"
                             "/dev/sdb1 /f fuseblk\n/dev/fuse /i fusefs.sshfs\n"
                             "systemd-1 /g autofs\nproc /h proc\n");
    CHECK(is_list(distant, (const char *const[]){"/a", "/b", "/d", "/e", "/i", "/g"}, 6));
    free(distant);
}

/* Folders of the user on another disk are not looked at: that disk could be in a network,
 * and not answer. */
static void check_quiet_places(void)
{
    static const char *const names[] = {"", "/Kitchen", "/Kitchen/gone", "/way", "/way/in"};
    char paths[5][300];
    const char *all[5];
    char other[300];
    char file[300];
    char *list;
    FILE *text;

    for (int i = 0; i < 5; i++) {
        snprintf(paths[i], sizeof paths[i], "%s%s", root, names[i]);
        all[i] = paths[i];
    }
    snprintf(file, sizeof file, "%s", in_root("places"));
    text = fopen(file, "w");
    CHECK(text != NULL && fputs("XDG_X_DIR=\"$HOME/Kitchen\"\nXDG_Y_DIR=\"$HOME/gone\"\n"
                                "XDG_Z_DIR=\"$HOME/Kitchen/gone\"\nXDG_W_DIR=\"$HOME/way\"\n"
                                "XDG_V_DIR=\"$HOME/way/in\"\n",
                                text) >= 0);
    fclose(text);
    /* A link that leads there, and a path that goes through it. */
    CHECK(symlink("Kitchen/gone", in_root("way")) == 0);
    snprintf(other, sizeof other, "nas:/x %s/Kitchen fuse.rclone rw 0 0\n", root);
    list = tti_places(root, file, other);
    CHECK(is_list(list, all, 5));
    free(list);
    list = tti_places(root, file, "");
    CHECK(is_list(list, all, 2));
    free(list);
    /* Something that is no file. Reading it would never end. */
    unlink(file);
    CHECK(mkfifo(file, 0600) == 0);
    list = tti_places(root, file, "");
    CHECK(is_list(list, all, 1));
    free(list);
    unlink(file);
    unlink(in_root("way"));
}

static void check_saving(void)
{
    int question = tt_ask_file(window, TT_FILE_SAVE, "Save", in_root("edge.nc"), NULL);
    int name;

    wait_for_rows(question);
    name = part(question, TTI_FIELD, 1);
    CHECK(has(name, "edge.nc") && has_frame(name));
    /* It is there already. "Cancel" has the keyboard. */
    key(question, TT_KEY_ENTER, 0);
    CHECK(message_of(question) > 0 && has_frame(part(message_of(question), TTI_BUTTON, 1)));
    key(message_of(question), TT_KEY_ENTER, 0);
    CHECK(!is_answered() && message_of(question) == 0 && is_open(question));
    key(question, TT_KEY_ENTER, 0);
    click(part(message_of(question), TTI_BUTTON, 0));
    CHECK(is_answered() && is_path(in_root("edge.nc")));
    settle();

    /* A name stays when the user goes to another folder. */
    question = tt_ask_file(window, TT_FILE_SAVE, "Save", "new.nc", NULL);
    wait_for_rows(question);
    press_row(question, "[ archive ]", 2);
    wait_for_rows(question);
    CHECK(has(part(question, TTI_FIELD, 1), "new.nc"));
    click(part(question, TTI_BUTTON, CONFIRM));
    CHECK(is_answered() && is_path(in_root("archive/new.nc")));
    settle();
}

static void check_folders(void)
{
    int question = tt_ask_file(window, TT_FILE_FOLDER, "Folder", in_root(""), NULL);

    CHECK(shows(question, "[ .hidden ]|[ archive ]|[ Kitchen ]|[ locked ]"));
    CHECK(part(question, TTI_FIELD, 1) == 0);
    press_row(question, "[ archive ]", 1);
    click(part(question, TTI_BUTTON, CONFIRM));
    CHECK(is_answered() && is_path(in_root("archive")));
    settle();
    /* Without a chosen row, it is the one that is open. */
    question = tt_ask_file(window, TT_FILE_FOLDER, "Folder", in_root("Kitchen/"), NULL);
    wait_for_rows(question);
    click(part(question, TTI_BUTTON, CONFIRM));
    CHECK(is_answered() && is_path(in_root("Kitchen")));
    settle();
}

/* The list at the left. HOME is the folder of this test. */
static void check_places(void)
{
    int question;
    int places;
    char text[60];

    CHECK(tt_add_place("jobs") == TT_ERROR_VALUE && tt_add_place(NULL) == TT_ERROR_VALUE);
    CHECK(tt_add_place(in_root("archive/")) == 0 && tt_add_place(in_root("archive")) == 0);
    question = tt_ask_file(window, TT_FILE_OPEN, "Open", in_root("Kitchen/"), NULL);
    wait_for_rows(question);
    places = part(question, TTI_LIST, 0);
    CHECK(tt_cell(places, 0, 0, text, 60) > 0 && strcmp(text, "Places") == 0);
    CHECK(tt_cell(places, 1, 0, text, 60) > 0 && strcmp(text, "Home") == 0);
    CHECK(tt_cell(places, 2, 0, text, 60) > 0 && strcmp(text, "Kitchen") == 0);
    CHECK(tt_cell(places, 3, 0, text, 60) > 0 && strcmp(text, "archive") == 0);
    CHECK(value(places) == 2 && it(places)->offset == 0);
    /* The arrows only look around. Enter opens. */
    tt_set_focus(places);
    key(question, TT_KEY_DOWN, 0);
    CHECK(value(places) == 2 && has(part(question, TTI_FIELD, 0), in_root("Kitchen/")));
    key(question, TT_KEY_ENTER, 0);
    CHECK(shows(question, "[ old ]") && value(places) == 3);
    /* Somewhere else, none of them has the frame. */
    press_row(question, "[ old ]", 2);
    wait_for_rows(question);
    CHECK(value(places) == -1);
    /* What the program adds now is for the next one: this list stays as it is. */
    CHECK(tt_add_place(in_root(".hidden")) == 0);
    for (int i = 4; i < tt_count(places); i++)
        if (tt_cell(places, i, 0, text, 60) > 0 && strcmp(text, "/") == 0) {
            tt_set_focus(places);
            it(places)->cursor = i;
            key(question, TT_KEY_ENTER, 0);
            wait_for_rows(question);
            CHECK(has(part(question, TTI_FIELD, 0), "/"));
            break;
        }
    /* A question that is closed by the program takes all with it. */
    CHECK(tt_close(question) == 0 && !is_answered());
}

static void check_lists(void)
{
    static const char *const mounted[] = {"/", "/media/data", "/run/media/me/USB STICK",
                                          "/mnt/nas"};
    static const char *const places[] = {"/home/me", "/home/me/Desktop", "/srv/jobs"};
    char *list = tti_mounts_in("/dev/sda2 / ext4 rw 0 0\nproc /proc proc rw 0 0\n"
                               "sysfs /sys sysfs rw 0 0\ncgroup2 /sys/fs/cgroup cgroup2 rw 0 0\n"
                               "tmpfs /run tmpfs rw 0 0\n/dev/sda1 /boot vfat rw 0 0\n"
                               "/dev/sdb1 /media/data ext4 rw 0 0\n"
                               "/dev/sdc1 /run/media/me/USB\\040STICK vfat rw 0 0\n"
                               "/dev/loop3 /snap/x/12 squashfs ro 0 0\n"
                               "nas:/all /mnt/nas nfs4 rw 0 0\n"
                               "/dev/sdb1 /media/data ext4 rw 0 0\nbroken\n\n/dev/x");

    CHECK(is_list(list, mounted, 4));
    CHECK(strcmp(tti_mount_of(list, "/media/data/x"), "/media/data") == 0);
    CHECK(strcmp(tti_mount_of(list, "/media/database"), "/") == 0);
    free(list);
    list = tti_mounts_in("");
    CHECK(is_list(list, NULL, 0));
    free(list);
    list = tti_places_in("# a comment\nXDG_DESKTOP_DIR=\"$HOME/Desktop\"\nXDG_X_DIR=\"/srv/jobs/\"\n"
                         "XDG_MUSIC_DIR=\"$HOME/\"\nXDG_BROKEN=\"\nXDG_WRONG=\"relative\"\nXDG_",
                         "/home/me");
    CHECK(is_list(list, places, 3));
    free(list);
    setenv("HOME", "/home/me//", 1);
    list = tti_home();
    CHECK(is_list(list, (const char *const[]){"/home/me"}, 1));
    free(list);
}

static void make_tree(void)
{
    const char *tmp = getenv("TMPDIR");
    FILE *file;

    snprintf(root, sizeof root, "%s/twotone-XXXXXX", tmp == NULL ? "/tmp" : tmp);
    CHECK(mkdtemp(root) != NULL);
    CHECK(mkdir(in_root(".hidden"), 0700) == 0 && mkdir(in_root("Kitchen"), 0700) == 0);
    CHECK(mkdir(in_root("archive"), 0700) == 0 && mkdir(in_root("archive/old"), 0700) == 0);
    make_file("edge.nc", 12000);
    make_file("Doors.NC", 1100000);
    make_file("bad\xFFname.nc", 0);
    make_file("snail.pbm", 10);
    CHECK(mkdir(in_root(".config"), 0700) == 0);
    file = fopen(in_root(".config/user-dirs.dirs"), "w");
    CHECK(file != NULL && fputs("XDG_X_DIR=\"$HOME/Kitchen\"\nXDG_Y_DIR=\"$HOME/gone\"\n", file) >= 0);
    fclose(file);
    CHECK(rename(in_root(".config"), in_root(".hidden/config")) == 0);
    setenv("HOME", root, 1);
    setenv("XDG_CONFIG_HOME", in_root(".hidden/config"), 1);
}

static void remove_tree(void)
{
    static const char *const files[] = {"edge.nc", "Doors.NC", "bad\xFFname.nc", "snail.pbm",
                                        ".hidden/config/user-dirs.dirs"};
    static const char *const folders[] = {".hidden/config", ".hidden", "Kitchen", "archive/old",
                                          "archive", "locked"};

    for (int i = 0; i < 5; i++)
        unlink(in_root(files[i]));
    for (int i = 0; i < 6; i++)
        rmdir(in_root(folders[i]));
    CHECK(rmdir(root) == 0);
}

int main(void)
{
    setenv("TT_SCALE", "1", 1);
    check_lists();
    make_tree();
    CHECK(tt_ask(1, "x", "x", "x", NULL, NULL) == TT_ERROR_NOT_STARTED);
    CHECK(tt_ask_file(1, TT_FILE_OPEN, "x", NULL, NULL) == TT_ERROR_NOT_STARTED);
    CHECK(tt_add_place("/") == TT_ERROR_NOT_STARTED);
    CHECK(tt_init(TT_API_1) == 0);
    window = tt_window("Questions", TT_COLOURS_2);
    tt_button(window, "Button");
    CHECK(tt_ask(window, "x", "x", "x", NULL, NULL) < 0); /* it is not shown yet */
    CHECK(tt_show(window) == 0);
    settle();
    check_messages();
    check_lines();
    check_opening();
    CHECK(mkdir(in_root("locked"), 0) == 0);
    check_names();
    check_strange_names();
    check_numbers();
    check_links();
    check_saving();
    check_new_folder();
    check_double_press();
    check_nowhere();
    check_line_for_folder();
    check_row_and_line();
    check_wake();
    check_last_folder();
    make_many();
    check_other_loop();
    check_fork();
    remove_many();
    check_near();
    check_quiet_places();
    check_folders();
    check_places();
    /* An open one when the program ends. */
    CHECK(tt_ask_file(window, TT_FILE_OPEN, "Open", in_root(""), NULL) > 0);
    tt_quit();
    remove_tree();
    return CHECK_RESULT();
}
