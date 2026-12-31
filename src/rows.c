#include "rows.h"
#include "compare.h"
#include "input.h"
#include "layout.h"
#include "look.h"
#include "paint.h"
#include "twotone.h"
#include "window.h"

#include <limits.h>

static int greater(int a, int b) { return a > b ? a : b; }
static int lesser(int a, int b) { return a < b ? a : b; }

int tti_rows_are(int item)
{
    return tti_items[item].kind == TTI_LIST || tti_items[item].kind == TTI_TABLE;
}

/* ---- Sizes ---- */

static int row_height(const tti_item *item)
{
    return item->kind == TTI_TABLE ? TTI_TABLE_ROW : TTI_ROW_HEIGHT;
}

static int heading_height(const tti_item *item)
{
    for (int i = 0; item->kind == TTI_TABLE && i < item->entries->columns; i++)
        if (item->entries->headings[i].heading != NULL)
            return TTI_TABLE_HEADING;
    return 0;
}

static int can_sort(const tti_column *column)
{
    return column->heading != NULL &&
           (column->flags & (TT_COLUMN_SORT_TEXT | TT_COLUMN_SORT_NUMBER | TT_COLUMN_SORT_OWN));
}

/* With the room for the triangle, also when it is not there: nothing moves when the user
 * sorts by another column. */
static int heading_width(const tti_column *column)
{
    int width = column->heading == NULL ? 0 : tti_text_width(&tti_font_bold, column->heading);

    return 2 * TTI_CELL_PADDING + width + (can_sort(column) ? TTI_ARROW_GAP + TTI_ARROW_WIDTH : 0);
}

static int column_width(const tti_column *column)
{
    return greater(heading_width(column), column->widest + 2 * TTI_CELL_PADDING);
}

static int need_across(const tti_item *item, int opening)
{
    const tti_entries *entries = item->entries;
    int64_t sum = 0;

    if (item->kind == TTI_LIST) {
        if (!opening)
            return TTI_LIST_WIDTH_LEAST;
        sum = greater(entries->headings[0].widest + 2 * TTI_MENU_PADDING, TTI_LIST_WIDTH);
        return sum > TTI_LIST_WIDTH_MOST ? TTI_LIST_WIDTH_MOST : (int)sum;
    }
    for (int i = 0; i < entries->columns; i++) {
        const tti_column *column = &entries->headings[i];
        int least = lesser(greater(heading_width(column), TTI_COLUMN_LEAST), TTI_COLUMN_LEAST_MOST);
        sum += opening ? greater(column_width(column), least) : least;
    }
    /* Many columns may still need more than this. */
    if (opening && sum > TTI_TABLE_WIDTH_MOST)
        return greater(TTI_TABLE_WIDTH_MOST, need_across(item, 0));
    return (int)sum;
}

int tti_rows_need(const tti_item *item, int down, int opening)
{
    int rows = TTI_ROWS_LEAST;

    if (!down)
        return need_across(item, opening) + TTI_SCROLL_WIDTH + 2 * tti_layout_frame(item);
    if (opening)
        rows = greater(rows, lesser(item->entries->count, TTI_ROWS_AT_FIRST));
    return heading_height(item) + rows * row_height(item) + 2 * tti_layout_frame(item);
}

/* The part in which the rows move. */
static tti_rect room_of(const tti_item *item)
{
    tti_rect room = tti_layout_body(item);

    room.y += heading_height(item);
    room.height = greater(room.height - heading_height(item), 0);
    return room;
}

/* No column gets more than this, so that all of them fit together. The narrow ones keep
 * their size, and what they leave is for the others. */
static int widest_that_fits(const tti_entries *entries, int width)
{
    int limit = 0;

    for (;;) {
        int rest = width;
        int count = 0;
        for (int i = 0; i < entries->columns; i++) {
            if (column_width(&entries->headings[i]) <= limit)
                rest -= column_width(&entries->headings[i]);
            else
                count++;
        }
        if (count == 0 || rest / count <= limit)
            return limit;
        limit = rest / count;
    }
}

