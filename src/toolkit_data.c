/* The public functions for everything with entries, for logs and for pictures. */
#include "field.h"
#include "image.h"
#include "input.h"
#include "item.h"
#include "menu.h"
#include "rows.h"
#include "toolkit.h"
#include "twotone.h"
#include "window.h"

#include <stdlib.h>

enum { LOG_LINES_MOST = 100000 };

/* Something with entries that the program adds. */
static int add_with_entries(int kind, int parent, int columns)
{
    tti_entries *entries;
    int item;

    if (parent < 0)
        return parent;
    entries = tti_entries_new(columns);
    if (entries == NULL)
        return TT_ERROR_MEMORY;
    item = tti_add(kind, parent, "");
    if (item < 0) {
        tti_entries_free(entries);
        return item;
    }
    tti_items[item].entries = entries;
    tti_items[item].value = -1;
    tti_items[item].cursor = tti_rows_are(item) ? -1 : 0;
    return item;
}

int tt_options(int parent, int columns)
{
    int place = tti_find_parent(parent);
    int item;

    if (place >= 0 && (columns < 1 || columns > TTI_COLUMNS_MOST))
        return TT_ERROR_VALUE;
    item = add_with_entries(TTI_OPTIONS, place, 1);
    if (item >= 0)
        tti_items[item].columns = columns;
    return tti_handle_or_error(item);
}

int tt_dropdown(int parent)
{
    return tti_handle_or_error(add_with_entries(TTI_DROPDOWN, tti_find_parent(parent), 1));
}

int tt_list(int parent)
{
    return tti_handle_or_error(add_with_entries(TTI_LIST, tti_find_parent(parent), 1));
}

int tt_table(int parent, int columns)
{
    int place = tti_find_parent(parent);

    if (place >= 0 && (columns < 1 || columns > TTI_COLUMNS_MOST))
        return TT_ERROR_VALUE;
    return tti_handle_or_error(add_with_entries(TTI_TABLE, place, columns));
}

/* ---- Entries ---- */

static int find_with_entries(int handle)
{
    int item = tti_find(handle);

    return item >= 0 && tti_items[item].entries == NULL ? TT_ERROR_HANDLE : item;
}

/* The same if it also has this entry. */
static int find_entry(int handle, int entry)
{
    int item = find_with_entries(handle);

    if (item >= 0 && (entry < 0 || entry >= tti_items[item].entries->count))
        return TT_ERROR_VALUE;
    return item;
}

/* The size of an item with entries may be another one now. */
static void entries_changed(int item)
{
    tti_window_arrange(tti_items[item].window);
    tti_menu_arrange(item);
}

static int is_log(int item) { return item >= 0 && tti_items[item].kind == TTI_LOG; }

int tt_add(int handle, const char *text)
{
    int item = tti_find(handle);
    int number;

    if (!is_log(item))
        item = find_with_entries(handle);
    if (item < 0)
        return item;
    if (!tti_text_acceptable(text, TTI_TEXT_MOST))
        return TT_ERROR_VALUE;
    if (is_log(item))
        return tti_field_log(item, text);
    number = tti_entries_add(tti_items[item].entries, text);
    if (number >= 0)
        entries_changed(item);
    return number;
}

int tt_clear(int handle)
{
    int item = tti_find(handle);

    if (is_log(item)) {
        tti_field_clear_log(item);
        return 0;
    }
    item = find_with_entries(handle);
    if (item < 0)
        return item;
    tti_input_disabled(item);
    tti_entries_clear(tti_items[item].entries);
    tti_items[item].value = -1;
    tti_items[item].cursor = tti_rows_are(item) ? -1 : 0;
    tti_items[item].offset = 0;
    entries_changed(item);
    return 0;
}

int tt_remove(int handle, int entry)
{
    int item = find_entry(handle, entry);

    if (item < 0)
        return item;
    if (!tti_rows_are(item)) /* of those, only the scroll bar can be held */
        tti_input_disabled(item); /* what is held may be another one now */
    tti_rows_remove(item, entry);
    entries_changed(item);
    return 0;
}

int tt_count(int handle)
{
    int item = find_with_entries(handle);

    return item < 0 ? item : tti_items[item].entries->count;
}

int tt_set_entry_enabled(int handle, int entry, int enabled)
{
    int item = find_entry(handle, entry);

    if (item < 0)
        return item;
    if (tti_items[item].entries->table[entry].heading)
        return TT_ERROR_VALUE;
    tti_items[item].entries->table[entry].disabled = !enabled;
    tti_input_changed(item);
    return 0;
}

