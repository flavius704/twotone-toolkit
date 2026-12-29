#include "chooser.h"
#include "entries.h"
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
enum { TO_GO_THERE, TO_CHOOSE_IT };
enum { SAID, REPLACE_IT };

typedef struct {
    int name; /* where it begins in names */
    int is_folder;
    int64_t size, changed;
} entry;

struct tti_chooser {
    int what;
    int dialog, up, path, places, table, name, filter, hidden, cancel, confirm; /* or 0 */
    int message, message_means; /* a question of ours, or 0 */

    /* Names and paths are kept as the system has them: any bytes. Only what is shown is
     * repaired. */
    char *folder; /* without a '/' at its end, or "/" */
    char *wanted; /* the name of the row to choose when the folder has been read, or NULL */
    char *chosen; /* what we are looking at, and in the end the answer */
    char *filters;

    entry *entries;
    int count, room;
    char *names;
    int names_used, names_room;
    int *rows;    /* which entry is in this row of the table */
    int row_count;
    int is_read;  /* the rows are those of the folder, and not a message */

    int list, look, mounted; /* descriptors, or -1 */
    int look_means;
    char bytes[32768];       /* what has come from the list, not yet understood */
    int bytes_used;

    char *user_places, *mounts;
};

/* These stay while the program runs. */
static char *own_places;
static char *last_folder;

/* ---- Texts ---- */

