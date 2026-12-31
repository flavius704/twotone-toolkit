#include "font_chooser.h"
#include "compare.h"
#include "event.h"
#include "folder.h"
#include "font.h"
#include "input.h"
#include "item.h"
#include "system_font.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* fontconfig's numbers for a normal font. Then this works without its header, too. */
enum { NORMAL_SLANT = 0, NORMAL_WIDTH = 100, NORMAL_WEIGHT = 80 };

typedef struct {
    const char *family, *style; /* in found */
    int is_same_width, slant, width, weight;
} face;

struct tti_font_chooser {
    int dialog, search, style, typed; /* handles; those of the small window are 0 */
    int families, styles, sizes, same_width, remark, sample, usual, cancel, confirm;

    int list;    /* a descriptor, or -1: all has been read */
    char *found; /* what has come from there, see tti_system_fonts_text() */
    size_t used, room;
    face *faces; /* sorted; those of one family stand together */
    int count;

    char *name; /* what is chosen, for tt_set_font() */
    int size;   /* or 0 if what stands there is no size */
    /* What the user, or the program, wants. Not every font has it. Whoever looks at others on
     * the way gets it back with the next one that has it. */
    const face *wanted; /* its style; NULL: a normal one */
    int wanted_size;
    int is_usable;
    int is_style_wrong; /* no style has the name that stands there */
    int is_style_typed; /* just now */
};

static const char built_in[] = "Terminus (built in)";

/* It has Lithuanian letters, and those that are easily mixed up. */
static const char sample_text[] = "Ąžuolas, šėpa, žąsis\n"
                                  "0O 1lI| 5S 8B {} [] ()\n"
                                  "The quick brown fox, 1992";

/* ---- The fonts ---- */

static int compare_faces(const void *a, const void *b)
{
    const face *first = a;
    const face *second = b;
    int order = tti_compare_texts(first->family, second->family);

    if (order == 0)
        order = first->slant - second->slant;
    if (order == 0)
        order = abs(first->width - NORMAL_WIDTH) - abs(second->width - NORMAL_WIDTH);
    if (order == 0)
        order = first->width - second->width;
    if (order == 0)
        order = first->weight - second->weight;
    return order != 0 ? order : strcmp(first->style, second->style);
}

/* The next text, or NULL. */
static const char *next_text(const tti_font_chooser *chooser, size_t *at)
{
    const char *text = chooser->found + *at;

    if (*at >= chooser->used)
        return NULL;
    *at += strlen(text) + 1;
    return text;
}

/* Everything has come. 0 if there is not enough memory. */
static int understand(tti_font_chooser *chooser)
{
    const char *numbers;
    size_t at = 0;
    int texts = 0;

    for (size_t i = 0; i < chooser->used; i++)
        texts += chooser->found[i] == '\0';
    chooser->faces = calloc((size_t)texts / 3 + 1, sizeof *chooser->faces);
    if (chooser->faces == NULL)
        return 0;
    next_text(chooser, &at); /* what is chosen now */
    while ((numbers = next_text(chooser, &at)) != NULL) {
        face *new_face = &chooser->faces[chooser->count];
        new_face->family = next_text(chooser, &at);
        new_face->style = next_text(chooser, &at);
        if (new_face->style == NULL ||
            sscanf(numbers, "%d %d %d %d", &new_face->is_same_width, &new_face->slant,
                   &new_face->width, &new_face->weight) != 4)
            break;
        chooser->count++;
    }
    qsort(chooser->faces, (size_t)chooser->count, sizeof *chooser->faces, compare_faces);
    return 1;
}

static int is_shown(const tti_font_chooser *chooser, int number)
{
    int is_ticked = 0;

    tt_value(chooser->same_width, &is_ticked);
    return !is_ticked || chooser->faces[number].is_same_width;
}

/* Does the name begin with this? Capitals and accents do not matter. */
static int has_start(const char *name, const char *start)
{
    int32_t letter;

    while ((letter = tti_next_character(&start)) != 0)
        if (tti_plain_letter(tti_next_character(&name)) != tti_plain_letter(letter))
            return 0;
    return 1;
}

/* Does it contain what the user looks for? */
static int has_part(const char *name, const char *part)
{
    while (!has_start(name, part))
        if (tti_next_character(&name) == 0)
            return 0;
    return 1;
}