/* If there is more room than needed, each column gets some of it: the wider it is, the
 * more. If there is not enough, the widest ones get narrower. */
static void fit_columns(tti_entries *entries, int width)
{
    int64_t sum = 0;
    int64_t at = 0;
    int limit;

    for (int i = 0; i < entries->columns; i++)
        sum += column_width(&entries->headings[i]);
    limit = sum > width ? widest_that_fits(entries, width) : INT_MAX;
    if (sum > width)
        sum = 0;
    for (int i = 0; i < entries->columns; i++) {
        tti_column *column = &entries->headings[i];
        int start = sum > 0 ? (int)(at * width / sum) : (int)at;
        at += lesser(column_width(column), limit);
        column->start = start;
        column->width = (sum > 0 ? (int)(at * width / sum) : (int)at) - start;
    }
}

static int is_in_view(const tti_item *item, int row)
{
    int64_t top = (int64_t)tti_entries_place(item->entries, row) * row_height(item);

    return top >= item->offset && top + row_height(item) <= item->offset + item->seen;
}

/* So that one sees what comes before and after. */
static void show_in_middle(int index, int row)
{
    tti_item *item = &tti_items[index];
    int height = row_height(item);
    int64_t offset = (int64_t)tti_entries_place(item->entries, row) * height;

    offset -= (item->seen - height) / 2;
    if (item->seen >= 2 * height) /* the first row in view is a whole one, too */
        offset = (offset + height / 2) / height * height;
    tti_input_scroll_to(index, offset);
}

static void show_row(int index, int row, int in_middle)
{
    tti_item *item = &tti_items[index];
    int height = row_height(item);
    int place = tti_entries_place(item->entries, row);
    int first = place;

    item->entries->wanted = -1;
    /* The heading above it says what it belongs to. */
    if (place > 0 && item->seen >= 2 * height &&
        item->entries->table[tti_entries_at(item->entries, place - 1)].heading)
        first--;
    if (in_middle)
        show_in_middle(index, row);
    else if (first * height < item->offset)
        tti_input_scroll_to(index, first * height);
    else if ((place + 1) * height > item->offset + item->seen)
        tti_input_scroll_to(index, (place + 1) * height - item->seen);
    item->entries->in_middle = in_middle;
}

/* Now, or as soon as the window has its size, and with it room for a row. */
static void show(int index, int row, int in_middle)
{
    const tti_item *item = &tti_items[index];
    const tti_window *w = &tti_windows[item->window];

    if (w->arrange || w->picture.bits == NULL || item->seen < row_height(item)) {
        item->entries->wanted = row;
        item->entries->in_middle = in_middle;
    } else {
        show_row(index, row, in_middle);
    }
}

void tti_rows_fit(int index)
{
    tti_item *item = &tti_items[index];
    int64_t height = (int64_t)item->entries->count * row_height(item);
    int64_t seen = item->seen;
    int was_in_view;

    tti_entries_settle(item->entries);
    was_in_view = item->value >= 0 && is_in_view(item, item->value);
    item->has_bar = 0;
    item->content = (int)height;
    item->seen = room_of(item).height;
    item->has_bar = item->content > item->seen;
    fit_columns(item->entries, tti_layout_body(item).width);
    /* With another height, the chosen row stays in the middle until the user moves something,
     * and in any case in view. */
    if (item->value >= 0 && item->entries->wanted < 0 && item->seen != seen &&
        (item->entries->in_middle || (was_in_view && !is_in_view(item, item->value)))) {
        item->entries->wanted = item->value;
        item->entries->in_middle = 1;
    }
    if (item->entries->wanted >= 0 && item->seen >= row_height(item))
        show_row(index, item->entries->wanted, item->entries->in_middle);
    tti_input_scroll_to(index, item->offset); /* it may be too far now */
}

tti_rect tti_rows_rect(const tti_item *item, int row)
{
    tti_rect rect = room_of(item);
    int height = row_height(item);

    rect.y += tti_entries_place(item->entries, row) * height - item->offset;
    rect.height = height;
    return rect;
}

