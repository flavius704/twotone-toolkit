#include "breaks.h"
#include "paint.h"
#include "twotone.h"

#include <stdlib.h>
#include <string.h>

enum {
    LEAST = 32 * 1024, /* only the last part is shorter, and the first one of a full log */
    NEAR = 1024,       /* so far from the end of a part, a space is looked for */
    /* A line that does not end in the second half of such a part is longer than LEAST. */
    USUAL = 2 * LEAST + 2 * NEAR,
    LONGEST = USUAL + LEAST, /* what is shorter stays in one part; at most TTI_VIEW_MOST */
    LETTERS_IN_A_ROW = 60 /* a first guess */
};

void tti_breaks_free(tti_breaks *breaks)
{
    free(breaks->parts);
    memset(breaks, 0, sizeof *breaks);
}

static void forget_near(tti_breaks *breaks)
{
    memset(&breaks->near, 0, sizeof breaks->near);
}

static int make_room(tti_breaks *breaks, int64_t parts)
{
    tti_part *larger;

    if (parts <= breaks->room)
        return 0;
    if (parts < (int64_t)breaks->room * 3 / 2)
        parts = (int64_t)breaks->room * 3 / 2;
    if (parts > INT32_MAX || (uint64_t)parts > SIZE_MAX / sizeof *larger)
        return TT_ERROR_MEMORY;
    larger = realloc(breaks->parts, (size_t)parts * sizeof *larger);
    if (larger == NULL)
        return TT_ERROR_MEMORY;
    breaks->parts = larger;
    breaks->room = (int)parts;
    return 0;
}

int tti_breaks_reserve(tti_breaks *breaks, int64_t added)
{
    /* The parts around it are divided anew, too. */
    return make_room(breaks, breaks->count + added / LEAST + 8);
}

/* ---- Dividing ---- */

/* The last such byte in this part of the text, or -1. */
static int64_t last_byte(const tti_editor *editor, int64_t from, int64_t to, char byte)
{
    const char *bytes = tti_pieces_view(&editor->text, from, (int)(to - from));

    for (int64_t i = to - from - 1; i >= 0; i--)
        if (bytes[i] == byte)
            return from + i;
    return -1;
}

/* Where the part that begins here ends. */
static int64_t end_of_part(const tti_editor *editor, int64_t at, int64_t end)
{
    int64_t found;

    if (end - at <= LONGEST)
        return end;
    found = last_byte(editor, at + LEAST, at + USUAL, '\n');
    if (found < 0) /* a very long line */
        found = last_byte(editor, at + USUAL - NEAR, at + USUAL, ' ');
    return found >= 0 ? found + 1 : tti_editor_whole(editor, at + USUAL);
}

/* What is known tells most about the rest. */
typedef struct {
    int64_t rows, bytes;
} density;

static density density_of(const tti_breaks *breaks)
{
    density all = {0, 0};

    for (int i = 0; i < breaks->count; i++) {
        if (breaks->parts[i].is_known) {
            all.rows += breaks->parts[i].rows;
            all.bytes += breaks->parts[i].length;
        }
    }
    return all.bytes > 0 ? all : (density){1, LETTERS_IN_A_ROW};
}

static int guess(density density, int length)
{
    return (int)(length * density.rows / density.bytes) + 1;
}

/* Divides this part of the text, and puts what comes out at this place of the list. There is
 * room. Returns how many parts there are. */
static int divide(tti_breaks *breaks, const tti_editor *editor, density density, int place,
                  int64_t from, int64_t to)
{
    int count = 0;

    do {
        int64_t end = end_of_part(editor, from, to);
        int length = (int)(end - from);
        breaks->parts[place + count++] = (tti_part){length, guess(density, length), 0};
        from = end;
    } while (from < to);
    return count;
}