static char *joined(const char *first, const char *second, const char *third)
{
    char *text = malloc(strlen(first) + strlen(second) + strlen(third) + 1);

    if (text != NULL) {
        strcpy(text, first);
        strcat(text, second);
        strcat(text, third);
    }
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

static char *shown(const char *name)
{
    char *copy = tti_text_copy(name);

    if (copy != NULL)
        tti_text_repair(copy);
    return copy;
}

static int set_shown(int item, const char *name)
{
    char *text = shown(name);
    int result = text == NULL ? TT_ERROR_MEMORY : tt_set_text(item, text);

    free(text);
    return result;
}

/* Is this what the user sees of that name? */
static int is_shown_as(const char *name, const char *text)
{
    char *copy = shown(name);
    int is_same = copy != NULL && strcmp(copy, text) == 0;

    free(copy);
    return is_same;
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
    while (which < 6 && (size + unit / 2) / unit >= 1000) {
        unit *= 1000;
        which++;
    }
    tenths = unit == 1 ? 100 : (size + unit / 20) / (unit / 10);
    if (tenths < 100)
        tti_number_write((int)tenths, 1, text);
    else
        tti_number_write((int)((size + unit / 2) / unit), 0, text);
    strcat(text, units[which]);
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
    if (when != seconds || localtime_r(&when, &day) == NULL || localtime_r(&now, &today) == NULL)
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
        snprintf(text, size, "%d %s %d", day.tm_mday, months[day.tm_mon], day.tm_year + 1900);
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
    if (entry->is_folder)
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
static int sorting_by, sorting_down;

static int compare_rows(const void *a, const void *b)
{
    const entry *first = &sorting->entries[sorting->rows[*(const int *)a]];
    const entry *second = &sorting->entries[sorting->rows[*(const int *)b]];
    int by_name = tti_compare_texts(sorting->names + first->name, sorting->names + second->name);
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
    qsort(order, (size_t)chooser->row_count, sizeof *order, compare_rows);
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
    tti_text_repair(text);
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

/* The entry that is chosen in the table, or NULL. */
static const entry *chosen_entry(const tti_chooser *chooser)
{
    int row = -1;

    tt_value(chooser->table, &row);
    return chooser->is_read && row >= 0 && row < chooser->row_count
               ? &chooser->entries[chooser->rows[row]]
               : NULL;
}

/* ---- Reading a folder ---- */

static void stop_reading(int *descriptor)
{
    if (*descriptor < 0)
        return;
    tt_unwatch(*descriptor);
    close(*descriptor);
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
    error = tt_watch(opened);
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

static int set_wanted(tti_chooser *chooser, const char *name)
{
    char *copy = name == NULL ? NULL : tti_text_copy(name);

    free(chooser->wanted);
    chooser->wanted = copy;
    return copy != NULL;
}

/* Which row of the list at the left has this path? */
static const char *path_of_row(const tti_chooser *chooser, int row)
{
    const char *const lists[] = {chooser->user_places, own_places, chooser->mounts};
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

    tt_value(chooser->places, &row);
    path = row < 0 ? NULL : path_of_row(chooser, row);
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
        (entry){chooser->names_used, found->kind == TTI_IS_FOLDER, found->size, found->changed};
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

static int add_place(tti_chooser *chooser, const char *path, const char *name)
{
    char *text = shown(name);
    int row = text == NULL ? TT_ERROR_MEMORY : tt_add(chooser->places, text);

    (void)path;
    free(text);
    return row;
}

static void add_heading(tti_chooser *chooser, const char *text)
{
    tt_set_entry_heading(chooser->places, tt_add(chooser->places, text), 1);
}

/* The rows have to be those of path_of_row(). */
static void show_places(tti_chooser *chooser)
{
    enum { SHORT = 14 };
    const char *path = NULL;

    tt_clear(chooser->places);
    add_heading(chooser, "Places");
    while ((path = tti_next_path(chooser->user_places, path)) != NULL)
        add_place(chooser, path, path == chooser->user_places ? "Home" : last_part(path));
    while ((path = tti_next_path(own_places, path)) != NULL)
        add_place(chooser, path, last_part(path));
    if (tti_next_path(chooser->mounts, NULL) != NULL)
        add_heading(chooser, "Mounted");
    while ((path = tti_next_path(chooser->mounts, path)) != NULL)
        add_place(chooser, path, strlen(path) <= SHORT ? path : last_part(path));
}

static void say(tti_chooser *chooser, int means, const char *before, const char *name,
                const char *after)
{
    char *visible = shown(name);
    char *text = visible == NULL ? NULL : joined(before, visible, after);
    int is_question = means == REPLACE_IT;

    /* Without memory for the text there will be none for the window. */
    if (text != NULL)
        chooser->message = tt_ask(chooser->dialog, "Message", text,
                                  is_question ? "Replace" : "OK", is_question ? "Cancel" : NULL,
                                  NULL);
    chooser->message_means = means;
    free(text);
    free(visible);
}

static void go_home(tti_chooser *chooser)
{
    const char *home = tti_next_path(chooser->user_places, NULL);

    open_folder(chooser, tti_text_copy(home == NULL ? "/" : home));
}

/* Something was mounted or removed, perhaps. */
static void look_at_mounts(tti_chooser *chooser)
{
    char *now = tti_mounts();
    const char *mount = tti_mount_of(chooser->mounts, chooser->folder);
    char *gone = now == NULL || !tti_has_path(chooser->mounts, mount) || tti_has_path(now, mount)
                     ? NULL
                     : tti_text_copy(mount);

    free(chooser->mounts);
    chooser->mounts = now;
    show_places(chooser);
    show_where(chooser);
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

/* Asks what is there, without waiting. Takes the path. */
static void look_at(tti_chooser *chooser, char *path, int means)
{
    int error;

    if (path == NULL)
        return;
    free(chooser->chosen);
    chooser->chosen = path;
    chooser->look_means = means;
    error = start_reading(&chooser->look, tti_folder_look(path));
    if (error != 0)
        say(chooser, SAID, "", tt_error_text(error), ".");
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
    char *here = in_folder(chooser->folder, "");

    if (typed != NULL && here != NULL)
        look_at(chooser, is_shown_as(here, typed) ? tti_text_copy(chooser->folder)
                                                  : path_from(chooser, typed),
                TO_GO_THERE);
    free(typed);
    free(here);
}

static void open_entry(tti_chooser *chooser, const entry *entry)
{
    set_wanted(chooser, NULL);
    open_folder(chooser, in_folder(chooser->folder, chooser->names + entry->name));
}

/* The button at the lower right. */
static void confirm(tti_chooser *chooser)
{
    const entry *entry = chosen_entry(chooser);
    char *typed = chooser->name == 0 ? NULL : text_of(chooser->name);
    const char *name = entry == NULL ? NULL : chooser->names + entry->name;

    if (chooser->what == TT_FILE_FOLDER)
        look_at(chooser, name == NULL ? tti_text_copy(chooser->folder)
                                      : in_folder(chooser->folder, name),
                TO_CHOOSE_IT);
    else if (typed != NULL && typed[0] != '\0')
        look_at(chooser, name != NULL && is_shown_as(name, typed)
                             ? in_folder(chooser->folder, name)
                             : path_from(chooser, typed),
                TO_CHOOSE_IT);
    else if (entry != NULL && entry->is_folder)
        open_entry(chooser, entry);
    else
        tt_set_focus(chooser->name);
    free(typed);
}

static int choose(tti_chooser *chooser)
{
    char *folder = tti_text_copy(chooser->folder);

    if (folder != NULL) {
        free(last_folder);
        last_folder = folder;
    }
    return TTI_CHOSEN_ONE;
}

/* A file was named in the line for the folder: goes to its folder. */
static void go_to_file(tti_chooser *chooser)
{
    char *path = tti_text_copy(chooser->chosen);
    char *slash;

    if (path == NULL)
        return;
    tidy_path(path);
    slash = strrchr(path, '/');
    set_wanted(chooser, slash + 1);
    set_shown(chooser->name, slash + 1);
    slash[slash == path] = '\0';
    open_folder(chooser, path);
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
    if (count != (ssize_t)sizeof found)
        return TTI_NOT_YET;
    if (found.kind == TTI_IS_UNREADABLE) {
        say(chooser, SAID, "This cannot be opened: ", strerror(found.error), ".");
    } else if (found.kind == TTI_IS_FOLDER) {
        if (chooser->what == TT_FILE_FOLDER && chooser->look_means == TO_CHOOSE_IT)
            return choose(chooser);
        if (chooser->name != 0 && chooser->look_means == TO_CHOOSE_IT)
            tt_set_text(chooser->name, "");
        set_wanted(chooser, NULL);
        open_folder(chooser, tti_text_copy(path));
    } else if (found.kind == TTI_IS_NOTHING) {
        if (chooser->what == TT_FILE_SAVE && chooser->look_means == TO_CHOOSE_IT)
            return choose(chooser);
        say(chooser, SAID, "There is no \"", path, "\".");
    } else if (chooser->what == TT_FILE_FOLDER) {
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
    if (!entry->is_folder)
        set_shown(chooser->name, chooser->names + entry->name);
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
    } else if ((item == chooser->filter || item == chooser->hidden) && chooser->is_read) {
        const entry *entry = chosen_entry(chooser);
        set_wanted(chooser, entry == NULL ? NULL : chooser->names + entry->name);
        fill_table(chooser);
        set_wanted(chooser, NULL);
    }
}

static void activated(tti_chooser *chooser, int item)
{
    const entry *entry = chosen_entry(chooser);

    if (item == chooser->path) {
        take_path(chooser);
    } else if (item == chooser->table && entry != NULL && entry->is_folder) {
        open_entry(chooser, entry);
    } else if (item == chooser->table && entry != NULL) {
        row_changed(chooser);
        confirm(chooser);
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
        else
            read_mounted(chooser);
        return TTI_NOT_YET;
    case TT_EVENT_ANSWER:
        chooser->message = 0;
        return chooser->message_means == REPLACE_IT && event->value == 1 ? choose(chooser)
                                                                         : TTI_NOT_YET;
    case TT_EVENT_SORT: sort_table(chooser); return TTI_NOT_YET;
    default: break;
    }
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
    else if (event->type == TT_EVENT_PRESS && event->item == chooser->confirm)
        confirm(chooser);
    return TTI_NOT_YET;
}

int tti_chooser_reads(const tti_chooser *chooser, int fd)
{
    return fd >= 0 && (fd == chooser->list || fd == chooser->look || fd == chooser->mounted);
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
    int line = tt_grid(chooser->dialog, 3);

    chooser->hidden = tt_check(line, "Show hidden files");
    chooser->cancel = tt_button(line, "Cancel");
    chooser->confirm = tt_button(line, names[chooser->what]);
    if (chooser->confirm < 0)
        return TT_ERROR_MEMORY;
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

static int make(tti_chooser *chooser, int window, const char *title, const char *start)
{
    enum { WIDTH = 860, HEIGHT = 540 };
    int shows_hidden;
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
    chooser->mounts = tti_mounts();
    chooser->user_places = tti_places(chooser->mounts, &shows_hidden);
    tt_set_value(chooser->hidden, shows_hidden);
    show_places(chooser);
    start_reading(&chooser->mounted, tti_folder_watch_mounts()); /* or on each focus */
    folder = folder_of(chooser, start);
    if (folder == NULL)
        return TT_ERROR_MEMORY;
    if (chooser->name != 0 && chooser->wanted != NULL)
        set_shown(chooser->name, chooser->wanted);
    open_folder(chooser, folder);
    tt_set_size(chooser->dialog, WIDTH, HEIGHT);
    tt_set_focus(chooser->what == TT_FILE_SAVE ? chooser->name : chooser->table);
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
    chooser->list = chooser->look = chooser->mounted = -1;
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
    free(chooser->folder);
    free(chooser->wanted);
    free(chooser->chosen);
    free(chooser->filters);
    free(chooser->entries);
    free(chooser->names);
    free(chooser->rows);
    free(chooser->user_places);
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
        strcpy(larger + used, copy);
        larger[used + strlen(copy) + 1] = '\0';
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