tti_rect tti_rows_heading(const tti_item *item, int column)
{
    tti_rect rect = tti_layout_body(item);

    rect.x += item->entries->headings[column].start;
    rect.width = item->entries->headings[column].width;
    rect.height = heading_height(item);
    return rect;
}

/* ---- Drawing ---- */

static void draw_headings(tti_picture *picture, const tti_item *item, int is_focused)
{
    const tti_entries *entries = item->entries;
    tti_rect line = tti_layout_body(item);

    if (heading_height(item) == 0)
        return;
    for (int i = 0; i < entries->columns; i++) {
        const tti_column *column = &entries->headings[i];
        int state = 0;
        if (i == entries->sorted)
            state |= entries->descending ? TTI_DOWNWARDS : TTI_UPWARDS;
        if (column->heading != NULL)
            tti_paint_heading(picture, tti_rows_heading(item, i), column->heading,
                              column->flags & TT_COLUMN_RIGHT ? TTI_AT_RIGHT : TTI_AT_LEFT,
                              state);
        if (is_focused && i == entries->at_heading)
            tti_frame(picture, tti_rect_grown(tti_rows_heading(item, i), -TTI_CELL_PADDING / 2),
                      TTI_FOCUS_LINE, TTI_INK);
    }
    line.y += TTI_TABLE_HEADING - TTI_BORDER;
    line.height = TTI_BORDER;
    tti_fill(picture, line, TTI_INK);
}

static void draw_row(tti_picture *picture, const tti_item *item, int row, int state)
{
    const tti_entries *entries = item->entries;
    tti_rect rect = tti_rows_rect(item, row);
    int is_black = (state & TTI_PRESSED) && !(state & TTI_DISABLED);

    if (entries->table[row].heading) {
        tti_paint_section(picture, rect, tti_entries_text(entries, row, 0),
                          tti_entries_place(entries, row) > 0);
        return;
    }
    if (item->kind == TTI_LIST) {
        tti_paint_row(picture, rect, tti_entries_text(entries, row, 0), state);
        return;
    }
    tti_paint_row(picture, rect, "", state);
    for (int i = 0; i < entries->columns; i++) {
        const tti_column *column = &entries->headings[i];
        tti_rect cell = {rect.x + column->start + TTI_CELL_PADDING, rect.y,
                         greater(column->width - 2 * TTI_CELL_PADDING, 0), rect.height};
        tti_paint_text(picture, cell, &tti_font_normal, tti_entries_text(entries, row, i),
                       column->flags & TT_COLUMN_RIGHT ? TTI_AT_RIGHT : TTI_AT_LEFT,
                       is_black ? TTI_PAPER : TTI_INK);
    }
}

/* Black where the keyboard is, only framed elsewhere. */
static int state_of(int index, int row, int state)
{
    const tti_item *item = &tti_items[index];
    int result = state & TTI_DISABLED;

    if (item->entries->table[row].disabled)
        result |= TTI_DISABLED;
    if (tti_rows_selected(item, row))
        result |= TTI_CHOSEN | (tti_input_has_focus(index) ? TTI_PRESSED : 0);
    /* With Ctrl, or in a careful list, the keyboard can go to a row without choosing it. */
    if (row == item->cursor && (item->entries->multiple || item->entries->careful) &&
        (state & TTI_FOCUSED) && item->entries->at_heading < 0)
        result |= TTI_CHOSEN | TTI_FOCUSED;
    return result;
}

