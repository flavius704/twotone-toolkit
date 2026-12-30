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

enum { WORD = 8 };

/* One bit for each of the eight bytes that is this one. */
static uint64_t which_are(const char *bytes, char wanted)
{
    const uint64_t low = 0x7F7F7F7F7F7F7F7Fu;
    uint64_t word;

    memcpy(&word, bytes, WORD);
    word ^= 0x0101010101010101u * (unsigned char)wanted;
    /* The highest bit of a byte is 0 only if the byte is. */
    return ~(((word & low) + low) | word | low) >> 7;
}

static int bits_in(uint64_t bits) { return (int)(bits * 0x0101010101010101u >> 56); }

/* A break is never on the border of two parts: \r\n is one letter. Every byte of a large paste
 * comes through here while the user waits, so it takes eight at once. */
static void count_feeds(const tti_editor *editor, int64_t from, tti_part *part)
{
    int64_t length;
    char before = '\0';
    int feeds = 0;
    int returns = 0;

    for (int64_t to = from + part->length; from < to; from += length) {
        const char *bytes = tti_pieces_at(&editor->text, from, &length);
        int64_t i = 1;
        length = length < to - from ? length : to - from;
        feeds += bytes[0] == '\n';
        returns += bytes[0] == '\n' && before == '\r';
        for (; i + WORD <= length; i += WORD) {
            uint64_t found = which_are(bytes + i, '\n');
            if (found == 0)
                continue;
            feeds += bits_in(found);
            returns += bits_in(found & which_are(bytes + i - 1, '\r'));
        }
        for (; i < length; i++) {
            feeds += bytes[i] == '\n';
            returns += bytes[i] == '\n' && bytes[i - 1] == '\r';
        }
        before = bytes[length - 1];
    }
    part->feeds = feeds;
    part->returns = returns;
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
        tti_part *part = &breaks->parts[place + count++];
        memset(part, 0, sizeof *part);
        part->length = length;
        if (!breaks->is_log)
            count_feeds(editor, from, part);
        part->rows = breaks->is_unbroken ? part->feeds : guess(density, length);
        from = end;
    } while (from < to);
    return count;
}

