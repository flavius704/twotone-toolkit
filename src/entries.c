#include "entries.h"
#include "compare.h"
#include "font.h"
#include "twotone.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

tti_entries *tti_entries_new(int columns)
{
    tti_entries *entries = calloc(1, sizeof *entries);

    if (entries == NULL)
        return NULL;
    entries->headings = calloc((size_t)columns, sizeof *entries->headings);
    if (entries->headings == NULL) {
        free(entries);
        return NULL;
    }
    entries->columns = columns;
    entries->sorted = entries->anchor = entries->wanted = entries->at_heading = -1;
    return entries;
}

static int sorts_itself(const tti_entries *entries)
{
    return entries->sorted >= 0 && (entries->headings[entries->sorted].flags &
                                    (TT_COLUMN_SORT_TEXT | TT_COLUMN_SORT_NUMBER)) != 0;
}

static void forget_order(tti_entries *entries)
{
    free(entries->order);
    free(entries->places);
    entries->order = entries->places = NULL;
}

void tti_entries_free(tti_entries *entries)
{
    if (entries == NULL)
        return;
    for (int i = 0; i < entries->columns; i++)
        free(entries->headings[i].heading);
    forget_order(entries);
    free(entries->headings);
    free(entries->starts);
    free(entries->table);
    free(entries->bytes);
    free(entries);
}

/* ---- Texts ---- */

const char *tti_entries_text(const tti_entries *entries, int number, int column)
{
    int start = entries->starts[(size_t)number * (size_t)entries->columns + (size_t)column];

    return start < 0 ? "" : entries->bytes + start;
}

/* Room for more bytes at the end. When it is full, the texts are packed without what was
 * lost, and get as much room again. 0, or an error. */
static int make_room(tti_entries *entries, size_t more)
{
    size_t needed = (size_t)(entries->used - entries->lost) + more;
    size_t texts = (size_t)entries->count * (size_t)entries->columns;
    size_t size = 2 * needed + texts; /* or many empty texts would be packed too often */
    char *bytes;
    int used = 0;

    if (more <= (size_t)(entries->size - entries->used))
        return 0;
    if (size > INT_MAX)
        return TT_ERROR_FULL;
    bytes = malloc(size);
    if (bytes == NULL)
        return TT_ERROR_MEMORY;
    for (size_t i = 0; i < texts; i++) {
        if (entries->starts[i] >= 0) {
            size_t length = strlen(entries->bytes + entries->starts[i]) + 1;
            memcpy(bytes + used, entries->bytes + entries->starts[i], length);
            entries->starts[i] = used;
            used += (int)length;
        }
    }
    free(entries->bytes);
    entries->bytes = bytes;
    entries->size = (int)size;
    entries->used = used;
    entries->lost = 0;
    return 0;
}

/* The bytes of this text are not needed any more. */
static void lose(tti_entries *entries, size_t which)
{
    if (entries->starts[which] >= 0)
        entries->lost += (int)strlen(entries->bytes + entries->starts[which]) + 1;
    entries->starts[which] = -1;
}

int tti_entries_set(tti_entries *entries, int number, int column, const char *text)
{
    size_t which = (size_t)number * (size_t)entries->columns + (size_t)column;
    size_t length = strlen(text) + 1;
    int width = tti_text_width(&tti_font_normal, text);
    int error = make_room(entries, length);

    if (error != 0)
        return error;
    lose(entries, which);
    if (length > 1) {
        memcpy(entries->bytes + entries->used, text, length);
        entries->starts[which] = entries->used;
        entries->used += (int)length;
    }
    if (width > entries->headings[column].widest)
        entries->headings[column].widest = width;
    if (column == entries->sorted && sorts_itself(entries))
        entries->is_stale = 1;
    return 0;
}

/* ---- Entries ---- */

/* Larger tables for the next entry. What was enlarged stays so, also after an error. */
static int make_table_room(tti_entries *entries)
{
    size_t room = entries->room == 0 ? 8 : (size_t)entries->room * 2;
    tti_entry *table = realloc(entries->table, room * sizeof *table);
    int *starts;

    if (table == NULL)
        return TT_ERROR_MEMORY;
    entries->table = table;
    starts = realloc(entries->starts, room * (size_t)entries->columns * sizeof *starts);
    if (starts == NULL)
        return TT_ERROR_MEMORY;
    entries->starts = starts;
    if (entries->order != NULL) {
        int *order = realloc(entries->order, room * sizeof *order);
        int *places;
        if (order == NULL)
            return TT_ERROR_MEMORY;
        entries->order = order;
        places = realloc(entries->places, room * sizeof *places);
        if (places == NULL)
            return TT_ERROR_MEMORY;
        entries->places = places;
    }
    entries->room = (int)room;
    return 0;
}

int tti_entries_add(tti_entries *entries, const char *text)
{
    int number = entries->count;
    int error;

    if (number == TTI_ENTRIES_MOST)
        return TT_ERROR_FULL;
    if (number == entries->room && (error = make_table_room(entries)) != 0)
        return error;
    entries->table[number] = (tti_entry){0, 0, 0, 0, 0};
    for (int i = 0; i < entries->columns; i++)
        entries->starts[(size_t)number * (size_t)entries->columns + (size_t)i] = -1;
    error = tti_entries_set(entries, number, 0, text);
    if (error != 0)
        return error;
    if (entries->order != NULL)
        entries->order[number] = entries->places[number] = number;
    if (sorts_itself(entries))
        entries->is_stale = 1;
    return entries->count++;
}