void tti_rows_draw(tti_picture *picture, int index, int state)
{
    const tti_item *item = &tti_items[index];
    tti_rect room = room_of(item);
    tti_rect before = picture->clip;
    int frame = tti_layout_frame(item);
    int height = row_height(item);

    if (frame > 0)
        tti_paint_box(picture, item->rect, state);
    tti_input_draw_bar(picture, index);
    draw_headings(picture, item, (state & TTI_FOCUSED) != 0);
    picture->clip = tti_rect_common(before, tti_picture_pixels(picture, room));
    for (int i = item->offset / height; i < item->entries->count; i++) {
        int row = tti_entries_at(item->entries, i);
        if (i * height - item->offset >= room.height)
            break;
        draw_row(picture, item, row, state_of(index, row, state));
    }
    picture->clip = before;
    if (frame == 0 && (state & TTI_FOCUSED)) /* outside there is no room for it */
        tti_paint_inner_ring(picture, tti_layout_body(item));
}

/* ---- Choosing ---- */

int tti_rows_selected(const tti_item *item, int row)
{
    return item->entries->multiple ? item->entries->table[row].selected : item->value == row;
}

/* Chooses these and no others. 1 if something is different now. */
static int select_only(tti_entries *entries, int from_place, int to_place, int keep)
{
    int changed = 0;
    int first = lesser(from_place, to_place);
    int last = greater(from_place, to_place);

    for (int i = 0; i < entries->count; i++) {
        tti_entry *entry = &entries->table[tti_entries_at(entries, i)];
        int selected = (i >= first && i <= last && !entry->disabled) || (keep && entry->selected);
        changed |= selected != entry->selected;
        entry->selected = (unsigned char)selected;
    }
    return changed;
}

/* Nothing would change if it was chosen again. */
int tti_rows_is_chosen(const tti_item *item, int row)
{
    if (item->value != row)
        return 0;
    for (int i = 0; item->entries->multiple && i < item->entries->count; i++)
        if (item->entries->table[i].selected != (i == row))
            return 0;
    return 1;
}

/* The one that tt_value() names: this row, or else the first that is selected. */
static int named(const tti_entries *entries, int row)
{
    if (row >= 0 && entries->table[row].selected)
        return row;
    for (int i = 0; i < entries->count; i++)
        if (entries->table[tti_entries_at(entries, i)].selected)
            return tti_entries_at(entries, i);
    return -1;
}

void tti_rows_choose(int index, int row)
{
    tti_item *item = &tti_items[index];
    int place = row < 0 ? -1 : tti_entries_place(item->entries, row);

    if (item->entries->multiple) {
        select_only(item->entries, place, place, 0);
        if (row >= 0) /* the program may choose what the user cannot */
            item->entries->table[row].selected = 1;
    }
    item->value = item->cursor = item->entries->anchor = row;
    tti_input_changed(index);
    if (row < 0)
        return;
    /* The user did not choose it, so it can be anywhere. If the window has not been seen yet, it
     * opens with this row in the middle. */
    show(index, row, !tti_windows[item->window].open || !is_in_view(item, row));
}

void tti_rows_set_selected(int index, int row, int selected)
{
    tti_item *item = &tti_items[index];

    if (item->entries->multiple) {
        item->entries->table[row].selected = selected != 0;
        item->value = named(item->entries, item->value);
        tti_input_changed(index);
    } else if (selected) {
        tti_rows_choose(index, row);
    } else if (item->value == row) {
        tti_rows_choose(index, -1);
    }
}

void tti_rows_set_multiple(int index, int multiple)
{
    tti_item *item = &tti_items[index];

    if (item->entries->multiple == multiple)
        return;
    item->entries->multiple = multiple;
    for (int i = 0; i < item->entries->count; i++)
        item->entries->table[i].selected = i == item->value;
    tti_input_changed(index);
}

static int without(int number, int removed)
{
    return number == removed ? -1 : number > removed ? number - 1 : number;
}