/* Without word wrap, one row more than there are breaks. */
static void sum_rows(tti_breaks *breaks)
{
    breaks->rows = tti_breaks_before(breaks, breaks->count) + breaks->is_unbroken;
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
    sum_rows(breaks);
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

static void forget(tti_breaks *breaks)
{
    forget_near(breaks);
    for (int i = 0; i < breaks->count; i++)
        breaks->parts[i].is_known = 0;
    breaks->unknown = breaks->count;
    breaks->next = 0;
}

void tti_breaks_fit(tti_breaks *breaks, int width)
{
    breaks->width = width;
    if (!breaks->is_unbroken)
        forget(breaks);
}

void tti_breaks_look(tti_breaks *breaks, const tti_font *font, int is_unbroken)
{
    breaks->font = font;
    breaks->is_unbroken = is_unbroken;
    forget(breaks);
    tti_breaks_guess(breaks);
}

void tti_breaks_guess(tti_breaks *breaks)
{
    density known = density_of(breaks);

    for (int i = 0; i < breaks->count; i++) {
        tti_part *part = &breaks->parts[i];
        if (breaks->is_unbroken)
            part->rows = part->feeds;
        else if (!part->is_known)
            part->rows = guess(known, part->length);
    }
    sum_rows(breaks);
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
    int next;

    row->length = tti_edited_row(breaks->font, bytes, breaks->parts[row->part].length,
                                 row->start, breaks->width, &next);
    row->next = next;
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
    int next;

    for (;;) {
        const char *bytes = tti_pieces_view(&editor->text, start, length);
        row->length = tti_edited_row(breaks->font, bytes, length, 0, breaks->width, &next);
        if (length == left || next >= 0)
            break;
        length = left; /* it is longer than most */
    }
    row->next = next < 0 ? -1 : next + row->start;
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
    row->start = (int)row->next;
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

static int64_t start_of(const tti_breaks *breaks, int part)
{
    int64_t at = 0;

    for (int i = 0; i < part; i++)
        at += breaks->parts[i].length;
    return at;
}

/* Letters as the cursor takes them, and bytes that belong to none. */
static int letters_in(const char *bytes, int length, int *invalid)
{
    const char *end = bytes + length;
    int letters = 0;

    while (bytes < end) {
        const char *here = bytes;
        int32_t code;
        if (*here == ' ') { /* at each letter, this would look at the same ones again */
            bytes += tti_plain_letters(bytes, end);
            letters += (int)(bytes - here);
        }
        if (bytes == end)
            break;
        here = bytes;
        if (*here > '\r' && *here < 0x7F) { /* most of the others */
            letters++;
            bytes++;
            continue;
        }
        code = tti_next_within(&bytes, end);
        *invalid += code < 0 && *here != '\0';
        letters += !tti_is_mark(code) && !(code == '\r' && bytes < end && *bytes == '\n');
    }
    return letters;
}

/* How wide the lines of a part are. */
static void measure(tti_part *part, const char *bytes, const tti_font *font)
{
    const char *end = bytes + part->length;
    int number = 0;

    part->first = part->last = part->widest = 0;
    while (bytes < end) {
        const char *feed = memchr(bytes, '\n', (size_t)(end - bytes));
        const char *stop = feed == NULL ? end : feed;
        int width;
        if (feed != NULL && feed > bytes && feed[-1] == '\r')
            stop--;
        width = tti_edited_width(font, bytes, (int)(stop - bytes), 0);
        if (number == 0)
            part->first = width;
        else if (feed == NULL)
            part->last = width;
        else if (width > part->widest)
            part->widest = width;
        number++;
        bytes = feed == NULL ? end : feed + 1;
    }
}

static int count_rows(tti_breaks *breaks, const tti_editor *editor, int part)
{
    const char *bytes;
    int place;
    tti_row row = start_in(breaks, &bytes, editor, part, INT64_MAX, INT64_MAX, &place);

    while (go_on(breaks, bytes, &row, &place))
        ;
    return place + 1;
}

int tti_breaks_count(tti_breaks *breaks, const tti_editor *editor, int number)
{
    tti_part *part = &breaks->parts[number];
    int before = part->rows;
    const char *bytes;

    if (!breaks->is_log && (!part->is_read || breaks->is_unbroken)) {
        bytes = tti_pieces_view(&editor->text, start_of(breaks, number), part->length);
        part->invalid = 0;
        part->letters = letters_in(bytes, part->length, &part->invalid);
        part->is_read = 1;
        if (breaks->is_unbroken)
            measure(part, bytes, breaks->font);
    }
    if (!breaks->is_unbroken)
        part->rows = count_rows(breaks, editor, number);
    breaks->rows += part->rows - before;
    breaks->unknown -= !part->is_known;
    part->is_known = 1;
    pass_known(breaks);
    return part->rows - before;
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

/* ---- Lines ---- */

int64_t tti_breaks_lines(const tti_breaks *breaks)
{
    int64_t lines = 1;

    for (int i = 0; i < breaks->count; i++)
        lines += breaks->parts[i].feeds;
    return lines;
}

int64_t tti_breaks_returns(const tti_breaks *breaks)
{
    int64_t returns = 0;

    for (int i = 0; i < breaks->count; i++)
        returns += breaks->parts[i].returns;
    return returns;
}

int64_t tti_breaks_invalid(const tti_breaks *breaks)
{
    int64_t invalid = 0;

    for (int i = 0; i < breaks->count; i++) {
        if (!breaks->parts[i].is_read)
            return -1;
        invalid += breaks->parts[i].invalid;
    }
    return invalid;
}

int64_t tti_breaks_line_at(const tti_breaks *breaks, const tti_editor *editor, int64_t at,
                           int64_t *start)
{
    int part = tti_breaks_part_at(breaks, at);
    int64_t part_at = start_of(breaks, part);
    int64_t feed = last_byte(editor, part_at, at, '\n');
    int64_t line = 0;

    if (feed >= 0) {
        tti_part before = {.length = (int)(feed + 1 - part_at)};
        count_feeds(editor, part_at, &before);
        line = before.feeds;
    }
    for (int i = part - 1; i >= 0; i--) {
        part_at -= breaks->parts[i].length;
        line += breaks->parts[i].feeds;
        if (feed < 0 && breaks->parts[i].feeds > 0)
            feed = last_byte(editor, part_at, part_at + breaks->parts[i].length, '\n');
    }
    *start = feed + 1;
    return line;
}

/* The first line break from this place on, which lies in this part. -1 if there is none. */
static int64_t next_feed(const tti_breaks *breaks, const tti_editor *editor, int part,
                         int64_t part_at, int64_t from)
{
    for (; part < breaks->count; part++) {
        int64_t end = part_at + breaks->parts[part].length;
        if (breaks->parts[part].feeds > 0) {
            const char *bytes = tti_pieces_view(&editor->text, from, (int)(end - from));
            const char *feed = memchr(bytes, '\n', (size_t)(end - from));
            if (feed != NULL)
                return from + (feed - bytes);
        }
        from = part_at = end;
    }
    return -1;
}

int64_t tti_breaks_line_start(const tti_breaks *breaks, const tti_editor *editor, int64_t line)
{
    int64_t part_at = 0;
    int part = 0;
    const char *bytes;

    while (part + 1 < breaks->count && line > breaks->parts[part].feeds) {
        line -= breaks->parts[part].feeds;
        part_at += breaks->parts[part++].length;
    }
    if (line <= 0)
        return 0;
    if (line > breaks->parts[part].feeds)
        line = breaks->parts[part].feeds; /* after the last one */
    bytes = tti_pieces_view(&editor->text, part_at, breaks->parts[part].length);
    for (int i = 0; i < breaks->parts[part].length; i++)
        if (bytes[i] == '\n' && --line == 0)
            return part_at + i + 1;
    return part_at;
}

int64_t tti_breaks_letters(const tti_breaks *breaks, const tti_editor *editor, int64_t from,
                           int64_t to)
{
    int part = tti_breaks_part_at(breaks, from);
    int64_t part_at = start_of(breaks, part);
    int64_t letters = 0;
    int invalid = 0;

    while (from < to) {
        int64_t end = part_at + breaks->parts[part].length;
        if (from == part_at && end <= to) {
            if (!breaks->parts[part].is_read)
                return -1;
            letters += breaks->parts[part].letters;
        } else {
            int length = (int)((end < to ? end : to) - from);
            letters += letters_in(tti_pieces_view(&editor->text, from, length), length, &invalid);
        }
        from = part_at = end;
        part++;
    }
    return letters;
}

/* Without word wrap: the row of the line that begins there. */
static tti_row line_row(const tti_breaks *breaks, const tti_editor *editor, int64_t start,
                        int64_t number)
{
    tti_row row = {0, 0, 0, 0, -1, number};
    int64_t feed;
    char before = '\0';

    row.part = tti_breaks_part_at(breaks, start);
    row.part_at = start_of(breaks, row.part);
    row.start = (int)(start - row.part_at);
    feed = next_feed(breaks, editor, row.part, row.part_at, start);
    if (feed < 0) {
        row.length = editor->text.length - start;
        return row;
    }
    if (feed > start)
        tti_pieces_copy(&editor->text, feed - 1, &before, 1);
    row.length = feed - start - (before == '\r');
    row.next = feed + 1 - row.part_at;
    return row;
}

/* ---- Rows ---- */

tti_row tti_row_at(tti_breaks *breaks, const tti_editor *editor, int64_t at)
{
    const char *bytes;
    int place;
    int64_t start;
    tti_row row;

    if (breaks->is_unbroken) {
        int64_t line = tti_breaks_line_at(breaks, editor, at, &start);
        return line_row(breaks, editor, start, line);
    }
    row = start_in(breaks, &bytes, editor, tti_breaks_part_at(breaks, at), at,
                           INT64_MAX, &place);

    while (row.next >= 0 && row.part_at + row.next <= at)
        go_on(breaks, bytes, &row, &place);
    return row;
}

tti_row tti_row_numbered(tti_breaks *breaks, const tti_editor *editor, int64_t number)
{
    const char *bytes;
    int place;
    tti_row row;

    if (breaks->is_unbroken)
        return line_row(breaks, editor, tti_breaks_line_start(breaks, editor, number),
                        number < breaks->rows ? number : breaks->rows - 1);
    row = start_in(breaks, &bytes, editor, tti_breaks_part_of(breaks, number), INT64_MAX,
                   number, &place);

    while (row.next >= 0 && row.number < number)
        go_on(breaks, bytes, &row, &place);
    return row;
}

int tti_row_next(const tti_breaks *breaks, const tti_editor *editor, tti_row *row)
{
    if (breaks->is_unbroken) {
        if (row->next < 0)
            return 0;
        *row = line_row(breaks, editor, row->part_at + row->next, row->number + 1);
        return 1;
    }
    if (row->next < 0) {
        if (row->part + 1 >= breaks->count)
            return 0;
        row->part_at += breaks->parts[row->part++].length;
        row->next = 0;
    }
    row->start = (int)row->next;
    row->number++;
    complete_alone(breaks, editor, row);
    return 1;
}

/* ---- Along a row ---- */

/* How wide all of this part is, which has no line break. */
static int width_of(tti_breaks *breaks, const tti_editor *editor, int part)
{
    if (!breaks->parts[part].is_known)
        tti_breaks_count(breaks, editor, part);
    return breaks->parts[part].first;
}

/* Goes along the row, part by part, until one of the two is reached. */
static int64_t walk(tti_breaks *breaks, const tti_editor *editor, const tti_row *row,
                    int64_t most_at, int64_t *x)
{
    int part = row->part;
    int64_t part_at = row->part_at;
    int64_t at = part_at + row->start;
    int64_t end = at + row->length < most_at ? at + row->length : most_at;
    int64_t passed = 0;

    for (;;) {
        int64_t part_end = part_at + breaks->parts[part].length;
        int64_t stop = part_end < end ? part_end : end;
        int length = (int)(stop - at);
        const char *bytes = NULL;
        int width;
        if (at == part_at && part_end < end) { /* there are many of them in a very long line */
            width = width_of(breaks, editor, part);
        } else {
            bytes = tti_pieces_view(&editor->text, at, length);
            width = tti_edited_width(breaks->font, bytes, length, 0);
        }
        if (passed + width >= *x) {
            int place;
            bytes = tti_pieces_view(&editor->text, at, length);
            place = tti_edited_place(breaks->font, bytes, length, 0, (int)(*x - passed));
            *x = passed + tti_edited_width(breaks->font, bytes, place, 0);
            return at + place;
        }
        passed += width;
        at = part_at = part_end;
        if (stop == end || ++part == breaks->count) {
            *x = passed;
            return stop;
        }
    }
}

int64_t tti_row_x(tti_breaks *breaks, const tti_editor *editor, const tti_row *row, int64_t at)
{
    int64_t x = INT64_MAX;

    walk(breaks, editor, row, at, &x);
    return x;
}

int64_t tti_row_place(tti_breaks *breaks, const tti_editor *editor, const tti_row *row,
                      int64_t *x)
{
    return walk(breaks, editor, row, INT64_MAX, x);
}

int64_t tti_breaks_widest(const tti_breaks *breaks)
{
    int64_t widest = 0;
    int64_t line = 0; /* that is not at its end yet */

    for (int i = 0; i < breaks->count; i++) {
        const tti_part *part = &breaks->parts[i];
        if (!part->is_known) {
            line = 0;
            continue;
        }
        line += part->first;
        widest = line > widest ? line : widest;
        widest = part->widest > widest ? part->widest : widest;
        if (part->feeds > 0)
            line = part->last;
        widest = line > widest ? line : widest;
    }
    return widest;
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