/* The number behind the last one of this family. */
static int next_family(const tti_font_chooser *chooser, int number)
{
    const char *family = chooser->faces[number].family;

    while (number < chooser->count && strcmp(chooser->faces[number].family, family) == 0)
        number++;
    return number;
}

static int is_exactly(const char *name, const face *one)
{
    size_t start = strlen(TTI_EXACT);
    size_t length = strlen(one->family);

    return strncmp(name, TTI_EXACT, start) == 0 &&
           strncmp(name + start, one->family, length) == 0 && name[start + length] == ':' &&
           strcmp(name + start + length + 1, one->style) == 0;
}

/* The number of the face with this name, or -1: the built-in one, or none in the list. */
static int face_with_name(const tti_font_chooser *chooser, const char *name)
{
    for (int i = 0; i < chooser->count; i++)
        if (is_exactly(name, &chooser->faces[i]))
            return i;
    return -1;
}

static int chosen_face(const tti_font_chooser *chooser)
{
    return face_with_name(chooser, chooser->name);
}

/* ---- What is shown ---- */

/* Rows know what they stand for by their tags: 0 is the built-in font, and otherwise it is the
 * number of the face, and 1. -1: a remark, which cannot be chosen. */
static int add_row(int list, const char *text, int tag)
{
    int row = tt_add(list, text);

    if (row < 0)
        return row;
    tt_set_tag(list, row, tag);
    if (tag < 0)
        tt_set_entry_enabled(list, row, 0);
    return row;
}

/* What the chosen row stands for, or -1. */
static int chosen_tag(int list)
{
    int row = -1;
    int tag = -1;

    if (tt_value(list, &row) == 0 && row >= 0)
        tt_tag(list, row, &tag);
    return tag;
}

static void show_sample(tti_font_chooser *chooser)
{
    int result = chooser->size == 0
                     ? 0
                     : tt_set_font(chooser->sample, chooser->name, chooser->size);
    int first = 0;

    /* A search that has found nothing leaves nothing to take. */
    tt_tag(chooser->families, 0, &first);
    chooser->is_usable =
        result == 0 && chooser->size != 0 && !chooser->is_style_wrong && first >= 0;
    tt_set_text(chooser->remark, result == 0 ? "Sample"
                                 : result == 1
                                     ? "This font cannot be used: its file is damaged, or gone."
                                     : tt_error_text(result));
    tt_set_enabled(chooser->confirm, chooser->is_usable);
}

static int is_built_in(const tti_font_chooser *chooser) { return chooser->name[0] == '\0'; }

static void fill_sizes(tti_font_chooser *chooser)
{
    static const int few[] = {16, 32, 0};
    static const int many[] = {8,  9,  10, 11, 12, 13, 14, 15, 16, 17, 18, 20,  22,  24,  26,
                               28, 32, 36, 40, 48, 56, 64, 72, 80, 96, 128, 160, 200, 0};
    const int *sizes = is_built_in(chooser) ? few : many;
    char text[12];
    int chosen = -1;

    tt_clear(chooser->sizes);
    for (int i = 0; sizes[i] != 0; i++) {
        snprintf(text, sizeof text, "%d", sizes[i]);
        add_row(chooser->sizes, text, sizes[i]);
        if (sizes[i] == chooser->size)
            chosen = i;
    }
    tt_set_value(chooser->sizes, chosen);
}

static void show_style(tti_font_chooser *chooser, const char *style)
{
    if (chooser->is_style_typed)
        return; /* what the user writes there is not for us to change */
    tt_set_text(chooser->style, style);
    tt_set_valid(chooser->style, 1);
    chooser->is_style_wrong = 0;
}

static void fill_styles(tti_font_chooser *chooser)
{
    int chosen = chosen_face(chooser);
    int first = chosen;

    if (chooser->styles == 0)
        return;
    tt_clear(chooser->styles);
    show_style(chooser, is_built_in(chooser) ? "Normal"
                        : chosen < 0         ? ""
                                             : chooser->faces[chosen].style);
    if (is_built_in(chooser))
        tt_set_value(chooser->styles, add_row(chooser->styles, "Normal", 0));
    if (chosen < 0)
        return;
    while (first > 0 &&
           strcmp(chooser->faces[first - 1].family, chooser->faces[chosen].family) == 0)
        first--;
    for (int i = first; i < next_family(chooser, chosen); i++) {
        int row = is_shown(chooser, i) || i == chosen
                      ? add_row(chooser->styles, chooser->faces[i].style, i + 1)
                      : -1;
        if (i == chosen)
            tt_set_value(chooser->styles, row);
    }
}

