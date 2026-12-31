#include "print_memory.h"
#include "field.h"
#include "item.h"
#include "places.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* Such as "margin-left 20000", and "cups media iso_a4_210x297mm" for what only CUPS knows. */
static const char OF_CUPS[] = "cups";

typedef struct {
    const char *name;
    int *value;
    int least, most;
} number;
enum { NUMBERS = 14, LENGTH_MOST = 10000000 };

/* The same list for both directions. */
static void list_numbers(tti_wishes *wishes, number numbers[NUMBERS])
{
    const number all[NUMBERS] = {
        {"last-page-first", &wishes->is_reversed, 0, 1},
        {"landscape", &wishes->is_landscape, 0, 1},
        {"upside-down", &wishes->is_upside_down, 0, 1},
        {"margin-left", &wishes->margins[TTI_EDGE_LEFT], 0, LENGTH_MOST},
        {"margin-right", &wishes->margins[TTI_EDGE_RIGHT], 0, LENGTH_MOST},
        {"margin-above", &wishes->margins[TTI_EDGE_ABOVE], 0, LENGTH_MOST},
        {"margin-below", &wishes->margins[TTI_EDGE_BELOW], 0, LENGTH_MOST},
        {"own-width", &wishes->own_width, 0, LENGTH_MOST},
        {"own-height", &wishes->own_height, 0, LENGTH_MOST},
        {"both-sides", &wishes->turn, TTI_TURN_USUAL, TTI_TURN_CALENDAR},
        {"order", &wishes->order, 0, TTI_ORDERS - 1},
        {"frames", &wishes->has_frames, 0, 1},
        {"size", &wishes->size, TTI_SIZE_AS_IS, TTI_SIZE_OTHER},
        {"percent", &wishes->percent, TTI_PERCENT_LEAST, TTI_PERCENT_MOST},
    };

    memcpy(numbers, all, sizeof all);
}

/* ---- As text ---- */

char *tti_memory_text(const tti_wishes *wishes)
{
    enum { LINE_MOST = 60 };
    tti_wishes copy = *wishes; /* its texts are still the other's */
    number numbers[NUMBERS];
    size_t size = (NUMBERS + 1) * LINE_MOST;
    char *text;
    char *end;

    for (int i = 0; i < wishes->count; i++)
        size += strlen(OF_CUPS) + strlen(wishes->others[i].key) +
                strlen(wishes->others[i].value) + 3;
    end = text = malloc(size);
    if (text == NULL)
        return NULL;
    list_numbers(&copy, numbers);
    for (int i = 0; i < NUMBERS; i++)
        end += snprintf(end, LINE_MOST, "%s %d\n", numbers[i].name, *numbers[i].value);
    end += snprintf(end, LINE_MOST, "pages-a-side %d\n", wishes->a_side);
    for (int i = 0; i < wishes->count; i++)
        end += snprintf(end, size - (size_t)(end - text), "%s %s %s\n", OF_CUPS,
                        wishes->others[i].key, wishes->others[i].value);
    return text;
}

static void read_line(char *line, tti_wishes *wishes)
{
    char *value;
    number numbers[NUMBERS];
    int read;

    tti_text_repair(line); /* anybody can have written it */
    value = strchr(line, ' ');
    if (value == NULL)
        return;
    *value++ = '\0';
    if (strcmp(line, OF_CUPS) == 0) {
        char *key = value;
        value = strchr(key, ' ');
        if (value == NULL || value == key)
            return;
        *value++ = '\0';
        tti_wish_set(wishes, key, value); /* if there is no memory, it is as usual */
        return;
    }
    if (!tti_number_read(value, 0, &read))
        return;
    list_numbers(wishes, numbers);
    for (int i = 0; i < NUMBERS; i++)
        if (strcmp(line, numbers[i].name) == 0 && read >= numbers[i].least &&
            read <= numbers[i].most)
            *numbers[i].value = read;
    for (int i = 0; i < TTI_A_SIDES; i++)
        if (strcmp(line, "pages-a-side") == 0 && read == tti_a_sides[i])
            wishes->a_side = read;
}

/* As usual, but the document stays the same. */
static void start_again(tti_wishes *wishes)
{
    tti_wishes usual;

    tti_wishes_start(&usual, wishes->name);
    usual.what = wishes->what;
    usual.which = wishes->which;
    memcpy(usual.these, wishes->these, sizeof usual.these);
    tti_wishes_free(wishes);
    *wishes = usual;
}

void tti_memory_read(const char *text, tti_wishes *wishes)
{
    char *copy = tti_text_copy(text);

    start_again(wishes);
    if (copy == NULL)
        return;
    for (char *line = copy, *next; line != NULL; line = next) {
        next = strchr(line, '\n');
        if (next != NULL)
            *next++ = '\0';
        read_line(line, wishes);
    }
    free(copy);
    /* Only both together are a paper. A printer that is not known yet cannot say so. */
    if (!tti_paper_has_room(&(tti_paper){.width = wishes->own_width,
                                         .height = wishes->own_height}))
        wishes->own_width = wishes->own_height = 0;
}

/* The same for one printer. A file has none of what only CUPS knows, but it has a paper: the rest
 * was chosen for a printer before, and stays there. */
static char *text_for(const char *printer, const tti_wishes *wishes)
{
    const char *paper = tti_wish_of(wishes, "media");
    tti_wish only = {"media", (char *)paper};
    tti_wishes of_file = *wishes;

    if (printer != NULL)
        return tti_memory_text(wishes);
    of_file.others = &only;
    of_file.count = paper != NULL;
    return tti_memory_text(&of_file);
}

/* ---- Until the program ends ---- */