int tti_breaks_set(tti_breaks *breaks, const tti_editor *editor)
{
    int error = make_room(breaks, editor->text.length / LEAST + 1);

    if (error != 0)
        return error;
    forget_near(breaks);
    breaks->count = divide(breaks, editor, (density){1, LETTERS_IN_A_ROW}, 0, 0,
                           editor->text.length);
    breaks->unknown = breaks->count;
    breaks->next = 0;
    breaks->rows = tti_breaks_before(breaks, breaks->count);
    return 0;
}

/* Does the text only seem to have a very long line where this part ends? Then the change
 * has made it short, and the row must not end early there. */
static int ends_badly(const tti_editor *editor, int64_t from, int64_t to)
{
    if (to - from < LEAST)
        return 1;
    from = to - LEAST;
    return last_byte(editor, to - 1, to, '\n') < 0 && last_byte(editor, from, to, '\n') >= 0;
}

/* The parts that the change touches are divided anew, with a byte on both sides: a letter or
 * a line break may have grown together. */
int tti_breaks_change(tti_breaks *breaks, const tti_editor *editor, int *first_new)
{
    int64_t at = editor->changed_at;
    int64_t old_end = editor->changed_to - editor->changed_by;
    int first = tti_breaks_part_at(breaks, at > 0 ? at - 1 : 0);
    int last = tti_breaks_part_at(breaks, old_end);
    int64_t from = 0;
    int64_t to;
    int left; /* the parts after them */
    int place;
    int count;
    density known = density_of(breaks);

    for (int i = 0; i < first; i++)
        from += breaks->parts[i].length;
    to = from + editor->changed_by;
    for (int i = first; i <= last; i++)
        to += breaks->parts[i].length;
    while (last + 1 < breaks->count && ends_badly(editor, from, to))
        to += breaks->parts[++last].length;
    for (int i = first; i <= last; i++) {
        breaks->rows -= breaks->parts[i].rows;
        breaks->unknown -= !breaks->parts[i].is_known;
    }
    left = breaks->count - last - 1;
    /* Behind everything that dividing can need. */
    place = breaks->room - left;
    memmove(breaks->parts + place, breaks->parts + last + 1, (size_t)left * sizeof(tti_part));
    count = divide(breaks, editor, known, first, from, to);
    memmove(breaks->parts + first + count, breaks->parts + place,
            (size_t)left * sizeof(tti_part));
    for (int i = first; i < first + count; i++)
        breaks->rows += breaks->parts[i].rows;
    breaks->count = first + count + left;
    breaks->unknown += count;
    breaks->next = first < breaks->next ? first : breaks->next;
    /* A row that begins before the change still begins there. */
    if (breaks->near.part > first || breaks->near.part_at + breaks->near.start > at ||
        (breaks->near.part == first && breaks->near.start >= breaks->parts[first].length))
        forget_near(breaks);
    *first_new = first;
    return count;
}

/* ---- Counting ---- */

void tti_breaks_fit(tti_breaks *breaks, int width)
{
    breaks->width = width;
    forget_near(breaks);
    for (int i = 0; i < breaks->count; i++)
        breaks->parts[i].is_known = 0;
    breaks->unknown = breaks->count;
    breaks->next = 0;
}

void tti_breaks_guess(tti_breaks *breaks)
{
    density known = density_of(breaks);

    for (int i = 0; i < breaks->count; i++) {
        tti_part *part = &breaks->parts[i];
        if (!part->is_known)
            part->rows = guess(known, part->length);
    }
    breaks->rows = tti_breaks_before(breaks, breaks->count);
}

static const char *bytes_of(const tti_breaks *breaks, const tti_editor *editor,
                            const tti_row *row)
{
    return tti_pieces_view(&editor->text, row->part_at, breaks->parts[row->part].length);
}

/* What follows a line break at the end belongs to the next part, if there is one. */
static void end_in_part(const tti_breaks *breaks, tti_row *row)
{
    if (row->next == breaks->parts[row->part].length && row->part + 1 < breaks->count)
        row->next = -1;
}