int tt_set_entry_heading(int handle, int entry, int heading)
{
    int item = find_entry(handle, entry);

    if (item < 0)
        return item;
    if (tti_items[item].kind != TTI_LIST)
        return TT_ERROR_HANDLE;
    if (heading || tti_items[item].entries->table[entry].heading)
        tti_items[item].entries->table[entry].disabled = heading != 0;
    tti_items[item].entries->table[entry].heading = heading != 0;
    tti_input_changed(item);
    return 0;
}

int tt_set_tag(int handle, int entry, int tag)
{
    int item = find_entry(handle, entry);

    if (item < 0)
        return item;
    tti_items[item].entries->table[entry].tag = tag;
    return 0;
}

int tt_tag(int handle, int entry, int *tag)
{
    int item = find_entry(handle, entry);

    if (item < 0)
        return item;
    if (tag == NULL)
        return TT_ERROR_VALUE;
    *tag = tti_items[item].entries->table[entry].tag;
    return 0;
}

int tt_set_cell(int handle, int entry, int column, const char *text)
{
    int item = find_entry(handle, entry);
    tti_entries *entries;
    int widest;
    int error;

    if (item < 0)
        return item;
    entries = tti_items[item].entries;
    if (column < 0 || column >= entries->columns || !tti_text_acceptable(text, TTI_TEXT_MOST))
        return TT_ERROR_VALUE;
    widest = entries->headings[column].widest;
    error = tti_entries_set(entries, entry, column, text);
    if (error != 0)
        return error;
    /* A table can show something that changes all the time. */
    if (entries->headings[column].widest != widest || entries->is_stale)
        entries_changed(item);
    else
        tti_input_changed(item);
    return 0;
}

int tt_cell(int handle, int entry, int column, char *buffer, int size)
{
    int item = find_entry(handle, entry);

    if (item < 0)
        return item;
    if (column < 0 || column >= tti_items[item].entries->columns)
        return TT_ERROR_VALUE;
    return tti_give_text(tti_entries_text(tti_items[item].entries, entry, column), buffer, size);
}

/* ---- Tables ---- */

static int find_rows(int handle)
{
    int item = tti_find(handle);

    return item >= 0 && !tti_rows_are(item) ? TT_ERROR_HANDLE : item;
}

static int find_table(int handle)
{
    int item = tti_find(handle);

    return item >= 0 && tti_items[item].kind != TTI_TABLE ? TT_ERROR_HANDLE : item;
}

int tt_set_column(int handle, int column, const char *heading, int flags)
{
    enum { SORT = TT_COLUMN_SORT_TEXT | TT_COLUMN_SORT_NUMBER | TT_COLUMN_SORT_OWN };
    int item = find_table(handle);
    int sort = flags & SORT;
    tti_entries *entries;
    char *copy = NULL;

    if (item < 0)
        return item;
    entries = tti_items[item].entries;
    if (column < 0 || column >= entries->columns || !tti_text_acceptable(heading, TTI_TEXT_MOST) ||
        (flags & ~(SORT | TT_COLUMN_RIGHT)) != 0 || (sort & (sort - 1)) != 0)
        return TT_ERROR_VALUE;
    if (heading[0] != '\0' && (copy = tti_text_copy(heading)) == NULL)
        return TT_ERROR_MEMORY;
    free(entries->headings[column].heading);
    entries->headings[column].heading = copy;
    entries->headings[column].flags = flags;
    if (entries->at_heading == column && sort == 0)
        entries->at_heading = -1;
    if (entries->sorted == column)
        tti_entries_sort(entries, sort == 0 ? -1 : column, entries->descending);
    entries_changed(item);
    return 0;
}

int tt_sort(int handle, int column, int descending)
{
    int item = find_table(handle);
    tti_entries *entries;

    if (item < 0)
        return item;
    entries = tti_items[item].entries;
    if (column < -1 || column >= entries->columns ||
        (column >= 0 && (entries->headings[column].flags & ~TT_COLUMN_RIGHT) == 0))
        return TT_ERROR_VALUE;
    tti_entries_sort(entries, column, descending != 0);
    entries_changed(item);
    return 0;
}

int tt_sorted(int handle, int *descending)
{
    int item = find_table(handle);

    if (item < 0)
        return item;
    if (descending != NULL)
        *descending = tti_items[item].entries->descending;
    return tti_items[item].entries->sorted;
}

