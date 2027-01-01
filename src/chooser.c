#include "chooser.h"
#include "compare.h"
#include "entries.h"
#include "event.h"
#include "field.h"
#include "folder.h"
#include "item.h"
#include "places.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

enum { NAME, SIZE, CHANGED, COLUMNS };
/* Why we are looking at a path, and what a message of ours was about. */
enum { TO_GO_THERE, TO_CHOOSE_IT, TO_MAKE_IT };
enum { SAID, REPLACE_IT, WAITING, NEW_NAME };

typedef struct {
    int name; /* where it begins in names */
    int is_folder;
    int64_t size, changed;
    int is_elsewhere; /* a link to a slow disk. It can be a folder or a file */
} entry;

struct tti_chooser {
    int what;
    int dialog, up, path, places, table, name, filter, hidden, make, cancel, confirm; /* or 0 */
    int message, message_means; /* a question of ours, or 0 */

    /* Names and paths are kept as the system has them: any bytes. Only what is shown is
     * repaired. */
    char *folder; /* without a '/' at its end, or "/" */
    char *wanted; /* the name of the row to choose when the folder has been read, or NULL */
    char *chosen; /* what we are looking at, and in the end the answer */
    char *filters;
    /* What we have put into the two fields, as the user sees it. As long as that stands
     * there, the real one is meant, and not what can be read of it. */
    char *folder_seen;
    char *offered, *offered_seen;

    entry *entries;
    int count, room;
    char *names;
    int names_used, names_room;
    int *rows;    /* which entry is in this row of the table */
    int row_count;
    int is_read;  /* the rows are those of the folder, and not a message */

    int list, look, mounted, placed; /* descriptors, or -1 */
    int look_means;
    int look_for_folder; /* the path ended with '/' */
    char bytes[32768];       /* what has come from the list, not yet understood */
    int bytes_used;

    char *user_places, *own_places, *mounts; /* what the rows at the left show */
    char *places_read; /* the next ones, not complete yet */
    int places_used;
};

/* These stay while the program runs. */
static char *own_places;
static char *last_folder;

/* ---- Texts ---- */

static char *joined(const char *first, const char *second, const char *third)
{
    char *text = malloc(strlen(first) + strlen(second) + strlen(third) + 1);

    if (text != NULL)
        tti_append(tti_append(tti_append(text, first), second), third);
    return text;
}

static char *in_folder(const char *folder, const char *name)
{
    return joined(folder, strcmp(folder, "/") == 0 ? "" : "/", name);
}

static const char *last_part(const char *path)
{
    const char *slash = strrchr(path, '/');

    return slash == NULL || slash[1] == '\0' ? path : slash + 1;
}

/* Takes out what leads nowhere: "//", "/./", "/x/.." and a '/' at the end. */
static void tidy_path(char *path)
{
    char *end = path;

    for (const char *at = path; *at != '\0';) {
        size_t length;
        while (*at == '/')
            at++;
        length = strcspn(at, "/");
        if (length == 2 && at[0] == '.' && at[1] == '.') {
            while (end > path && *--end != '/')
                ;
        } else if (length > 0 && !(length == 1 && at[0] == '.')) {
            *end++ = '/';
            memmove(end, at, length);
            end += length;
        }
        at += length;
    }
    if (end == path)
        *end++ = '/';
    *end = '\0';
}

/* The text of an item, or NULL. */
static char *text_of(int item)
{
    int length = tt_text(item, NULL, 0);
    char *text = length < 0 ? NULL : malloc((size_t)length + 1);

    if (text != NULL)
        tt_text(item, text, length + 1);
    return text;
}

/* What cannot be seen is a '?'. Otherwise two files could look the same. */
static void make_visible(char *text)
{
    char *to = text;

    tti_text_repair(text);
    while (*text != '\0') {
        const unsigned char *at = (const unsigned char *)text;
        int is_control = at[0] == 0xC2 && at[1] < 0xA0;
        int is_mark = at[0] == 0xEF && at[1] == 0xBB && at[2] == 0xBF;
        *to++ = is_control || is_mark ? '?' : *text;
        text += is_mark ? 3 : is_control ? 2 : 1;
    }
    *to = '\0';
}

static char *shown(const char *name)
{
    char *copy = tti_text_copy(name);

    if (copy != NULL)
        make_visible(copy);
    return copy;
}

static int set_shown(int item, const char *name)
{
    char *text = shown(name);
    int result = text == NULL ? TT_ERROR_MEMORY : tt_set_text(item, text);

    free(text);
    return result;
}

/* Takes the other one. */
static void replace(char **text, char *other)
{
    free(*text);
    *text = other;
}

/* Puts a name into the field. */
static void offer_name(tti_chooser *chooser, const char *name)
{
    if (chooser->name == 0)
        return;
    set_shown(chooser->name, name);
    replace(&chooser->offered, tti_text_copy(name));
    replace(&chooser->offered_seen, text_of(chooser->name));
}

static int is_same(const char *text, const char *other)
{
    return text != NULL && other != NULL && strcmp(text, other) == 0;
}

/* To the nearest one. A size can be anything, also the largest number there is. */
static int64_t in_units(int64_t size, int64_t unit)
{
    return size / unit + (size % unit >= unit - size % unit);
}

/* 12 KB, or 1,1 MB: at least two digits, so that sizes can be compared. */
static void write_size(int64_t size, char *text)
{
    static const char *const units[] = {" B", " KB", " MB", " GB", " TB", " PB", " EB"};
    int64_t unit = 1;
    int which = 0;
    int64_t tenths;

    text[0] = '\0';
    if (size < 0)
        return;
    while (which < 6 && in_units(size, unit) >= 1000) {
        unit *= 1000;
        which++;
    }
    tenths = unit == 1 ? 100 : in_units(size, unit / 10);
    if (tenths < 100)
        tti_number_write((int)tenths, 1, text);
    else
        tti_number_write((int)in_units(size, unit), 0, text);
    tti_append(text + strlen(text), units[which]);
}

static int is_same_day(const struct tm *a, const struct tm *b)
{
    return a->tm_year == b->tm_year && a->tm_yday == b->tm_yday;
}