/* The length of a row and where the next one is, if its start is right. */
static void complete(const tti_breaks *breaks, const char *bytes, tti_row *row)
{
    row->length = tti_edited_row(bytes, breaks->parts[row->part].length, row->start,
                                 breaks->width, &row->next);
    end_in_part(breaks, row);
}

/* The same for a single row, without having all bytes of its part in one place. */
static void complete_alone(const tti_breaks *breaks, const tti_editor *editor, tti_row *row)
{
    enum { ENOUGH = 1024 };
    int64_t start = row->part_at + row->start;
    int left = breaks->parts[row->part].length - row->start;
    /* Not within a letter: its parts would be wider than it is. */
    int length = left < ENOUGH ? left : (int)(tti_editor_whole(editor, start + ENOUGH) - start);

    for (;;) {
        const char *bytes = tti_pieces_view(&editor->text, start, length);
        row->length = tti_edited_row(bytes, length, 0, breaks->width, &row->next);
        if (length == left || row->next >= 0)
            break;
        length = left; /* it is longer than most */
    }
    row->next += row->next < 0 ? 0 : row->start;
    end_in_part(breaks, row);
}

static tti_row first_row(const tti_breaks *breaks, int part)
{
    tti_row row = {part, 0, 0, 0, 0, 0};

    for (int i = 0; i < part; i++) {
        row.part_at += breaks->parts[i].length;
        row.number += breaks->parts[i].rows;
    }
    return row;
}

/* Moves on by a row of the same part, if there is one. */
static int go_on(tti_breaks *breaks, const char *bytes, tti_row *row, int *place)
{
    if (row->next < 0)
        return 0;
    row->start = row->next;
    row->number++;
    ++*place;
    if (bytes[row->start - 1] == '\n') {
        breaks->near.part = row->part;
        breaks->near.part_at = row->part_at;
        breaks->near.start = row->start;
        breaks->near.row = *place;
    }
    complete(breaks, bytes, row);
    return 1;
}

/* Its first row, or the one that is remembered if it is not after this place. place is its
 * number in the part. */
static tti_row start_in(tti_breaks *breaks, const char **bytes, const tti_editor *editor,
                        int part, int64_t most_at, int64_t most_row, int *place)
{
    tti_row row = first_row(breaks, part);

    *place = 0;
    if (breaks->near.part == part && breaks->near.start > 0 &&
        row.part_at + breaks->near.start <= most_at && breaks->near.row <= most_row - row.number) {
        row.start = breaks->near.start;
        row.number += breaks->near.row;
        *place = breaks->near.row;
    }
    *bytes = bytes_of(breaks, editor, &row);
    complete(breaks, *bytes, &row);
    return row;
}

static void pass_known(tti_breaks *breaks)
{
    while (breaks->next < breaks->count && breaks->parts[breaks->next].is_known)
        breaks->next++;
}

int tti_breaks_count(tti_breaks *breaks, const tti_editor *editor, int part)
{
    int before = breaks->parts[part].rows;
    const char *bytes;
    int place;
    tti_row row = start_in(breaks, &bytes, editor, part, INT64_MAX, INT64_MAX, &place);
    int rows;

    while (go_on(breaks, bytes, &row, &place))
        ;
    rows = place + 1;
    breaks->unknown -= !breaks->parts[part].is_known;
    breaks->parts[part].is_known = 1;
    breaks->parts[part].rows = rows;
    breaks->rows += rows - before;
    pass_known(breaks);
    return rows - before;
}

/* ---- Finding ---- */

int64_t tti_breaks_before(const tti_breaks *breaks, int part)
{
    int64_t rows = 0;

    for (int i = 0; i < part; i++)
        rows += breaks->parts[i].rows;
    return rows;
}

int tti_breaks_part_at(const tti_breaks *breaks, int64_t at)
{
    int part = 0;

    while (part + 1 < breaks->count && at >= breaks->parts[part].length)
        at -= breaks->parts[part++].length;
    return part;
}

