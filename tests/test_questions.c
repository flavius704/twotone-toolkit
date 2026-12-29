/* Questions: their answers, and the file chooser with a small tree of folders. */
#include "field.h"
#include "menu.h"
#include "places.h"
#include "redraw.h"
#include "rows.h"
#include "user.h"

#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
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
    static char paths[4][400];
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
static int message_of(int question)
{
    settle();
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (tti_windows[i].kind != 0 && tti_windows[i].owner == place_of(question))
            return tti_item_handle(tti_windows[i].item);
    return 0;
}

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
    click(part(question, TTI_BUTTON, 2));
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
        click(part(question, TTI_BUTTON, 2));
        CHECK(!is_answered());
    }
    key(question, TT_KEY_ESCAPE, 0);
    CHECK(is_answered() && answer.value == 0);
    settle();
    CHECK(tt_ask_file(window, TT_FILE_OPEN, "Open", "some/where", NULL) == TT_ERROR_VALUE);
    CHECK(tt_ask_file(window, 4, "Open", NULL, NULL) == TT_ERROR_VALUE);
    CHECK(tt_ask_file(0, TT_FILE_OPEN, "Open", NULL, NULL) == TT_ERROR_HANDLE);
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
    click(part(question, TTI_BUTTON, 2));
    CHECK(is_answered() && is_path(in_root("archive/new.nc")));
    settle();
}

static void check_folders(void)
{
    int question = tt_ask_file(window, TT_FILE_FOLDER, "Folder", in_root(""), NULL);

    CHECK(shows(question, "[ .hidden ]|[ archive ]|[ Kitchen ]|[ locked ]"));
    CHECK(part(question, TTI_FIELD, 1) == 0);
    press_row(question, "[ archive ]", 1);
    click(part(question, TTI_BUTTON, 2));
    CHECK(is_answered() && is_path(in_root("archive")));
    settle();
    /* Without a chosen row, it is the one that is open. */
    question = tt_ask_file(window, TT_FILE_FOLDER, "Folder", in_root("Kitchen/"), NULL);
    wait_for_rows(question);
    click(part(question, TTI_BUTTON, 2));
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
    /* A question that is closed by the program takes all with it. */
    CHECK(tt_close(question) == 0 && !is_answered());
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
    check_saving();
    check_folders();
    check_places();
    /* An open one when the program ends. */
    CHECK(tt_ask_file(window, TT_FILE_OPEN, "Open", in_root(""), NULL) > 0);
    tt_quit();
    remove_tree();
    return CHECK_RESULT();
}