static void write_date(int64_t seconds, char *text, size_t size)
{
    static const char *const months[] = {"January", "February", "March", "April", "May", "June",
                                         "July", "August", "September", "October", "November",
                                         "December"};
    time_t when = (time_t)seconds;
    time_t now = time(NULL);
    time_t before;
    struct tm day;
    struct tm today;
    struct tm yesterday;

    text[0] = '\0';
    if (seconds == TTI_NO_DATE || when != seconds || localtime_r(&when, &day) == NULL ||
        localtime_r(&now, &today) == NULL)
        return;
    yesterday = today;
    yesterday.tm_mday--;
    yesterday.tm_hour = 12; /* a day can have 23 or 25 hours */
    before = mktime(&yesterday);
    if (is_same_day(&day, &today))
        snprintf(text, size, "Today, %02d:%02d", day.tm_hour, day.tm_min);
    else if (localtime_r(&before, &yesterday) != NULL && is_same_day(&day, &yesterday))
        snprintf(text, size, "Yesterday");
    else if (day.tm_year == today.tm_year)
        snprintf(text, size, "%d %s", day.tm_mday, months[day.tm_mon]);
    else
        snprintf(text, size, "%d %s %lld", day.tm_mday, months[day.tm_mon],
                 (long long)day.tm_year + 1900);
}

/* ---- Filters ---- */

static char plain(char letter)
{
    return letter >= 'A' && letter <= 'Z' ? (char)(letter + 32) : letter;
}

/* '*' stands for anything, '?' for one byte. DOORS.NC is a *.nc, too. */
static int is_like(const char *name, const char *pattern, size_t length)
{
    const char *end = pattern + length;
    const char *star = NULL; /* after a mismatch, the last one takes one byte more */
    const char *from = name;

    while (*name != '\0') {
        if (pattern < end && *pattern == '*') {
            star = ++pattern;
            from = name;
        } else if (pattern < end && (*pattern == '?' || plain(*pattern) == plain(*name))) {
            pattern++;
            name++;
        } else if (star != NULL) {
            pattern = star;
            name = ++from;
        } else {
            return 0;
        }
    }
    while (pattern < end && *pattern == '*')
        pattern++;
    return pattern == end;
}

/* The patterns stand in the last brackets: "G-code (*.nc *.gcode)". Without any, all
 * files are meant. */
static int passes(const char *filter, size_t length, const char *name)
{
    size_t from = length;
    size_t to = length;

    while (to > 0 && filter[to - 1] != ')')
        to--;
    for (from = to; from > 0 && filter[from - 1] != '('; from--)
        ;
    if (to == 0 || from == 0)
        return 1;
    to--;
    while (from < to) {
        size_t size = 0;
        while (from + size < to && strchr(" ;,", filter[from + size]) == NULL)
            size++;
        if (size > 0 && is_like(name, filter + from, size))
            return 1;
        from += size + 1;
    }
    return 0;
}

static int is_wanted(const tti_chooser *chooser, const entry *entry)
{
    const char *name = chooser->names + entry->name;
    const char *filter = chooser->filters;
    int is_seen = 0;
    int chosen = 0;

    tt_value(chooser->hidden, &is_seen);
    if (name[0] == '.' && !is_seen)
        return 0;
    if (entry->is_folder || entry->is_elsewhere)
        return 1;
    if (chooser->what == TT_FILE_FOLDER)
        return 0;
    if (chooser->filter == 0)
        return 1;
    tt_value(chooser->filter, &chosen);
    for (; chosen > 0 && *filter != '\0'; chosen--)
        filter += strcspn(filter, "\n") + 1;
    return passes(filter, strcspn(filter, "\n"), name);
}

/* ---- The table ---- */

/* qsort() has no place for this. */
static const tti_chooser *sorting;
static tti_keys sorting_keys;
static int sorting_by, sorting_down;

static const char *name_in_row(const void *chooser, int row)
{
    const tti_chooser *of = chooser;

    return of->names + of->entries[of->rows[row]].name;
}

static int compare_rows(const void *a, const void *b)
{
    int row_a = *(const int *)a;
    int row_b = *(const int *)b;
    const entry *first = &sorting->entries[sorting->rows[row_a]];
    const entry *second = &sorting->entries[sorting->rows[row_b]];
    int by_name = tti_keys_compare(&sorting_keys, row_a, name_in_row(sorting, row_a), row_b,
                                   name_in_row(sorting, row_b));
    int result = by_name;

    if (first->is_folder != second->is_folder) /* folders are always above */
        return second->is_folder - first->is_folder;
    if (sorting_by == SIZE)
        result = (first->size > second->size) - (first->size < second->size);
    else if (sorting_by == CHANGED)
        result = (first->changed > second->changed) - (first->changed < second->changed);
    return result == 0 ? by_name : sorting_down ? -result : result;
}

static void sort_table(tti_chooser *chooser)
{
    int *order;

    if (!chooser->is_read || chooser->row_count == 0)
        return;
    order = malloc((size_t)chooser->row_count * sizeof *order);
    if (order == NULL)
        return; /* they stay as the system gave them */
    for (int i = 0; i < chooser->row_count; i++)
        order[i] = i;
    sorting = chooser;
    sorting_by = tt_sorted(chooser->table, &sorting_down);
    tti_keys_make(&sorting_keys, chooser->row_count, name_in_row, chooser, 1);
    qsort(order, (size_t)chooser->row_count, sizeof *order, compare_rows);
    tti_keys_free(&sorting_keys);
    tt_set_order(chooser->table, order, chooser->row_count);
    free(order);
}

/* One row that cannot be chosen says why there are no others. */
static void show_remark(tti_chooser *chooser, const char *text)
{
    char *copy = shown(text);

    chooser->is_read = 0;
    chooser->row_count = 0;
    tt_clear(chooser->table);
    if (copy != NULL && tt_add(chooser->table, copy) == 0)
        tt_set_entry_enabled(chooser->table, 0, 0);
    free(copy);
}