int tti_breaks_part_of(const tti_breaks *breaks, int64_t number)
{
    int part = 0;

    while (part + 1 < breaks->count && number >= breaks->parts[part].rows)
        number -= breaks->parts[part++].rows;
    return part;
}

tti_row tti_row_at(tti_breaks *breaks, const tti_editor *editor, int64_t at)
{
    const char *bytes;
    int place;
    tti_row row = start_in(breaks, &bytes, editor, tti_breaks_part_at(breaks, at), at,
                           INT64_MAX, &place);

    while (row.next >= 0 && row.part_at + row.next <= at)
        go_on(breaks, bytes, &row, &place);
    return row;
}

tti_row tti_row_numbered(tti_breaks *breaks, const tti_editor *editor, int64_t number)
{
    const char *bytes;
    int place;
    tti_row row = start_in(breaks, &bytes, editor, tti_breaks_part_of(breaks, number),
                           INT64_MAX, number, &place);

    while (row.next >= 0 && row.number < number)
        go_on(breaks, bytes, &row, &place);
    return row;
}

int tti_row_next(const tti_breaks *breaks, const tti_editor *editor, tti_row *row)
{
    if (row->next < 0) {
        if (row->part + 1 >= breaks->count)
            return 0;
        row->part_at += breaks->parts[row->part++].length;
        row->next = 0;
    }
    row->start = row->next;
    row->number++;
    complete_alone(breaks, editor, row);
    return 1;
}

/* ---- From the start ---- */

/* How many rows of the first part begin before end. In the text, the part still begins at at:
 * what is before it is taken away later. */
static int rows_before(const tti_breaks *breaks, const tti_editor *editor, int64_t at, int64_t end)
{
    const tti_part *part = &breaks->parts[0];
    tti_row row = {0, at, 0, 0, 0, 0};
    int rows = 0;

    if (!part->is_known) /* then it stays a guess */
        return (int)(part->rows * end / part->length);
    for (; row.next >= 0 && row.next < end; rows++) {
        row.start = row.next;
        complete_alone(breaks, editor, &row);
    }
    return rows;
}

/* The remembered row is mostly at the other end of the text, and stays. */
static void drop_from_near(tti_breaks *breaks, int parts, int64_t length, int bytes, int rows)
{
    breaks->near.part -= parts;
    breaks->near.part_at -= length;
    if (breaks->near.part == 0) {
        breaks->near.part_at = 0;
        breaks->near.start -= bytes;
        breaks->near.row -= rows;
    }
    /* What was guessed to go does not tell which row it is now. */
    if (breaks->near.part < 0 || breaks->near.start <= 0 ||
        (breaks->near.part == 0 && !breaks->parts[0].is_known))
        forget_near(breaks);
}

int64_t tti_breaks_drop(tti_breaks *breaks, const tti_editor *editor, int64_t length)
{
    int64_t left = length;
    int64_t rows = 0;
    int parts = 0;
    int gone = 0; /* rows of the part that stays */
    tti_part *part;

    while (parts + 1 < breaks->count && left >= breaks->parts[parts].length) {
        breaks->unknown -= !breaks->parts[parts].is_known;
        left -= breaks->parts[parts].length;
        rows += breaks->parts[parts++].rows;
    }
    breaks->count -= parts;
    memmove(breaks->parts, breaks->parts + parts, (size_t)breaks->count * sizeof(tti_part));
    breaks->next = breaks->next > parts ? breaks->next - parts : 0;
    pass_known(breaks);
    part = &breaks->parts[0];
    if (left > 0) {
        gone = rows_before(breaks, editor, length - left, left);
        gone = gone < part->rows ? gone : part->rows - 1; /* also an empty text has a row */
        part->length -= (int)left;
        part->rows -= gone;
    }
    drop_from_near(breaks, parts, length, (int)left, gone);
    breaks->rows -= rows + gone;
    return rows + gone;
}