void tti_rows_remove(int index, int row)
{
    tti_item *item = &tti_items[index];
    tti_entries *entries = item->entries;
    int place;

    tti_entries_settle(entries);
    place = tti_entries_place(entries, row);
    tti_entries_remove(entries, row);
    item->value = without(item->value, row);
    /* The keys go on from the same place: a user may delete one row after the other. */
    if (item->cursor == row && entries->count > 0)
        item->cursor = tti_entries_at(entries, lesser(place, entries->count - 1));
    else
        item->cursor = without(item->cursor, row);
    if (item->cursor < 0 && !tti_rows_are(index))
        item->cursor = 0; /* options always have one with the focus */
    /* The user goes on seeing the same rows. */
    if (tti_rows_are(index) && place * row_height(item) < item->offset)
        item->offset = greater(item->offset - row_height(item), 0);
    entries->anchor = without(entries->anchor, row);
    entries->wanted = without(entries->wanted, row);
    if (entries->multiple)
        item->value = named(entries, item->value);
}

void tti_rows_enter(int index)
{
    tti_item *item = &tti_items[index];

    item->entries->at_heading = -1;
    if (item->entries->careful && item->value >= 0)
        item->cursor = item->value;
}

/* The user goes to this row. */
static void go_to(int index, int row, int modifiers)
{
    tti_item *item = &tti_items[index];
    tti_entries *entries = item->entries;
    int place = tti_entries_place(entries, row);
    int with_ctrl = (modifiers & TT_CTRL) != 0;
    int changed;

    item->cursor = row;
    entries->in_middle = 0;
    if (!entries->multiple) {
        tti_input_changed(index);
        tti_input_user_value(index, row);
        return;
    }
    if ((modifiers & TT_SHIFT) && entries->anchor >= 0) {
        changed = select_only(entries, tti_entries_place(entries, entries->anchor), place,
                              with_ctrl);
    } else if (with_ctrl) {
        entries->table[row].selected = !entries->table[row].selected;
        entries->anchor = row;
        changed = 1;
    } else {
        changed = select_only(entries, place, place, 0);
        entries->anchor = row;
    }
    item->value = named(entries, row);
    tti_input_changed(index);
    if (changed)
        tti_input_tell_change(index);
}

/* ---- The pointer ---- */

static void sort_by(int index, int column)
{
    tti_item *item = &tti_items[index];
    tti_entries *entries = item->entries;

    tti_entries_sort(entries, column, entries->sorted == column && !entries->descending);
    tti_entries_settle(entries);
    tti_input_changed(index);
    if (item->value >= 0 && (entries->headings[column].flags & TT_COLUMN_SORT_OWN))
        entries->wanted = item->value; /* its place is known after tt_set_order() */
    else if (item->value >= 0)
        show(index, item->value, 0);
    tti_input_tell(TT_EVENT_SORT, index);
}

/* The row at this place that can be chosen, or -1. */
static int row_at(const tti_item *item, int x, int y)
{
    tti_rect room = room_of(item);
    int place = (y - room.y + item->offset) / row_height(item);
    int row;

    if (!tti_rect_contains(room, x, y) || place >= item->entries->count)
        return -1;
    row = tti_entries_at(item->entries, place);
    return item->entries->table[row].disabled ? -1 : row;
}

void tti_rows_point(int index, int x, int y)
{
    const tti_item *item = &tti_items[index];
    int row;

    tti_entries_settle(item->entries);
    item->entries->at_heading = -1;
    row = row_at(item, x, y);
    /* The menu may be for several rows: they stay chosen. */
    if (row >= 0 && !tti_rows_selected(item, row))
        go_to(index, row, 0);
}

int tti_rows_point_with_key(int index)
{
    const tti_item *item = &tti_items[index];

    tti_entries_settle(item->entries);
    item->entries->at_heading = -1;
    if (item->cursor < 0)
        return -1;
    if (!tti_rows_selected(item, item->cursor) && !item->entries->table[item->cursor].disabled)
        go_to(index, item->cursor, 0);
    show(index, item->cursor, 0); /* the wheel may have moved it away */
    return item->cursor;
}

