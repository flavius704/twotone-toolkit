/* What tests need to know about the inside of text areas and of the clipboard. */
#ifndef AREA_ROWS_H
#define AREA_ROWS_H

#include "area.h"
#include "clipboard.h"
#include "item.h"

#include <stdlib.h>
#include <string.h>

/* Where all rows begin, by going through them; and how many there are. */
static inline int64_t *all_rows(tti_field *field, int64_t *count)
{
    int64_t room = 1024;
    int64_t *starts = malloc((size_t)room * sizeof *starts);
    tti_row row = tti_row_numbered(&field->breaks, &field->editor, 0);

    *count = 0;
    do {
        if (*count == room)
            starts = realloc(starts, (size_t)(room *= 2) * sizeof *starts);
        if (starts == NULL)
            abort();
        starts[(*count)++] = row.part_at + row.start;
    } while (tti_row_next(&field->breaks, &field->editor, &row));
    return starts;
}

static inline int64_t row_start(tti_field *field, int64_t number)
{
    tti_row row = tti_row_numbered(&field->breaks, &field->editor, number);

    return row.part_at + row.start;
}

/* Are the rows that were kept after changes the same as after breaking everything? Not for
 * a text with a line of more than 32 KB: there, a row can end early at other places. */
static inline int is_broken_right(int item)
{
    tti_field *field = tti_items[item].field;
    int width = field->breaks.width;
    int64_t count, again;
    int64_t *before = all_rows(field, &count);
    int64_t *after;
    int is_right = count == field->breaks.rows;

    field->breaks.width = -1;
    tti_field_fit(item);
    after = all_rows(field, &again);
    is_right = is_right && field->breaks.width == width && again == count &&
               memcmp(before, after, (size_t)count * sizeof *before) == 0;
    free(before);
    free(after);
    return is_right;
}

static inline void offer(int which, const char *bytes)
{
    tti_pieces text = {0};

    if (tti_pieces_append(&text, bytes, (int64_t)strlen(bytes)) != 0)
        abort();
    tti_clipboard_offer(which, &text, 0, text.length);
    tti_pieces_free(&text);
}

static inline int is_offered(int which, const char *bytes)
{
    const tti_pieces *text = tti_clipboard_content(which);

    return text != NULL && tti_pieces_equal(text, bytes, (int64_t)strlen(bytes));
}

#endif