static int add_row(tti_chooser *chooser, int number)
{
    const entry *entry = &chooser->entries[number];
    const char *name = chooser->names + entry->name;
    char *text = entry->is_folder ? joined("[ ", name, " ]") : tti_text_copy(name);
    char size[TTI_NUMBER_SIZE + 4];
    char date[64];
    int row;

    if (text == NULL)
        return TT_ERROR_MEMORY;
    make_visible(text);
    row = tt_add(chooser->table, text);
    free(text);
    if (row < 0)
        return row;
    chooser->rows[row] = number;
    chooser->row_count = row + 1;
    write_size(entry->is_folder ? -1 : entry->size, size);
    write_date(entry->changed, date, sizeof date);
    if (tt_set_cell(chooser->table, row, SIZE, size) < 0 ||
        tt_set_cell(chooser->table, row, CHANGED, date) < 0)
        return TT_ERROR_MEMORY;
    return row;
}

/* Shows what the filter lets through. */
static void fill_table(tti_chooser *chooser)
{
    int *rows = realloc(chooser->rows, ((size_t)chooser->count + 1) * sizeof *rows);
    int choice = -1;

    if (rows == NULL) {
        show_remark(chooser, tt_error_text(TT_ERROR_MEMORY));
        return;
    }
    chooser->rows = rows;
    chooser->row_count = 0;
    chooser->is_read = 1;
    tt_clear(chooser->table);
    for (int i = 0; i < chooser->count; i++) {
        int row;
        if (!is_wanted(chooser, &chooser->entries[i]))
            continue;
        row = add_row(chooser, i);
        if (row == TT_ERROR_FULL)
            break; /* a million is enough to see that this is no way to find a file */
        if (row < 0) {
            show_remark(chooser, tt_error_text(row));
            return;
        }
        if (chooser->wanted != NULL &&
            strcmp(chooser->names + chooser->entries[i].name, chooser->wanted) == 0)
            choice = row;
    }
    sort_table(chooser);
    if (choice >= 0)
        tt_set_value(chooser->table, choice);
}

static void set_wanted(tti_chooser *chooser, const char *name)
{
    replace(&chooser->wanted, name == NULL ? NULL : tti_text_copy(name));
}

/* The entry that is chosen in the table, or NULL. */
static const entry *chosen_entry(const tti_chooser *chooser)
{
    int row = -1;

    tt_value(chooser->table, &row);
    return chooser->is_read && row >= 0 && row < chooser->row_count
               ? &chooser->entries[chooser->rows[row]]
               : NULL;
}

/* The filter, or whether hidden files are shown. The chosen row stays if it can. */
static void filter_changed(tti_chooser *chooser)
{
    const entry *entry = chosen_entry(chooser);

    if (!chooser->is_read)
        return;
    set_wanted(chooser, entry == NULL ? NULL : chooser->names + entry->name);
    fill_table(chooser);
    set_wanted(chooser, NULL);
}

/* ---- Reading a folder ---- */

static void stop_reading(int *descriptor)
{
    if (*descriptor < 0)
        return;
    tti_unwatch(*descriptor);
    tti_folder_stop(*descriptor);
    *descriptor = -1;
}

/* Takes a new descriptor, or an error. 0, or the error. */
static int start_reading(int *descriptor, int opened)
{
    int error;

    stop_reading(descriptor);
    if (opened < 0)
        return opened;
    *descriptor = opened;
    error = tti_watch(opened);
    if (error < 0)
        stop_reading(descriptor);
    return error < 0 ? error : 0;
}

static void show_unreadable(tti_chooser *chooser, const char *why)
{
    char *text = joined("This folder cannot be read: ", why, "");

    show_remark(chooser, text == NULL ? why : text);
    free(text);
}

/* Which row of the list at the left has this path? */
static const char *path_of_row(const tti_chooser *chooser, int row)
{
    const char *const lists[] = {chooser->user_places, chooser->own_places, chooser->mounts};
    int at = 0;

    for (int i = 0; i < 3; i++) {
        at += i != 1; /* a heading: "Places", "Mounted" */
        for (const char *path = NULL; (path = tti_next_path(lists[i], path)) != NULL; at++)
            if (at == row)
                return path;
    }
    return NULL;
}

/* The place that is open now has a frame. */
static void show_where(tti_chooser *chooser)
{
    int row = -1;
    const char *path;

    if (chooser->folder == NULL)
        return;
    tt_value(chooser->places, &row);
    path = path_of_row(chooser, row);
    if (path != NULL && strcmp(path, chooser->folder) == 0)
        return; /* a mount can be a place as well: the one that was pressed stays */
    for (row = tt_count(chooser->places) - 1; row >= 0; row--) {
        path = path_of_row(chooser, row);
        if (path != NULL && strcmp(path, chooser->folder) == 0)
            break;
    }
    tt_set_value(chooser->places, row);
}

/* Goes to this folder, and takes the path. */
static void open_folder(tti_chooser *chooser, char *path)
{
    int error;
    char *text;

    if (path == NULL)
        return;
    tidy_path(path);
    free(chooser->folder);
    chooser->folder = path;
    chooser->count = 0;
    chooser->names_used = 0;
    chooser->bytes_used = 0;
    text = in_folder(path, "");
    if (text != NULL)
        set_shown(chooser->path, text);
    free(text);
    replace(&chooser->folder_seen, text_of(chooser->path));
    tt_set_enabled(chooser->up, strcmp(path, "/") != 0);
    show_where(chooser);
    show_remark(chooser, "Reading\xE2\x80\xA6");
    error = start_reading(&chooser->list, tti_folder_list(path));
    if (error != 0)
        show_unreadable(chooser, tt_error_text(error));
}