/* The name, or the size, is another one now. */
static void show_chosen(tti_font_chooser *chooser)
{
    fill_styles(chooser);
    fill_sizes(chooser);
    show_sample(chooser);
}

static void show_size(tti_font_chooser *chooser)
{
    char text[12];

    if (chooser->typed == 0)
        return;
    snprintf(text, sizeof text, "%d", chooser->size);
    tt_set_text(chooser->typed, text);
    tt_set_valid(chooser->typed, 1);
}

/* The new name belongs to the chooser. If there is no memory for it, nothing changes. */
static void choose_name(tti_font_chooser *chooser, char *name)
{
    int size = chooser->size;

    if (name == NULL)
        return;
    free(chooser->name);
    chooser->name = name;
    chooser->size =
        is_built_in(chooser) ? tti_built_in_size(chooser->wanted_size) : chooser->wanted_size;
    if (chooser->size != size)
        show_size(chooser);
    show_chosen(chooser);
}

static void choose_face(tti_font_chooser *chooser, int number)
{
    const face *one = &chooser->faces[number];
    char name[TTI_TITLE_MOST + 1];

    snprintf(name, sizeof name, TTI_EXACT "%s:%s", one->family, one->style);
    choose_name(chooser, tti_text_copy(name));
}

/* The user takes this style. */
static void choose_style(tti_font_chooser *chooser, int number)
{
    chooser->wanted = &chooser->faces[number];
    choose_face(chooser, number);
}

/* How much a style looks like the wanted one, or like a normal one: less is better. */
static int difference(const face *one, const face *wanted)
{
    if (wanted != NULL && strcmp(one->style, wanted->style) == 0)
        return -1;
    return 10 * abs(one->slant - (wanted == NULL ? NORMAL_SLANT : wanted->slant)) +
           5 * abs(one->width - (wanted == NULL ? NORMAL_WIDTH : wanted->width)) +
           abs(one->weight - (wanted == NULL ? NORMAL_WEIGHT : wanted->weight));
}

/* A row in the list of fonts. The style stays, as far as this one has it. */
static void choose_family(tti_font_chooser *chooser, int tag)
{
    int best = -1;

    if (tag == 0) {
        choose_name(chooser, tti_text_copy(""));
        return;
    }
    for (int i = tag - 1; i < next_family(chooser, tag - 1); i++)
        if (is_shown(chooser, i) &&
            (best < 0 || difference(&chooser->faces[i], chooser->wanted) <
                             difference(&chooser->faces[best], chooser->wanted)))
            best = i;
    if (best >= 0)
        choose_face(chooser, best);
}

/* Is any style of this family among those that are wanted? */
static int is_family_shown(const tti_font_chooser *chooser, int first, int end, const char *part)
{
    if (!has_part(chooser->faces[first].family, part))
        return 0;
    for (int i = first; i < end; i++)
        if (is_shown(chooser, i))
            return 1;
    return 0;
}

static void fill_families(tti_font_chooser *chooser)
{
    char part[200] = "";
    int chosen = chosen_face(chooser);
    int chosen_row = -1;
    int end;

    if (chooser->search != 0)
        tt_text(chooser->search, part, sizeof part);
    tt_clear(chooser->families);
    if (has_part(built_in, part)) {
        add_row(chooser->families, built_in, 0);
        chosen_row = is_built_in(chooser) ? 0 : -1;
    }
    for (int i = 0; i < chooser->count; i = end) {
        end = next_family(chooser, i);
        if (is_family_shown(chooser, i, end, part)) {
            int row = add_row(chooser->families, chooser->faces[i].family, i + 1);
            if (chosen >= i && chosen < end)
                chosen_row = row;
        }
    }
    if (chooser->list >= 0)
        add_row(chooser->families, "Looking for fonts...", -1);
    else if (tt_count(chooser->families) == 0)
        add_row(chooser->families, "No font has this name", -1);
    tt_set_value(chooser->families, chosen_row);
}

/* The user wants to see others. If the chosen one is not among them, the first of them is. So
 * Enter takes what can be seen. */
