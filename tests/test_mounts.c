/* A disk that is put in and taken out while the file chooser is open.
 * It mounts, but only what is its own: start it with "unshare -rm". Then nobody else
 * sees these mounts, and no rights are needed.
 * Usage: test_mounts FOLDER, which is then seen at PLACE */
#define _DEFAULT_SOURCE /* for syscall() */
#define _FILE_OFFSET_BITS 64 /* as the library, or fstatat() is another one */
#include "places.h"
#include "rows.h"
#include "user.h"

#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

/* The list leaves out what is temporary, so it cannot be a folder in /tmp. */
#define PLACE "/mnt"

static int question;
static int places;

static int put_in(const char *folder)
{
    char command[1000];

    snprintf(command, sizeof command, "mount --bind '%s' " PLACE, folder);
    return system(command);
}

/* Waits until the list has this many rows. The kernel tells of it soon, but not at once. */
static int comes_to(int count)
{
    for (int i = 0; i < 100 && tt_count(places) != count; i++)
        tt_wait(&event, 100);
    return tt_count(places) == count;
}

static int says(const char *part)
{
    char text[300];

    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (tti_windows[i].kind != 0 && tti_windows[i].owner == place_of(question))
            for (int item = tti_windows[i].item; item >= 0; item = tti_item_after(item))
                if (tti_items[item].kind == TTI_LABEL &&
                    tt_text(tti_item_handle(item), text, sizeof text) > 0 &&
                    strstr(text, part) != NULL)
                    return 1;
    return 0;
}

static int table;

static void ask(int window, const char *start)
{
    question = tt_ask_file(window, TT_FILE_OPEN, "Open", start, "Parts (*.nc)");
    for (int at = tti_item_find(question); at >= 0; at = tti_item_after(at))
        if (tti_items[at].kind == TTI_TABLE)
            table = tti_item_handle(at);
}

static int shows(const char *name, const char *date_or_not)
{
    char text[300];

    for (int i = 0; i < tt_count(table); i++)
        if (tt_cell(table, i, 0, text, sizeof text) > 0 && strcmp(text, name) == 0)
            return (tt_cell(table, i, 2, text, sizeof text) > 0) == (date_or_not != NULL);
    return 0;
}

static void open_row(const char *name)
{
    char text[300];

    for (int i = 0; i < tt_count(table); i++)
        if (tt_cell(table, i, 0, text, sizeof text) > 0 && strcmp(text, name) == 0) {
            tt_set_value(table, i);
            tt_set_focus(table);
            key(question, TT_KEY_ENTER, 0);
            return;
        }
}

#ifdef SYS_newfstatat
/* A disk that takes its time. The thread of the file chooser asks with whole paths. */
static int delay_ms;

int fstatat(int folder, const char *path, struct stat *about, int flags)
{
    if (folder == AT_FDCWD && delay_ms > 0)
        poll(NULL, 0, delay_ms);
    return (int)syscall(SYS_newfstatat, folder, path, about, flags);
}

static void escape_message(void)
{
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (tti_windows[i].kind != 0 && tti_windows[i].owner == place_of(question)) {
            key(tti_item_handle(tti_windows[i].item), TT_KEY_ESCAPE, 0);
            return;
        }
}

static int is_answered_in(int ms)
{
    for (int i = 0; i < ms / 50; i++)
        if (tt_wait(&event, 50) > 0 && event.type == TT_EVENT_ANSWER)
            return 1;
    return 0;
}

/* The user sees what is being waited for, and can give it up. */
static void check_slow(int window, const char *folder)
{
    char command[700];
    char start[600];

    snprintf(command, sizeof command, ": > '%s/slow.nc'", folder);
    CHECK(system(command) == 0);
    snprintf(start, sizeof start, "%s/", folder);
    for (int i = 0; i < 3; i++) {
        delay_ms = 0;
        ask(window, start);
        for (int k = 0; k < 100 && !shows("slow.nc", ""); k++)
            tt_wait(&event, 100);
        delay_ms = i == 2 ? 0 : 600;
        open_row("slow.nc");
        if (i < 2)
            settle();
        CHECK(says("has not answered yet") == (i < 2));
        if (i == 0) {
            escape_message();
            CHECK(!is_answered_in(1000) && !says("has not answered yet"));
            tt_close(question);
        } else {
            CHECK(is_answered_in(2000) && event.item == question && event.value == 1);
        }
        event.type = 0;
        settle();
    }
    delay_ms = 0;
    snprintf(command, sizeof command, "rm '%s/slow.nc'", folder);
    CHECK(system(command) == 0);
}
#endif