typedef struct {
    char *printer; /* NULL: a PDF file */
    char *text;
} kept;
static kept *all_kept;
static int kept_count;

/* Its number, or -1. */
static int find_kept(const char *printer)
{
    for (int i = 0; i < kept_count; i++) {
        const char *name = all_kept[i].printer;
        if (name == NULL || printer == NULL ? name == printer : strcmp(name, printer) == 0)
            return i;
    }
    return -1;
}

static void forget(int which)
{
    free(all_kept[which].printer);
    free(all_kept[which].text);
    all_kept[which] = all_kept[--kept_count];
}

void tti_memory_forget(void)
{
    while (kept_count > 0)
        forget(0);
    free(all_kept);
    all_kept = NULL;
}

/* Without memory for it, the next print begins as usual. That is no reason to stop this one. */
void tti_memory_keep(const char *printer, const tti_wishes *wishes)
{
    int old = find_kept(printer);
    kept *more;
    kept new;

    if (old >= 0)
        forget(old);
    more = realloc(all_kept, (size_t)(kept_count + 1) * sizeof *more);
    if (more == NULL)
        return;
    all_kept = more;
    new = (kept){printer == NULL ? NULL : tti_text_copy(printer), text_for(printer, wishes)};
    all_kept[kept_count++] = new;
    if (new.text == NULL || (printer != NULL && new.printer == NULL))
        forget(kept_count - 1);
}

/* ---- In a file, for all programs ---- */

/* The name of a printer comes from the network. What could lead to another folder, or cannot be
 * in a name, is written like %2F. */
static void add_file_name(char *to, const char *printer)
{
    static const char plain[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.";

    if (printer == NULL) {
        tti_append(to, "file");
        return;
    }
    to = tti_append(to, "printer-");
    for (; *printer != '\0'; printer++) {
        unsigned char byte = (unsigned char)*printer;
        if (byte >= 0x80 || strchr(plain, byte) != NULL)
            *to++ = (char)byte;
        else
            to += snprintf(to, 4, "%%%02X", byte);
    }
    *to = '\0';
}

/* Such as "/home/ann/.config/twotone/print/printer-Kitchen". One file for each: so two programs
 * that end a print at the same time do not get in each other's way. */
static char *file_of(const char *printer)
{
    static const char folder[] = "/twotone/print/";
    size_t most = printer == NULL ? 0 : 3 * strlen(printer);
    char *name = malloc(sizeof folder + sizeof "printer-" + most);
    char *home = tti_home();
    char *path = NULL;

    if (name != NULL && home != NULL) {
        add_file_name(tti_append(name, folder), printer);
        path = tti_config_file(home, name);
    }
    free(name);
    free(home);
    return path;
}

/* This waits for the disk with the user's folder, as every program does when it reads its
 * colours there. */
void tti_memory_recall(const char *printer, tti_wishes *wishes)
{
    int number = find_kept(printer);
    char *path = number >= 0 ? NULL : file_of(printer);
    char *text = path == NULL ? NULL : tti_read_file(path);

    tti_memory_read(number >= 0 ? all_kept[number].text : text == NULL ? "" : text, wishes);
    free(text);
    free(path);
}

/* All that lead to this file. 0, or errno for the first that cannot be made. */
static int make_folders(char *path)
{
    int error = 0;

    for (char *slash = strchr(path + 1, '/'); slash != NULL; slash = strchr(slash + 1, '/')) {
        *slash = '\0';
        if (mkdir(path, 0700) != 0 && errno != EEXIST && error == 0)
            error = errno;
        *slash = '/';
    }
    return error;
}

/* 0, or errno. */
static int write_text(int fd, const char *text)
{
    size_t length = strlen(text);
    int error = 0;

    while (length > 0 && error == 0) {
        ssize_t count = write(fd, text, length);
        if (count >= 0) {
            text += count;
            length -= (size_t)count;
        } else if (errno != EINTR) {
            error = errno;
        }
    }
    if (close(fd) != 0 && error == 0)
        error = errno;
    return error;
}

/* The new file, all of it, beside the old one. 0, or errno, and then it is not there. */
static int write_new(char *name, const char *text)
{
    int folder_error = make_folders(name);
    int fd = mkstemp(name); /* only the user can read it: an account can be in it */
    int error;

    if (fd < 0) /* if the folder is not there, why not says more */
        return errno == ENOENT && folder_error != 0 ? folder_error : errno;
    error = write_text(fd, text);
    if (error != 0)
        unlink(name);
    return error;
}

/* Can a file with this name be replaced? */
static int is_folder(const char *path)
{
    struct stat about;

    return lstat(path, &about) == 0 && S_ISDIR(about.st_mode);
}

/* 0, or errno. */
static int write_file(const char *path, char *name, const char *text, int is_trial)
{
    int error = is_folder(path) ? EISDIR : write_new(name, text);

    if (error != 0)
        return error;
    if (!is_trial && rename(name, path) == 0)
        return 0;
    error = is_trial ? 0 : errno;
    unlink(name);
    return error;
}

int tti_memory_save(const char *printer, const tti_wishes *wishes, int is_trial)
{
    static const char ending[] = ".XXXXXX";
    char *text = text_for(printer, wishes);
    char *path = file_of(printer);
    char *name = path == NULL ? NULL : malloc(strlen(path) + sizeof ending);
    int old = find_kept(printer);
    int error = ENOMEM;

    if (text != NULL && name != NULL) {
        tti_append(tti_append(name, path), ending);
        error = write_file(path, name, text, is_trial);
    }
    if (error == 0 && !is_trial && old >= 0)
        forget(old); /* from now on the file counts, also when another program changes it */
    free(name);
    free(path);
    free(text);
    return error;
}