static void show_others(tti_font_chooser *chooser)
{
    int row = -1;
    int tag = -1;

    fill_families(chooser);
    tt_value(chooser->families, &row);
    if (row < 0 && tt_tag(chooser->families, 0, &tag) == 0 && tag >= 0) {
        tt_set_value(chooser->families, 0);
        choose_family(chooser, tag);
    }
    show_sample(chooser);
}

/* ---- Reading ---- */

static void stop_reading(tti_font_chooser *chooser)
{
    if (chooser->list < 0)
        return;
    tti_unwatch(chooser->list);
    tti_folder_stop(chooser->list);
    chooser->list = -1;
}

/* All is there. What the program uses can be a name such as "sans"; now we know what that is. */
static void take_fonts(tti_font_chooser *chooser)
{
    int current = -1;

    if (chooser->used > 0 && chooser->found[chooser->used - 1] == '\0' && understand(chooser))
        current = face_with_name(chooser, chooser->found);
    if (current >= 0) {
        char *name = tti_text_copy(chooser->found);
        chooser->wanted = &chooser->faces[current];
        if (is_built_in(chooser) || name == NULL) { /* the user can have taken that one by now */
            free(name);
        } else {
            free(chooser->name);
            chooser->name = name;
        }
    }
    fill_families(chooser);
    show_chosen(chooser);
    if (tt_text(chooser->search, NULL, 0) > 0)
        show_others(chooser);
}

static void read_fonts(tti_font_chooser *chooser)
{
    enum { PIECE = 65536 };

    for (;;) {
        ssize_t count;
        if (chooser->room - chooser->used < PIECE) {
            size_t room = 2 * chooser->room + PIECE;
            char *larger = realloc(chooser->found, room);
            if (larger == NULL)
                break;
            chooser->found = larger;
            chooser->room = room;
        }
        count = read(chooser->list, chooser->found + chooser->used, PIECE);
        if (count < 0 && errno == EINTR)
            continue;
        if (count < 0 && errno == EAGAIN)
            return;
        if (count <= 0)
            break;
        chooser->used += (size_t)count;
    }
    stop_reading(chooser);
    take_fonts(chooser);
}

static void start_reading(tti_font_chooser *chooser)
{
    enum { PATIENCE = 100 }; /* milliseconds */
    int list = tti_folder_fonts(chooser->name);

    if (list < 0)
        return; /* the built-in one is there */
    chooser->list = list;
    if (tti_watch(list) < 0) {
        stop_reading(chooser);
        return;
    }
    /* Mostly they are there at once, and then nothing has to move in the open window. */
    while (chooser->list >= 0 && tti_can_read_soon(chooser->list, PATIENCE))
        read_fonts(chooser);
}

/* ---- Events ---- */

static void size_typed(tti_font_chooser *chooser)
{
    char text[8];
    int size = 0;
    int length = tt_text(chooser->typed, text, sizeof text);
    int row = -1;

    for (int i = 0; i < length && size >= 0 && size < 1000; i++)
        size = text[i] >= '0' && text[i] <= '9' ? 10 * size + text[i] - '0' : -1;
    if (size < TTI_SYSTEM_FONT_LEAST || size > TTI_SYSTEM_FONT_MOST ||
        (is_built_in(chooser) && size != tti_built_in_size(size)))
        size = 0;
    tt_set_valid(chooser->typed, size != 0);
    chooser->size = size;
    if (size != 0)
        chooser->wanted_size = size;
    for (int i = 0; i < tt_count(chooser->sizes); i++) {
        int tag = 0;
        tt_tag(chooser->sizes, i, &tag);
        if (tag == size)
            row = i;
    }
    tt_set_value(chooser->sizes, row);
    show_sample(chooser);
}

/* The first style that begins like this, or has it anywhere: "bold" finds Bold before
 * Semibold. */
static void style_typed(tti_font_chooser *chooser)
{
    char part[200] = "";
    char style[TTI_TITLE_MOST + 1];
    int found = -1;
    int is_first = 0;

    tt_text(chooser->style, part, sizeof part);
    for (int row = 0; part[0] != '\0' && row < tt_count(chooser->styles) && !is_first; row++) {
        tt_cell(chooser->styles, row, 0, style, sizeof style);
        is_first = has_start(style, part);
        if (is_first || (found < 0 && has_part(style, part)))
            tt_tag(chooser->styles, row, &found);
    }
    chooser->is_style_wrong = found < 0 && part[0] != '\0';
    tt_set_valid(chooser->style, !chooser->is_style_wrong);
    chooser->is_style_typed = 1;
    if (found > 0)
        choose_style(chooser, found - 1);
    else
        fill_styles(chooser);
    chooser->is_style_typed = 0;
    if (chooser->is_style_wrong)
        tt_set_value(chooser->styles, -1); /* then a click on any of them chooses it */
    show_sample(chooser);
}