static int keep_entry(tti_chooser *chooser, const tti_found *found, const char *name)
{
    if (chooser->count == chooser->room) {
        int room = chooser->room == 0 ? 256 : 2 * chooser->room;
        entry *larger = realloc(chooser->entries, (size_t)room * sizeof *larger);
        if (larger == NULL)
            return 0;
        chooser->entries = larger;
        chooser->room = room;
    }
    if (found->length >= chooser->names_room - chooser->names_used) {
        int room = 2 * chooser->names_room + 16384 + found->length;
        char *larger = chooser->names_room > 1 << 29 ? NULL
                                                     : realloc(chooser->names, (size_t)room);
        if (larger == NULL)
            return 0;
        chooser->names = larger;
        chooser->names_room = room;
    }
    memcpy(chooser->names + chooser->names_used, name, (size_t)found->length);
    chooser->names[chooser->names_used + found->length] = '\0';
    chooser->entries[chooser->count++] =
        (entry){chooser->names_used, found->kind == TTI_IS_FOLDER, found->size, found->changed,
                found->kind == TTI_IS_ELSEWHERE};
    chooser->names_used += found->length + 1;
    return 1;
}

/* Understands all that has come completely. 0 if there is nothing more to wait for. */
static int take_entries(tti_chooser *chooser)
{
    int at = 0;

    while (chooser->bytes_used - at >= (int)sizeof(tti_found)) {
        tti_found found;
        memcpy(&found, chooser->bytes + at, sizeof found);
        if (chooser->bytes_used - at - (int)sizeof found < found.length)
            break;
        if (found.kind == TTI_IS_UNREADABLE) {
            show_unreadable(chooser, strerror(found.error));
            return 0;
        }
        if (!keep_entry(chooser, &found, chooser->bytes + at + sizeof found)) {
            show_unreadable(chooser, tt_error_text(TT_ERROR_MEMORY));
            return 0;
        }
        at += (int)sizeof found + found.length;
    }
    chooser->bytes_used -= at;
    memmove(chooser->bytes, chooser->bytes + at, (size_t)chooser->bytes_used);
    return 1;
}

static void read_list(tti_chooser *chooser)
{
    enum { AT_ONCE = 16 }; /* parts; the window has to stay alive as well */

    for (int i = 0; i < AT_ONCE; i++) {
        ssize_t count = read(chooser->list, chooser->bytes + chooser->bytes_used,
                             sizeof chooser->bytes - (size_t)chooser->bytes_used);
        if (count < 0 && errno == EINTR)
            continue;
        if (count < 0 && errno == EAGAIN)
            return;
        if (count <= 0) {
            stop_reading(&chooser->list);
            fill_table(chooser);
            set_wanted(chooser, NULL);
            return;
        }
        chooser->bytes_used += (int)count;
        if (!take_entries(chooser)) {
            stop_reading(&chooser->list);
            return;
        }
    }
}

/* ---- Places and mounts ---- */

/* Each place has to have its row, so a text that failed is an empty one. */
static void add_place(tti_chooser *chooser, const char *name)
{
    char *text = shown(name);

    if (text == NULL || tt_add(chooser->places, text) < 0)
        tt_add(chooser->places, "");
    free(text);
}

static void add_heading(tti_chooser *chooser, const char *text)
{
    tt_set_entry_heading(chooser->places, tt_add(chooser->places, text), 1);
}

/* The rows have to be those of path_of_row(). */
static void fill_places(tti_chooser *chooser)
{
    enum { SHORT = 14 };
    const char *path = NULL;

    tt_clear(chooser->places);
    add_heading(chooser, "Places");
    while ((path = tti_next_path(chooser->user_places, path)) != NULL)
        add_place(chooser, path == chooser->user_places ? "Home" : last_part(path));
    while ((path = tti_next_path(chooser->own_places, path)) != NULL)
        add_place(chooser, last_part(path));
    if (tti_next_path(chooser->mounts, NULL) != NULL)
        add_heading(chooser, "Mounted");
    while ((path = tti_next_path(chooser->mounts, path)) != NULL)
        add_place(chooser, strlen(path) <= SHORT ? path : last_part(path));
}

/* Takes the new lists. Who is looking around there stays at the same place: disks come and
 * go without the user, too. */
static void show_places(tti_chooser *chooser, char *user_places, char *mounts)
{
    tti_item *list = &tti_items[tti_item_find(chooser->places)];
    const char *path = path_of_row(chooser, list->cursor);
    char *before = path == NULL ? NULL : tti_text_copy(path);
    int offset = list->offset;
    int is_first = list->entries->count == 0;

    if (user_places != chooser->user_places)
        replace(&chooser->user_places, user_places);
    if (mounts != chooser->mounts)
        replace(&chooser->mounts, mounts);
    fill_places(chooser);
    show_where(chooser);
    for (int row = tt_count(chooser->places) - 1; row >= 0 && before != NULL; row--)
        if (is_same(path_of_row(chooser, row), before))
            list->cursor = row;
    if (!is_first) {
        list->offset = offset;
        list->entries->wanted = -1;
    }
    free(before);
}

/* The thread has found out which folders of the user there are. */
static void read_places(tti_chooser *chooser)
{
    enum { PART = 4096 };
    char *larger = realloc(chooser->places_read, (size_t)chooser->places_used + PART);
    ssize_t count = 0;

    if (larger != NULL) {
        chooser->places_read = larger;
        count = read(chooser->placed, larger + chooser->places_used, PART);
        if (count < 0 && (errno == EINTR || errno == EAGAIN))
            return;
        chooser->places_used += count > 0 ? (int)count : 0;
        if (count > 0)
            return;
    }
    stop_reading(&chooser->placed);
    /* The last byte is the end of the list. */
    if (larger == NULL || chooser->places_used < 2 || larger[chooser->places_used - 1] != '\0')
        return;
    chooser->places_read = NULL;
    show_places(chooser, larger, chooser->mounts);
}

static void say(tti_chooser *chooser, int means, const char *before, const char *name,
                const char *after)
{
    char *visible = shown(name);
    char *text = visible == NULL ? NULL : joined(before, visible, after);
    const char *button = means == REPLACE_IT ? "Replace" : means == WAITING ? "Cancel" : "OK";

    /* Without memory for the text there will be none for the window. Then there is no message
     * that somebody could wait for. */
    chooser->message = text == NULL ? TT_ERROR_MEMORY
                                    : tt_ask(chooser->dialog, "Message", text, button,
                                             means == REPLACE_IT ? "Cancel" : NULL, NULL);
    chooser->message_means = means;
    free(text);
    free(visible);
}