void tti_rows_press(int index, int x, int y, int clicks, int modifiers)
{
    const tti_item *item = &tti_items[index];
    int row;

    tti_entries_settle(item->entries);
    item->entries->at_heading = -1;
    for (int i = 0; i < item->entries->columns && heading_height(item) > 0; i++) {
        if (can_sort(&item->entries->headings[i]) &&
            tti_rect_contains(tti_rows_heading(item, i), x, y)) {
            sort_by(index, i);
            return;
        }
    }
    row = row_at(item, x, y);
    if (row < 0)
        return;
    /* The first click has chosen it. */
    if (clicks == 2 && modifiers == 0 && row == item->value) {
        tti_input_tell(TT_EVENT_ACTIVATE, index);
        return;
    }
    go_to(index, row, modifiers);
}

/* ---- The keyboard ---- */

/* The nearest place from here on in this direction that can be chosen, or -1. */
static int usable_place(const tti_entries *entries, int place, int step)
{
    while (place >= 0 && place < entries->count &&
           entries->table[tti_entries_at(entries, place)].disabled)
        place += step;
    return place >= 0 && place < entries->count ? place : -1;
}

/* The place that a key leads to, the same one if it cannot go further, or -1 if the key is
 * none of these or nothing can be chosen. */
static int target_of(const tti_item *item, int key)
{
    const tti_entries *entries = item->entries;
    int last = entries->count - 1;
    int now = item->cursor < 0 ? -1 : tti_entries_place(entries, item->cursor);
    /* Where a chosen row was removed, the next one has come. Nobody has seen it chosen. */
    int is_seen = entries->multiple || entries->careful || item->value == item->cursor;
    int page = greater(item->seen / row_height(item) - 1, 1);
    int target;
    int step = 1;

    switch (key) {
    case TT_KEY_UP: target = now < 0 ? last : now - 1; step = -1; break;
    case TT_KEY_DOWN: target = now + (now < 0 || is_seen); break;
    case TT_KEY_HOME: target = 0; break;
    case TT_KEY_END: target = last; step = -1; break;
    case TT_KEY_PAGE_UP: target = greater(now - page, 0); step = -1; break;
    case TT_KEY_PAGE_DOWN: target = lesser(now + page, last); break;
    default: return -1;
    }
    target = greater(lesser(target, last), 0);
    if (usable_place(entries, target, step) >= 0)
        return usable_place(entries, target, step);
    /* Nothing more in this direction: then the last one before that. */
    return usable_place(entries, target, -step);
}

/* The next row that begins with this letter, round and round. */
static int row_with_letter(const tti_item *item, int letter)
{
    const tti_entries *entries = item->entries;
    int now = item->cursor < 0 ? -1 : tti_entries_place(entries, item->cursor);

    for (int i = 1; i <= entries->count; i++) {
        int row = tti_entries_at(entries, (now + i) % entries->count);
        const char *text = tti_entries_text(entries, row, 0);
        if (!entries->table[row].disabled &&
            tti_plain_letter(tti_next_character(&text)) == tti_plain_letter(letter))
            return row;
    }
    return -1;
}

static void select_all(int index)
{
    tti_entries *entries = tti_items[index].entries;

    if (!select_only(entries, 0, entries->count - 1, 0))
        return;
    tti_items[index].value = named(entries, tti_items[index].cursor);
    tti_input_changed(index);
    tti_input_tell_change(index);
}

/* The next heading in this direction that sorts, or -1. */
static int next_heading(const tti_item *item, int column, int step)
{
    for (column += step; column >= 0 && column < item->entries->columns; column += step)
        if (can_sort(&item->entries->headings[column]))
            return column;
    return -1;
}

/* From the first row, the arrow leads up to the headings. */
static int go_to_headings(int index)
{
    tti_item *item = &tti_items[index];
    int column = item->entries->sorted;

    if (heading_height(item) == 0)
        return 0;
    if (column < 0 || !can_sort(&item->entries->headings[column]))
        column = next_heading(item, -1, 1);
    if (column < 0)
        return 0;
    item->entries->at_heading = column;
    tti_input_changed(index);
    return 1;
}