static void changed(tti_font_chooser *chooser, int item)
{
    int tag = chosen_tag(item);

    if (item == chooser->search) {
        show_others(chooser);
    } else if (item == chooser->same_width) {
        show_others(chooser);
        fill_styles(chooser);
        show_sample(chooser);
    } else if (item == chooser->style) {
        style_typed(chooser);
    } else if (item == chooser->typed) {
        size_typed(chooser);
    } else if (item == chooser->families && tag >= 0) {
        choose_family(chooser, tag);
    } else if (item == chooser->styles && tag > 0) {
        choose_style(chooser, tag - 1);
    } else if (item == chooser->sizes && tag > 0) {
        chooser->size = chooser->wanted_size = tag;
        show_size(chooser);
        show_sample(chooser);
    }
}

static void choose_usual(tti_font_chooser *chooser)
{
    chooser->wanted = NULL;
    chooser->size = chooser->wanted_size = tti_font_normal.height;
    show_size(chooser);
    choose_name(chooser, tti_text_copy(""));
    if (chooser->search != 0)
        tt_set_text(chooser->search, "");
    fill_families(chooser);
    show_sample(chooser);
}

int tti_font_chooser_event(tti_font_chooser *chooser, const tt_event *event)
{
    if (event->type == TT_EVENT_CLOSE)
        return 0;
    if (event->type == TT_EVENT_DESCRIPTOR)
        read_fonts(chooser);
    else if (event->type == TT_EVENT_CHANGE)
        changed(chooser, event->item);
    else if (event->type == TT_EVENT_PRESS && event->item == chooser->cancel)
        return 0;
    else if (event->type == TT_EVENT_PRESS && event->item == chooser->usual)
        choose_usual(chooser);
    else if (event->type == TT_EVENT_ACTIVATE ||
             (event->type == TT_EVENT_PRESS && event->item == chooser->confirm))
        return chooser->is_usable ? chooser->size : -1;
    return -1;
}

int tti_font_chooser_key(tti_font_chooser *chooser, const tt_event *event)
{
    int key = event->key;
    int modifiers = event->modifiers;

    tti_key_simplify(&key, &modifiers); /* with Caps Lock it is 'F' */
    if (chooser->search == 0 || key != 'f' || modifiers != TT_CTRL)
        return 0;
    tt_set_focus(chooser->search);
    return 1;
}

int tti_font_chooser_reads(const tti_font_chooser *chooser, int fd)
{
    return fd >= 0 && fd == chooser->list;
}

int tti_font_chooser_dialog(const tti_font_chooser *chooser) { return chooser->dialog; }
const char *tti_font_chooser_name(const tti_font_chooser *chooser) { return chooser->name; }

/* ---- Making it ---- */

/* 0, or the first error among these handles. */
static int error_in(const int *handles, size_t count)
{
    for (size_t i = 0; i < count; i++)
        if (handles[i] < 0)
            return handles[i];
    return 0;
}

/* Three columns: a heading, a field, and a list. On a small screen the lists are small. */
static int make_lists(tti_font_chooser *chooser)
{
    enum { WIDTH = 790, HEIGHT = 618, LEAST_HEIGHT = 76 };
    int grid = tt_grid(chooser->dialog, 3);
    int font = tt_label(grid, "Font");
    int style = tt_label(grid, "Style");
    int size = tt_label(grid, "Size, pixels");
    int error;

    chooser->search = tt_field(grid, "");
    chooser->style = tt_field(grid, "");
    chooser->typed = tt_field(grid, "");
    chooser->families = tt_list(grid);
    chooser->styles = tt_list(grid);
    chooser->sizes = tt_list(grid);
    chooser->same_width =
        tt_check(chooser->dialog, "Only fonts where all letters have the same width");
    error = error_in((int[]){grid, font, style, size, chooser->search, chooser->style,
                             chooser->typed, chooser->families, chooser->styles, chooser->sizes,
                             chooser->same_width}, 11);
    if (error == 0)
        error = tt_set_hint(chooser->search, "Search (Ctrl+F)");
    if (error < 0)
        return error;
    tt_set_size(chooser->dialog, WIDTH, HEIGHT);
    tt_weight(grid, 1, 1);
    tt_set_size(chooser->families, 250, LEAST_HEIGHT);
    tt_set_size(chooser->styles, 160, LEAST_HEIGHT);
    tt_set_size(chooser->sizes, 120, LEAST_HEIGHT);
    tt_weight(chooser->families, 1, 1);
    tt_weight(chooser->styles, 0, 1);
    return tt_weight(chooser->sizes, 0, 1);
}