static void go_home(tti_chooser *chooser)
{
    const char *home = tti_next_path(chooser->user_places, NULL);

    open_folder(chooser, tti_text_copy(home == NULL ? "/" : home));
}

static char *mounts_now(void)
{
    char *text = tti_mounts_text();
    char *mounts = text == NULL ? NULL : tti_mounts_in(text);

    free(text);
    return mounts;
}

/* Something was mounted or removed, perhaps. */
static void look_at_mounts(tti_chooser *chooser)
{
    char *now = mounts_now();
    const char *mount = tti_mount_of(chooser->mounts, chooser->folder);
    char *gone = now == NULL || !tti_has_path(chooser->mounts, mount) || tti_has_path(now, mount)
                     ? NULL
                     : tti_text_copy(mount);

    show_places(chooser, chooser->user_places, now);
    if (gone == NULL)
        return;
    stop_reading(&chooser->look);
    go_home(chooser);
    if (chooser->message != 0) /* it is about something that is not there any more */
        tt_close(chooser->message);
    say(chooser, SAID, "\"", last_part(gone), "\" was removed.");
    free(gone);
}

static void read_mounted(tti_chooser *chooser)
{
    char bytes[64];
    ssize_t count = read(chooser->mounted, bytes, sizeof bytes);

    if (count > 0)
        look_at_mounts(chooser);
    else if (count == 0 || (errno != EINTR && errno != EAGAIN))
        stop_reading(&chooser->mounted);
}

void tti_chooser_focused(tti_chooser *chooser)
{
    if (chooser->mounted < 0) /* this system does not tell us when something changes */
        look_at_mounts(chooser);
}

/* ---- Choosing ---- */

/* Waits for the thread, that looks at a path or makes it. The answer is for looked().
 * Takes the path. */
static void wait_for(tti_chooser *chooser, char *path, int means, int descriptor)
{
    enum { SOON_MS = 100 }; /* nobody notices that */
    int error = start_reading(&chooser->look, descriptor);

    replace(&chooser->chosen, path);
    chooser->look_means = means;
    if (error != 0)
        say(chooser, SAID, "", tt_error_text(error), ".");
    else if (!tti_can_read_soon(chooser->look, SOON_MS))
        say(chooser, WAITING, "\"", last_part(path), "\" has not answered yet.");
}

/* Asks what is there. Takes the path. */
static void look_at(tti_chooser *chooser, char *path, int means)
{
    if (path == NULL)
        return;
    /* First tidied: "link/.." is not the same for the system, and what we have looked at
     * has to be what we go to. */
    chooser->look_for_folder = path[0] != '\0' && path[strlen(path) - 1] == '/';
    tidy_path(path);
    wait_for(chooser, path, means, tti_folder_look(path));
}

/* What the user typed: a whole path, one that begins at Home, or a name in this folder. */
static char *path_from(const tti_chooser *chooser, const char *typed)
{
    const char *home = tti_next_path(chooser->user_places, NULL);

    if (typed[0] == '/')
        return tti_text_copy(typed);
    if (typed[0] == '~' && (typed[1] == '/' || typed[1] == '\0') && home != NULL)
        return joined(home, typed + 1, "");
    return in_folder(chooser->folder, typed);
}

static void take_path(tti_chooser *chooser)
{
    char *typed = text_of(chooser->path);

    if (typed != NULL)
        look_at(chooser, is_same(typed, chooser->folder_seen) ? tti_text_copy(chooser->folder)
                                                              : path_from(chooser, typed),
                TO_GO_THERE);
    free(typed);
}

/* Something in the table that is no file, as far as we know. */
static void open_entry(tti_chooser *chooser, const entry *entry)
{
    char *path = in_folder(chooser->folder, chooser->names + entry->name);

    if (entry->is_elsewhere) {
        look_at(chooser, path, chooser->what == TT_FILE_OPEN ? TO_CHOOSE_IT : TO_GO_THERE);
        return;
    }
    set_wanted(chooser, NULL);
    open_folder(chooser, path);
}

/* Where the user probably goes on. */
static void focus_first(tti_chooser *chooser)
{
    tt_set_focus(chooser->what == TT_FILE_SAVE ? chooser->name : chooser->table);
}

/* Has the user typed another folder, and not gone there yet? */
static int is_going_elsewhere(const tti_chooser *chooser)
{
    char *typed = text_of(chooser->path);
    int result = typed != NULL && !is_same(typed, chooser->folder_seen);

    free(typed);
    return result;
}

/* ---- A new folder ---- */

static void ask_for_name(tti_chooser *chooser)
{
    chooser->message = tt_ask_line(chooser->dialog, "Name of the new folder", "");
    chooser->message_means = NEW_NAME;
}

/* In the folder that is shown. So the line for the folder has to say the same. */
static void begin_folder(tti_chooser *chooser)
{
    if (is_going_elsewhere(chooser))
        take_path(chooser);
    else
        ask_for_name(chooser);
}

static void make_folder(tti_chooser *chooser, int question)
{
    int length = tt_answer(question, NULL, 0);
    char *name = length <= 0 ? NULL : malloc((size_t)length + 1);
    char *path;

    if (name == NULL)
        return; /* without a name, there is nothing to do */
    tt_answer(question, name, length + 1);
    path = strchr(name, '/') == NULL ? in_folder(chooser->folder, name) : NULL;
    if (path != NULL)
        wait_for(chooser, path, TO_MAKE_IT, tti_folder_make(path));
    else
        say(chooser, SAID, "\"", name, "\" cannot be a name: there is a \"/\" in it.");
    free(name);
}

/* The user wants to put something there. */
static void made(tti_chooser *chooser, const tti_found *found)
{
    const char *path = chooser->chosen;

    if (found->kind == TTI_IS_FOLDER) {
        set_wanted(chooser, NULL);
        open_folder(chooser, tti_text_copy(path));
        focus_first(chooser);
    } else if (found->error == EEXIST) {
        say(chooser, SAID, "There is a \"", last_part(path), "\" already.");
    } else {
        say(chooser, SAID, "The folder cannot be made: ", strerror(found->error), ".");
    }
}