void tti_entries_remove(tti_entries *entries, int number)
{
    size_t columns = (size_t)entries->columns;
    size_t after = (size_t)(entries->count - number - 1);

    for (size_t i = 0; i < columns; i++)
        lose(entries, (size_t)number * columns + i);
    memmove(entries->table + number, entries->table + number + 1, after * sizeof *entries->table);
    memmove(entries->starts + (size_t)number * columns,
            entries->starts + ((size_t)number + 1) * columns,
            after * columns * sizeof *entries->starts);
    entries->count--;
    if (entries->order != NULL) {
        int kept = 0;
        for (int i = 0; i <= entries->count; i++) {
            int each = entries->order[i];
            if (each != number)
                entries->order[kept++] = each > number ? each - 1 : each;
        }
        for (int i = 0; i < entries->count; i++)
            entries->places[entries->order[i]] = i;
    }
}

void tti_entries_clear(tti_entries *entries)
{
    entries->count = entries->used = entries->lost = 0;
    for (int i = 0; i < entries->columns; i++)
        entries->headings[i].widest = 0;
    forget_order(entries);
    entries->anchor = entries->wanted = -1;
}

/* ---- Order ---- */

int tti_entries_at(const tti_entries *entries, int place)
{
    return entries->order == NULL ? place : entries->order[place];
}

int tti_entries_place(const tti_entries *entries, int number)
{
    return entries->places == NULL ? number : entries->places[number];
}

/* Two tables as large as the others. Before that, there were none. */
static int make_order(tti_entries *entries)
{
    size_t room = (size_t)entries->room;

    if (entries->order != NULL || room == 0)
        return 0;
    entries->order = malloc(room * sizeof *entries->order);
    entries->places = malloc(room * sizeof *entries->places);
    if (entries->order == NULL || entries->places == NULL) {
        forget_order(entries);
        return TT_ERROR_MEMORY;
    }
    return 0;
}

int tti_entries_arrange(tti_entries *entries, const int *numbers)
{
    size_t count = (size_t)entries->count;
    int *places = malloc((count + 1) * sizeof *places);
    int is_good = 1;

    if (places == NULL)
        return TT_ERROR_MEMORY;
    for (size_t i = 0; i < count; i++)
        places[i] = -1;
    for (size_t i = 0; i < count && is_good; i++) {
        is_good = numbers[i] >= 0 && numbers[i] < entries->count && places[numbers[i]] < 0;
        if (is_good)
            places[numbers[i]] = (int)i;
    }
    if (!is_good || make_order(entries) != 0) {
        free(places);
        return is_good ? TT_ERROR_MEMORY : TT_ERROR_VALUE;
    }
    if (count > 0) {
        memcpy(entries->order, numbers, count * sizeof *numbers);
        memcpy(entries->places, places, count * sizeof *places);
    }
    free(places);
    return 0;
}

void tti_entries_sort(tti_entries *entries, int column, int descending)
{
    entries->sorted = column;
    entries->descending = descending;
    entries->is_stale = sorts_itself(entries);
    if (column < 0)
        forget_order(entries);
}

static int sorts_by_number(const tti_entries *entries)
{
    return entries->headings[entries->sorted].flags & TT_COLUMN_SORT_NUMBER;
}

/* For tti_keys_make(). */
static const char *text_to_sort(const void *entries, int entry)
{
    return tti_entries_text(entries, entry, ((const tti_entries *)entries)->sorted);
}

static int compare(const tti_entries *entries, const tti_keys *keys, int a, int b)
{
    const char *first = tti_entries_text(entries, a, entries->sorted);
    const char *second = tti_entries_text(entries, b, entries->sorted);
    int result = sorts_by_number(entries) ? tti_compare_numbers(first, second)
                                          : tti_keys_compare(keys, a, first, b, second);

    return entries->descending ? -result : result;
}

/* Merges two sorted parts that lie beside each other. Of equal ones, the first stays first. */
static void merge(const tti_entries *entries, const tti_keys *keys, const int *from, int *to,
                  int start, int middle, int end)
{
    int left = start;
    int right = middle;

    for (int i = start; i < end; i++) {
        int is_left = left < middle &&
                      (right >= end || compare(entries, keys, from[left], from[right]) <= 0);
        to[i] = is_left ? from[left++] : from[right++];
    }
}

/* Parts of 1, 2, 4... entries. The two tables take turns; places is only filled at the
 * end, so it can be one of them. Without memory, the entries stay as they were added. */
void tti_entries_settle(tti_entries *entries)
{
    int count = entries->count;
    tti_keys keys = {NULL, NULL, 0};
    int *from;
    int *to;

    if (!entries->is_stale)
        return;
    entries->is_stale = 0;
    if (make_order(entries) != 0 || count == 0)
        return;
    from = entries->order;
    to = entries->places;
    for (int i = 0; i < count; i++)
        from[i] = i;
    if (!sorts_by_number(entries))
        tti_keys_make(&keys, count, text_to_sort, entries, 0);
    for (int part = 1; part < count; part *= 2) {
        int *other = from;
        for (int start = 0; start < count; start += 2 * part) {
            int middle = start + part < count ? start + part : count;
            int end = start + 2 * part < count ? start + 2 * part : count;
            merge(entries, &keys, from, to, start, middle, end);
        }
        from = to;
        to = other;
    }
    tti_keys_free(&keys);
    entries->order = from;
    entries->places = to;
    for (int i = 0; i < count; i++)
        entries->places[entries->order[i]] = i;
}