/* Where there is only the built-in font. */
static int make_few(tti_font_chooser *chooser)
{
    enum { HEIGHT = 76 };
    int grid = tt_grid(chooser->dialog, 2);
    int font = tt_label(grid, "Font");
    int size = tt_label(grid, "Size, pixels");
    int error;

    chooser->families = tt_list(grid);
    chooser->sizes = tt_list(grid);
    error = error_in((int[]){grid, font, size, chooser->families, chooser->sizes}, 5);
    if (error < 0)
        return error;
    tt_set_size(chooser->families, 296, HEIGHT);
    tt_set_size(chooser->sizes, 120, HEIGHT);
    return tt_weight(chooser->families, 1, 0);
}

static int make_lower(tti_font_chooser *chooser)
{
    /* Three lines of 16 pixels, or of 32. For larger ones it does not grow: the user scrolls. */
    enum { LEAST_HEIGHT = 104, HEIGHT = 140 };
    int box, line, middle, error;

    chooser->remark = tt_label(chooser->dialog, "Sample");
    box = tt_scroll(chooser->dialog, ""); /* the letters can be larger than the window */
    chooser->sample = tt_label(box, sample_text);
    line = tt_grid(chooser->dialog, 4);
    chooser->usual = tt_button(line, "Usual font");
    middle = tt_label(line, "");
    chooser->cancel = tt_button(line, "Cancel");
    chooser->confirm = tt_button(line, "OK");
    error = error_in((int[]){chooser->remark, box, chooser->sample, line, chooser->usual, middle,
                             chooser->cancel, chooser->confirm}, 8);
    if (error < 0)
        return error;
    tt_weight(middle, 1, 0);
    tt_set_size(box, 0, chooser->search != 0 ? LEAST_HEIGHT : HEIGHT);
    return tt_set_key(chooser->confirm, TT_KEY_ENTER, 0);
}

static int make(tti_font_chooser *chooser, int window, const char *title, int flags)
{
    int has_system_fonts = tti_can_list_fonts();
    int error;

    chooser->dialog = tt_dialog(window, title);
    if (chooser->dialog < 0)
        return chooser->dialog;
    error = has_system_fonts ? make_lists(chooser) : make_few(chooser);
    if (error >= 0)
        error = make_lower(chooser);
    if (error < 0)
        return error;
    /* If it is gone, or there are no others: what the program shows is the built-in one. */
    if (!has_system_fonts || tt_set_font(chooser->sample, chooser->name, chooser->size) == 1)
        chooser->name[0] = '\0';
    if (is_built_in(chooser))
        chooser->size = tti_built_in_size(chooser->size);
    chooser->wanted_size = chooser->size;
    if (has_system_fonts) {
        tt_set_value(chooser->same_width, flags & TT_FONT_SAME_WIDTH);
        show_size(chooser);
        start_reading(chooser);
    }
    fill_families(chooser);
    show_chosen(chooser);
    tt_set_focus(chooser->families);
    return tt_show(chooser->dialog);
}

int tti_font_chooser_open(tti_font_chooser **result, int window, const char *title,
                          const char *name, int size, int flags)
{
    tti_font_chooser *chooser = calloc(1, sizeof *chooser);
    int error;

    if (chooser == NULL)
        return TT_ERROR_MEMORY;
    chooser->list = -1;
    chooser->size = size;
    chooser->name = tti_text_copy(name);
    error = chooser->name == NULL ? TT_ERROR_MEMORY : make(chooser, window, title, flags);
    if (error >= 0) {
        *result = chooser;
        return 0;
    }
    if (chooser->dialog > 0)
        tt_close(chooser->dialog);
    tti_font_chooser_free(chooser);
    return error;
}

void tti_font_chooser_free(tti_font_chooser *chooser)
{
    stop_reading(chooser);
    free(chooser->found);
    free(chooser->faces);
    free(chooser->name);
    free(chooser);
}