/* ---- What was chosen ---- */

/* The button at the lower right. */
static void take_chosen(tti_chooser *chooser)
{
    const entry *entry = chosen_entry(chooser);
    char *typed = chooser->name == 0 ? NULL : text_of(chooser->name);
    const char *name = entry == NULL ? NULL : chooser->names + entry->name;

    if (chooser->what == TT_FILE_FOLDER)
        look_at(chooser, name == NULL ? tti_text_copy(chooser->folder)
                                      : in_folder(chooser->folder, name),
                TO_CHOOSE_IT);
    else if (typed != NULL && typed[0] != '\0')
        look_at(chooser, chooser->offered != NULL && is_same(typed, chooser->offered_seen)
                             ? in_folder(chooser->folder, chooser->offered)
                             : path_from(chooser, typed),
                TO_CHOOSE_IT);
    else if (entry != NULL && (entry->is_folder || entry->is_elsewhere))
        open_entry(chooser, entry);
    else
        tt_set_focus(chooser->name);
    free(typed);
}

/* The button, or Enter in the line for the name. */
static void confirm(tti_chooser *chooser)
{
    if (is_going_elsewhere(chooser))
        take_path(chooser); /* first show what is there */
    else
        take_chosen(chooser);
}

/* The next question begins in the same folder. */
static int choose(tti_chooser *chooser)
{
    char *folder = tti_text_copy(chooser->chosen);
    char *slash = folder == NULL ? NULL : strrchr(folder, '/');

    if (slash != NULL && chooser->what != TT_FILE_FOLDER)
        slash[slash == folder] = '\0';
    if (folder != NULL)
        replace(&last_folder, folder);
    return TTI_CHOSEN_ONE;
}

/* A file was named in the line for the folder: goes to its folder. */
static void go_to_file(tti_chooser *chooser)
{
    char *path = tti_text_copy(chooser->chosen);
    char *slash;

    if (path == NULL)
        return;
    slash = strrchr(path, '/');
    set_wanted(chooser, slash + 1);
    offer_name(chooser, slash + 1);
    slash[slash == path] = '\0';
    open_folder(chooser, path);
}

/* There is no file, and that is said. For saving, only the folder has to be there. */
static void say_nothing_there(tti_chooser *chooser, int kind)
{
    char *path = tti_text_copy(chooser->chosen);
    char *slash = path == NULL ? NULL : strrchr(path, '/');
    int is_folder_meant = chooser->what == TT_FILE_SAVE && chooser->look_means == TO_CHOOSE_IT;

    if (slash == NULL)
        return;
    if (is_folder_meant && kind == TTI_IS_NOWHERE && !chooser->look_for_folder)
        slash[slash == path] = '\0';
    say(chooser, SAID, is_folder_meant ? "There is no folder \"" : "There is no \"", path, "\".");
    free(path);
}

/* We know now what is at the path. */
static int looked(tti_chooser *chooser)
{
    tti_found found;
    ssize_t count = read(chooser->look, &found, sizeof found);
    const char *path = chooser->chosen;

    if (count < 0 && (errno == EINTR || errno == EAGAIN))
        return TTI_NOT_YET;
    stop_reading(&chooser->look);
    if (chooser->message != 0) { /* that we are waiting */
        tt_close(chooser->message);
        chooser->message = 0;
    }
    if (count != (ssize_t)sizeof found)
        return TTI_NOT_YET;
    if (chooser->look_means == TO_MAKE_IT) {
        made(chooser, &found);
    } else if (found.kind == TTI_IS_UNREADABLE) {
        say(chooser, SAID, "This cannot be opened: ", strerror(found.error), ".");
    } else if (found.kind == TTI_IS_FOLDER) {
        if (chooser->what == TT_FILE_FOLDER && chooser->look_means == TO_CHOOSE_IT)
            return choose(chooser);
        if (chooser->name != 0 && chooser->look_means == TO_CHOOSE_IT)
            tt_set_text(chooser->name, "");
        set_wanted(chooser, NULL);
        open_folder(chooser, tti_text_copy(path));
    } else if (found.kind == TTI_IS_NOTHING && chooser->what == TT_FILE_SAVE &&
               chooser->look_means == TO_CHOOSE_IT && !chooser->look_for_folder) {
        return choose(chooser);
    } else if (found.kind != TTI_IS_FILE) {
        say_nothing_there(chooser, found.kind);
    } else if (chooser->what == TT_FILE_FOLDER || chooser->look_for_folder) {
        say(chooser, SAID, "\"", last_part(path), "\" is not a folder.");
    } else if (chooser->look_means == TO_GO_THERE) {
        go_to_file(chooser);
    } else if (chooser->what == TT_FILE_SAVE) {
        say(chooser, REPLACE_IT, "There is a file \"", last_part(path),
            "\" already. If you replace it, what is in it now is lost.");
    } else {
        return choose(chooser);
    }
    return TTI_NOT_YET;
}

/* ---- Events ---- */

static void go_up(tti_chooser *chooser)
{
    char *path = tti_text_copy(chooser->folder);
    char *slash = path == NULL ? NULL : strrchr(path, '/');

    if (slash == NULL)
        return;
    set_wanted(chooser, slash + 1); /* where the user came from */
    slash[slash == path] = '\0';
    open_folder(chooser, path);
}

static void row_changed(tti_chooser *chooser)
{
    const entry *entry = chosen_entry(chooser);

    if (entry == NULL || chooser->name == 0)
        return;
    if (!entry->is_folder && !entry->is_elsewhere)
        offer_name(chooser, chooser->names + entry->name);
    else if (chooser->what == TT_FILE_OPEN) /* a name to save as stays */
        tt_set_text(chooser->name, "");
}

static void changed(tti_chooser *chooser, int item)
{
    if (item == chooser->places) {
        int row = -1;
        const char *path;
        tt_value(item, &row);
        path = path_of_row(chooser, row);
        set_wanted(chooser, NULL);
        if (path != NULL)
            open_folder(chooser, tti_text_copy(path));
    } else if (item == chooser->table) {
        row_changed(chooser);
    } else if (item == chooser->filter || item == chooser->hidden) {
        filter_changed(chooser);
    }
}