/* 1 if that was all. Other keys lead back to the rows. */
static int heading_key(int index, int key)
{
    tti_entries *entries = tti_items[index].entries;
    int column = entries->at_heading;
    int next = key == TT_KEY_LEFT    ? next_heading(&tti_items[index], column, -1)
               : key == TT_KEY_RIGHT ? next_heading(&tti_items[index], column, 1)
                                     : -1;

    if ((key == ' ' || key == TT_KEY_ENTER) && can_sort(&entries->headings[column])) {
        sort_by(index, column);
        return 1;
    }
    tti_input_changed(index);
    entries->at_heading = next >= 0 ? next : column;
    if (key == TT_KEY_LEFT || key == TT_KEY_RIGHT || key == TT_KEY_UP)
        return 1;
    entries->at_heading = -1;
    if (key != TT_KEY_DOWN || tti_items[index].cursor < 0)
        return 0;
    show(index, tti_items[index].cursor, 0); /* sorting may have moved it away */
    return 1;
}

/* With Enter, or Space, a careful list is told to choose where the keyboard is. Of several
 * rows, Space takes one more or one away, so that is left to Enter. */
static int is_choosing(const tti_item *item, int key, int modifiers)
{
    if (!item->entries->careful || item->cursor < 0)
        return 0;
    if (item->entries->multiple)
        return key == TT_KEY_ENTER && modifiers == 0 && !tti_rows_is_chosen(item, item->cursor);
    return (key == ' ' || (key == TT_KEY_ENTER && modifiers == 0)) && item->cursor != item->value;
}

int tti_rows_key(int index, int key, int modifiers)
{
    tti_item *item = &tti_items[index];
    int multiple = item->entries->multiple;
    int careful = item->entries->careful && !(multiple && (modifiers & TT_SHIFT));
    int target;
    int row;

    if (item->entries->count == 0 || (modifiers & TT_ALT) || (!multiple && (modifiers & TT_CTRL)))
        return 0;
    tti_entries_settle(item->entries);
    if (item->entries->at_heading >= 0) {
        if (modifiers == 0 && heading_key(index, key))
            return 1;
        item->entries->at_heading = -1;
        tti_input_changed(index);
    }
    if (is_choosing(item, key, modifiers)) {
        if (!item->entries->table[item->cursor].disabled)
            go_to(index, item->cursor, 0);
        return 1;
    }
    /* Of several chosen ones, that where the keyboard is, if it is one of them. */
    row = item->cursor >= 0 && multiple && item->entries->table[item->cursor].selected
              ? item->cursor
              : item->value;
    if (key == TT_KEY_ENTER && modifiers == 0 && row >= 0 && !item->entries->table[row].disabled) {
        item->value = row;
        tti_input_tell(TT_EVENT_ACTIVATE, index);
        return 1;
    }
    if (key == ' ') {
        if (item->cursor >= 0 && !item->entries->table[item->cursor].disabled)
            go_to(index, item->cursor, multiple ? TT_CTRL : 0);
        return 1;
    }
    if (multiple && modifiers == TT_CTRL && (key == 'a' || key == 'A')) {
        select_all(index);
        return 1;
    }
    target = target_of(item, key);
    if (target >= 0) {
        row = tti_entries_at(item->entries, target);
        /* At its end, the page of the area around this one is meant. */
        if (row == item->cursor && (key == TT_KEY_PAGE_UP || key == TT_KEY_PAGE_DOWN))
            return 0;
        if (row == item->cursor && key == TT_KEY_UP && modifiers == 0 && go_to_headings(index))
            return 1;
        if (careful || (modifiers & TT_CTRL)) {
            item->cursor = row;
            tti_input_changed(index);
        } else {
            go_to(index, row, modifiers);
        }
        show(index, row, 0);
        return 1;
    }
    if ((modifiers & TT_CTRL) || key <= ' ' || key >= TT_KEY_LEFT ||
        (row = row_with_letter(item, key)) < 0)
        return 0;
    if (careful) {
        item->cursor = row;
        tti_input_changed(index);
    } else {
        go_to(index, row, 0);
    }
    show(index, row, 0);
    return 1;
}
