/* A disk that is put in and taken out while the file chooser is open.
 * It mounts, but only what is its own: start it with "unshare -rm". Then nobody else
 * sees these mounts, and no rights are needed.
 * Usage: test_mounts FOLDER, which is then seen at PLACE */
#include "places.h"
#include "rows.h"
#include "user.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

int main(int count, char **arguments)
{
    int window;
    int before;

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

    CHECK(put_in(arguments[1]) == 0);
    CHECK(comes_to(before + 1) && !says("removed"));
    CHECK(system("umount " PLACE) == 0);
    CHECK(comes_to(before));
    settle();
    CHECK(says("removed")); /* the folder that is shown was on it */
    tt_quit();
    return CHECK_RESULT();
}