static void activated(tti_chooser *chooser, int item)
{
    const entry *entry = chosen_entry(chooser);

    if (item == chooser->path) {
        take_path(chooser);
    } else if (item == chooser->table && entry != NULL &&
               (entry->is_folder || entry->is_elsewhere)) {
        open_entry(chooser, entry);
    } else if (item == chooser->table && entry != NULL) {
        row_changed(chooser);
        take_chosen(chooser);
    } else if (item == chooser->name) {
        confirm(chooser);
    }
}

int tti_chooser_event(tti_chooser *chooser, const tt_event *event)
{
    switch (event->type) {
    case TT_EVENT_CLOSE: return TTI_GIVEN_UP;
    case TT_EVENT_DESCRIPTOR:
        if (event->fd == chooser->look)
            return looked(chooser);
        if (event->fd == chooser->list)
            read_list(chooser);
        else if (event->fd == chooser->placed)
            read_places(chooser);
        else
            read_mounted(chooser);
        return TTI_NOT_YET;
    case TT_EVENT_ANSWER:
        chooser->message = 0;
        if (chooser->message_means == WAITING)
            stop_reading(&chooser->look);
        if (chooser->message_means == NEW_NAME && event->value == 1)
            make_folder(chooser, event->item);
        return chooser->message_means == REPLACE_IT && event->value == 1 ? choose(chooser)
                                                                         : TTI_NOT_YET;
    case TT_EVENT_SORT: sort_table(chooser); return TTI_NOT_YET;
    default: break;
    }
    /* Older than the message, such as the second of two quick clicks. Another message must
     * not come now. */
    if (chooser->message > 0 &&
        (event->type == TT_EVENT_PRESS || event->type == TT_EVENT_ACTIVATE))
        return TTI_NOT_YET;
    /* The user has gone on: what we were looking at does not matter any more. */
    stop_reading(&chooser->look);
    if (event->type == TT_EVENT_CHANGE)
        changed(chooser, event->item);
    else if (event->type == TT_EVENT_ACTIVATE)
        activated(chooser, event->item);
    else if (event->type == TT_EVENT_PRESS && event->item == chooser->cancel)
        return TTI_GIVEN_UP;
    else if (event->type == TT_EVENT_PRESS && event->item == chooser->up)
        go_up(chooser);
    else if (event->type == TT_EVENT_PRESS && event->item == chooser->make)
        begin_folder(chooser);
    else if (event->type == TT_EVENT_PRESS && event->item == chooser->confirm)
        confirm(chooser);
    return TTI_NOT_YET;
}

int tti_chooser_reads(const tti_chooser *chooser, int fd)
{
    return fd >= 0 && (fd == chooser->list || fd == chooser->look || fd == chooser->mounted ||
                       fd == chooser->placed);
}

int tti_chooser_dialog(const tti_chooser *chooser) { return chooser->dialog; }
int tti_chooser_message(const tti_chooser *chooser) { return chooser->message; }
const char *tti_chooser_path(const tti_chooser *chooser)
{
    return chooser->chosen == NULL ? "" : chooser->chosen;
}

/* ---- Making it ---- */

/* Every call gives the next one something to stand on, and a wrong handle is noticed
 * there. So it is enough to look at the last ones. */
static int make_upper(tti_chooser *chooser)
{
    int line = tt_grid(chooser->dialog, 2);
    int middle = tt_grid(chooser->dialog, 2);

    chooser->up = tt_button(line, "Up");
    chooser->path = tt_field(line, "");
    chooser->places = tt_list(middle);
    chooser->table = tt_table(middle, COLUMNS);
    if (chooser->path < 0 || chooser->table < 0)
        return TT_ERROR_MEMORY;
    tt_set_key(chooser->up, TT_KEY_BACKSPACE, 0);
    tt_set_key(chooser->up, TT_KEY_UP, TT_ALT);
    tt_weight(chooser->path, 1, 0);
    tt_weight(middle, 1, 1);
    tt_set_size(chooser->places, 208, 0);
    tt_weight(chooser->places, 0, 1);
    tt_set_careful(chooser->places, 1);
    tt_set_optional(chooser->places, 1);
    tt_set_size(chooser->table, 400, 200);
    tt_weight(chooser->table, 1, 1);
    tt_set_column(chooser->table, NAME, "Name", TT_COLUMN_SORT_OWN);
    tt_set_column(chooser->table, SIZE, "Size", TT_COLUMN_SORT_OWN | TT_COLUMN_RIGHT);
    tt_set_column(chooser->table, CHANGED, "Changed", TT_COLUMN_SORT_OWN);
    return tt_sort(chooser->table, NAME, 0);
}

static int make_name(tti_chooser *chooser)
{
    int line = tt_grid(chooser->dialog, chooser->filters[0] == '\0' ? 2 : 3);
    const char *at = chooser->filters;

    tt_label(line, "Name");
    chooser->name = tt_field(line, "");
    if (chooser->name < 0)
        return TT_ERROR_MEMORY;
    tt_weight(chooser->name, 1, 0);
    if (at[0] == '\0')
        return 0;
    chooser->filter = tt_dropdown(line);
    while (*at != '\0' && chooser->filter > 0) {
        size_t length = strcspn(at, "\n");
        char *text = tti_text_copy(at);
        int result = text == NULL ? TT_ERROR_MEMORY : 0;
        if (text != NULL) {
            text[length] = '\0';
            result = tt_add(chooser->filter, text);
        }
        free(text);
        if (result < 0)
            return result;
        at += length + (at[length] == '\n');
    }
    return chooser->filter < 0 ? chooser->filter : tt_set_value(chooser->filter, 0);
}