int tt_set_order(int handle, const int *numbers, int count)
{
    int item = find_rows(handle);
    const tti_entries *entries;
    int error;

    if (item < 0)
        return item;
    entries = tti_items[item].entries;
    if (numbers == NULL || count != entries->count ||
        (entries->sorted >= 0 &&
         !(entries->headings[entries->sorted].flags & TT_COLUMN_SORT_OWN)))
        return TT_ERROR_VALUE;
    error = tti_entries_arrange(tti_items[item].entries, numbers);
    if (error == 0)
        entries_changed(item);
    return error;
}

/* ---- Several rows ---- */

int tt_set_careful(int handle, int careful)
{
    int item = find_rows(handle);

    if (item < 0)
        return item;
    tti_items[item].entries->careful = careful != 0;
    tti_input_changed(item);
    return 0;
}

int tt_set_multiple(int handle, int multiple)
{
    int item = find_rows(handle);

    if (item < 0)
        return item;
    tti_rows_set_multiple(item, multiple != 0);
    return 0;
}

int tt_set_selected(int handle, int entry, int selected)
{
    int item = find_rows(handle);

    if (item >= 0)
        item = find_entry(handle, entry);
    if (item < 0)
        return item;
    tti_rows_set_selected(item, entry, selected);
    return 0;
}

int tt_selected(int handle, int entry)
{
    int item = find_rows(handle);

    if (item >= 0)
        item = find_entry(handle, entry);
    return item < 0 ? item : tti_rows_selected(&tti_items[item], entry);
}

/* ---- Logs ---- */

int tt_log(int parent, int lines)
{
    int place = tti_find_parent(parent);
    tti_field *field;
    int item;

    if (place < 0)
        return place;
    if (lines < 1 || lines > LOG_LINES_MOST)
        return TT_ERROR_VALUE;
    field = tti_field_new(TTI_LOG);
    if (field == NULL)
        return TT_ERROR_MEMORY;
    item = tti_add(TTI_LOG, place, "");
    if (item < 0) {
        tti_field_free(field);
        return item;
    }
    field->lines_most = lines;
    tti_items[item].field = field;
    tti_items[item].has_bar = 1;
    return tti_item_handle(item);
}

/* ---- Pictures ---- */

int tt_picture(int parent)
{
    int place = tti_find_parent(parent);
    tti_image *image;
    int item;

    if (place < 0)
        return place;
    image = tti_image_new();
    if (image == NULL)
        return TT_ERROR_MEMORY;
    item = tti_add(TTI_PICTURE, place, "");
    if (item < 0) {
        tti_image_free(image);
        return item;
    }
    tti_items[item].image = image;
    tti_windows[tti_items[item].window].pictures++;
    return tti_item_handle(item);
}

static int find_picture(int handle)
{
    int item = tti_find(handle);

    return item >= 0 && tti_items[item].kind != TTI_PICTURE ? TT_ERROR_HANDLE : item;
}

int tt_set_picture(int handle, int format, int width, int height, int stride, const void *pixels)
{
    int item = find_picture(handle);
    int error;

    if (item < 0)
        return item;
    if (pixels == NULL) {
        if (format != 0 || width != 0 || height != 0 || stride != 0)
            return TT_ERROR_VALUE;
    } else {
        if ((format != TT_PICTURE_BITS && format != TT_PICTURE_RGB) || width < 1 || height < 1 ||
            width > TTI_PICTURE_SIDE_MOST || height > TTI_PICTURE_SIDE_MOST ||
            stride < (format == TT_PICTURE_BITS ? (width + 7) / 8 : width * 4))
            return TT_ERROR_VALUE;
        if (format == TT_PICTURE_RGB &&
            tti_windows[tti_items[item].window].colours != TT_COLOURS_FULL)
            return TT_ERROR_COLOURS;
    }
    error = tti_image_set(tti_items[item].image, format, width, height, stride, pixels);
    if (error == 0)
        tti_input_changed(item);
    return error;
}

int tt_picture_size(int handle, int *width, int *height)
{
    int item = find_picture(handle);

    if (item < 0)
        return item;
    if (width == NULL || height == NULL)
        return TT_ERROR_VALUE;
    tti_window_settle(tti_items[item].window);
    *width = tti_image_place(&tti_items[item]).width;
    *height = tti_image_place(&tti_items[item]).height;
    return 0;
}