/* Something that says it is a disk in a network. It is not asked before the user opens it:
 * so there is no date. */
static void check_distant(int window, const char *folder)
{
    char command[1500];
    char start[600];
    char path[600] = "";

    snprintf(command, sizeof command,
             "cd '%s' && rm -f way file near && mkdir -p nas own && mount -t tmpfs nas:/x nas && "
             "mkdir nas/in && : > nas/in/f.nc && ln -s nas/in way && ln -s nas/in/f.nc file && "
             "ln -s own near", folder);
    CHECK(system(command) == 0);
    snprintf(start, sizeof start, "%s/", folder);
    for (int i = 0; i < 2; i++) {
        ask(window, start);
        for (int k = 0; k < 100 && !shows("[ nas ]", NULL); k++)
            tt_wait(&event, 100);
        CHECK(shows("[ nas ]", NULL) && shows("way", NULL) && shows("file", NULL));
        CHECK(shows("[ own ]", "") && shows("[ near ]", ""));
        open_row(i == 0 ? "way" : "file");
        for (int k = 0; k < 100 && i == 0 && !shows("f.nc", ""); k++)
            tt_wait(&event, 100);
        if (i == 0) {
            CHECK(shows("f.nc", ""));
            open_row("f.nc");
        }
        for (int k = 0; k < 100 && event.type != TT_EVENT_ANSWER; k++)
            tt_wait(&event, 100);
        CHECK(event.type == TT_EVENT_ANSWER && event.value == 1);
        tt_answer(question, path, sizeof path);
        CHECK(strstr(path, i == 0 ? "/way/f.nc" : "/file") != NULL);
        event.type = 0;
        settle();
    }
    snprintf(command, sizeof command, "cd '%s' && umount nas && rm way file near", folder);
    CHECK(system(command) == 0);
}

int main(int count, char **arguments)
{
    int window;
    int before;
    int offset;
    int line = 0;
    char here[200] = "";
    char there[200] = "";

    if (count != 2)
        return 2;
    CHECK(tt_init(TT_API_1) == 0);
    window = tt_window("Mounts", 2);
    CHECK(tt_show(window) == 0);
    question = tt_ask_file(window, TT_FILE_OPEN, "Open", PLACE "/", NULL);
    CHECK(question > 0);
    for (int i = tti_item_find(question); i >= 0; i = tti_item_after(i))
        if (tti_items[i].kind == TTI_LIST)
            places = tti_item_handle(i);
    for (int i = 0; i < 5; i++)
        settle();
    before = tt_count(places);
    /* Somebody is looking around there. */
    tt_set_focus(places);
    key(question, TT_KEY_END, 0);
    tt_cell(places, tti_items[tti_item_find(places)].cursor, 0, here, sizeof here);
    tti_input_scroll_to(tti_item_find(places), 40);
    settle();
    offset = tti_items[tti_item_find(places)].offset;

    CHECK(put_in(arguments[1]) == 0);
    CHECK(comes_to(before + 1) && !says("removed"));
    /* A message about something that is on it. */
    for (int i = tti_item_find(question); i >= 0 && line == 0; i = tti_item_after(i))
        if (tti_items[i].kind == TTI_FIELD)
            line = tti_item_handle(i);
    tt_set_text(line, PLACE "/nothing");
    tt_set_focus(line);
    key(question, TT_KEY_ENTER, 0);
    for (int i = 0; i < 100 && !says("There is no"); i++)
        tt_wait(&event, 100);
    CHECK(says("There is no"));
    tt_cell(places, tti_items[tti_item_find(places)].cursor, 0, there, sizeof there);
    CHECK(strcmp(here, there) == 0);
    settle();
    CHECK(tti_items[tti_item_find(places)].offset == offset);
    CHECK(system("umount " PLACE) == 0);
    CHECK(comes_to(before));
    settle();
    /* The folder that is shown was on it. */
    CHECK(says("removed") && !says("There is no"));
    tt_close(question);
    settle();
    check_distant(window, arguments[1]);
#ifdef SYS_newfstatat
    check_slow(window, arguments[1]);
#endif
    tt_quit();
    return CHECK_RESULT();
}