static int make_buttons(tti_chooser *chooser)
{
    static const char *const names[] = {"", "Open", "Save", "Choose"};
    int line = tt_grid(chooser->dialog, 4);

    chooser->make = tt_button(line, "New folder"); /* away from those that end the dialog */
    chooser->hidden = tt_check(line, "Show hidden files");
    chooser->cancel = tt_button(line, "Cancel");
    chooser->confirm = tt_button(line, names[chooser->what]);
    if (chooser->confirm < 0)
        return TT_ERROR_MEMORY;
    tt_weight(chooser->make, 0, 0);
    return tt_weight(chooser->hidden, 1, 0);
}

/* A folder ends with a '/'. The last part of anything else is a name. */
static char *folder_of(tti_chooser *chooser, const char *start)
{
    const char *slash = start == NULL ? NULL : strrchr(start, '/');
    const char *home = tti_next_path(chooser->user_places, NULL);
    char *folder;

    if (start != NULL)
        set_wanted(chooser, slash == NULL ? start : slash + 1);
    if (slash == NULL)
        return tti_text_copy(last_folder != NULL ? last_folder : home != NULL ? home : "/");
    folder = tti_text_copy(start);
    if (folder != NULL)
        folder[slash - start + 1] = '\0';
    return folder;
}

/* Of a list of paths, or of one path. NULL if it is NULL. */
static char *copy_list(const char *list)
{
    size_t length = 1;
    char *copy;

    for (const char *path = NULL; (path = tti_next_path(list, path)) != NULL;)
        length += strlen(path) + 1;
    copy = list == NULL ? NULL : malloc(length);
    if (copy != NULL)
        memcpy(copy, list, length);
    return copy;
}

/* The list at the left. */
static int find_places(tti_chooser *chooser)
{
    enum { PATIENCE = 100 }; /* milliseconds */
    char *home = tti_home();
    char *file = home == NULL ? NULL : tti_config_file(home, "/user-dirs.dirs");
    char *own = copy_list(own_places);
    char *user_places = copy_list(home);
    int error = user_places == NULL ? TT_ERROR_MEMORY : 0;
    char *text;

    /* First this, so that nothing is missed. If the system does not tell, we look each time
     * when the window gets the keyboard. */
    start_reading(&chooser->mounted, tti_folder_watch_mounts());
    text = tti_mounts_text();
    chooser->own_places = own;
    if (file != NULL)
        start_reading(&chooser->placed, tti_folder_places(home, file, text == NULL ? "" : text));
    show_places(chooser, user_places, text == NULL ? NULL : tti_mounts_in(text));
    free(text);
    free(file);
    free(home);
    /* Mostly they are there at once, and then nothing has to move in the open window. */
    while (chooser->placed >= 0 && tti_can_read_soon(chooser->placed, PATIENCE))
        read_places(chooser);
    return error;
}

static int make(tti_chooser *chooser, int window, const char *title, const char *start)
{
    enum { WIDTH = 860, HEIGHT = 540 };
    char *folder;
    int error;

    chooser->dialog = tt_dialog(window, title);
    if (chooser->dialog < 0)
        return chooser->dialog;
    error = make_upper(chooser);
    if (error >= 0 && chooser->what != TT_FILE_FOLDER)
        error = make_name(chooser);
    if (error >= 0)
        error = make_buttons(chooser);
    if (error < 0)
        return error;
    tt_set_value(chooser->hidden, 1);
    error = find_places(chooser);
    if (error < 0)
        return error;
    folder = folder_of(chooser, start);
    if (folder == NULL)
        return TT_ERROR_MEMORY;
    if (chooser->wanted != NULL)
        offer_name(chooser, chooser->wanted);
    open_folder(chooser, folder);
    tt_set_size(chooser->dialog, WIDTH, HEIGHT);
    focus_first(chooser);
    return tt_show(chooser->dialog);
}

int tti_chooser_open(tti_chooser **result, int window, int what, const char *title,
                     const char *start, const char *filters)
{
    tti_chooser *chooser;
    int error;

    /* Whose folder should the rest be in? */
    if (start != NULL && start[0] != '/' && strchr(start, '/') != NULL)
        return TT_ERROR_VALUE;
    chooser = calloc(1, sizeof *chooser);
    if (chooser == NULL)
        return TT_ERROR_MEMORY;
    chooser->what = what;
    chooser->list = chooser->look = chooser->mounted = chooser->placed = -1;
    chooser->filters = tti_text_copy(filters == NULL ? "" : filters);
    error = chooser->filters == NULL ? TT_ERROR_MEMORY : make(chooser, window, title, start);
    if (error >= 0) {
        *result = chooser;
        return 0;
    }
    if (chooser->dialog > 0)
        tt_close(chooser->dialog);
    tti_chooser_free(chooser);
    return error;
}

void tti_chooser_free(tti_chooser *chooser)
{
    stop_reading(&chooser->list);
    stop_reading(&chooser->look);
    stop_reading(&chooser->mounted);
    stop_reading(&chooser->placed);
    free(chooser->folder);
    free(chooser->folder_seen);
    free(chooser->offered);
    free(chooser->offered_seen);
    free(chooser->wanted);
    free(chooser->chosen);
    free(chooser->filters);
    free(chooser->entries);
    free(chooser->names);
    free(chooser->rows);
    free(chooser->user_places);
    free(chooser->own_places);
    free(chooser->places_read);
    free(chooser->mounts);
    free(chooser);
}

/* The list ends with an empty path. */
int tti_chooser_add_place(const char *path)
{
    size_t used = 0;
    char *copy = tti_text_copy(path);
    char *larger;

    if (copy == NULL)
        return TT_ERROR_MEMORY;
    tidy_path(copy);
    if (own_places != NULL && tti_has_path(own_places, copy)) {
        free(copy);
        return 0;
    }
    for (const char *at = NULL; (at = tti_next_path(own_places, at)) != NULL;)
        used += strlen(at) + 1;
    larger = realloc(own_places, used + strlen(copy) + 2);
    if (larger != NULL) {
        *(tti_append(larger + used, copy) + 1) = '\0';
        own_places = larger;
    }
    free(copy);
    return larger == NULL ? TT_ERROR_MEMORY : 0;
}

void tti_chooser_stop(void)
{
    free(own_places);
    free(last_folder);
    own_places = last_folder = NULL;
}
