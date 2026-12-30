#include "area.h"
#include "event.h"
#include "input.h"
#include "layout.h"
#include "look.h"
#include "paint.h"
#include "twotone.h"
#include "window.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

/* Parts that are counted before the window is drawn, so that a text of usual size is always
 * right at once; and how long one step of the rest may take. */
enum { AT_ONCE = 4, STEP_MS = 2 };

/* Is there perhaps something that tti_areas_work() can do now, and is a file being read? Its
 * thread rings when there is more of it. */
static int has_work, is_reading;

static int row_height(const tti_item *item)
{
    return item->kind == TTI_LOG ? TTI_LOG_LINE : TTI_AREA_LINE;
}

static int padding_of(const tti_item *item)
{
    return item->kind == TTI_LOG ? TTI_LOG_PADDING : TTI_FIELD_PADDING;
}

int tti_area_page(const tti_item *item) { return item->seen / row_height(item); }

/* ---- Rows that are known, and others ---- */

static void measure(tti_item *item)
{
    item->content = item->field->breaks.rows * row_height(item) + 2 * TTI_AREA_ABOVE;
    item->seen = tti_layout_body(item).height;
}

/* Counts the rows of a part. What can be seen stays where it is: only the scroll bar shows
 * that there are more or fewer than was thought. */
static void know(tti_item *item, int part)
{
    tti_breaks *breaks = &item->field->breaks;
    int height = row_height(item);
    int is_at_end = item->offset > 0 && item->offset >= item->content - item->seen;
    int64_t start = tti_breaks_before(breaks, part) * height;
    int64_t end = start + (int64_t)breaks->parts[part].rows * height;
    int64_t offset = item->offset;
    int more;

    if (breaks->parts[part].is_known)
        return;
    more = tti_breaks_count(breaks, &item->field->editor, part);
    item->content += (int64_t)more * height;
    if (is_at_end)
        item->offset = item->content - item->seen;
    else if (start < offset)
        item->offset += (int64_t)more * height;
    /* Who comes from below is near its end. Otherwise it was a jump, and its start is as good
     * as the parts before it. */
    if (item->offset < start && start < offset && offset < end)
        item->offset = start;
    if (item->offset < 0)
        item->offset = 0;
}

static void know_first(tti_item *item, int most)
{
    const tti_breaks *breaks = &item->field->breaks;

    for (int i = 0; i < most && breaks->unknown > 0; i++)
        know(item, breaks->next);
}

/* Everything that can be seen now. */
static void know_seen(tti_item *item)
{
    const tti_breaks *breaks = &item->field->breaks;
    int height = row_height(item);
    int part = tti_breaks_part_of(breaks, item->offset / height);

    while (part < breaks->count &&
           tti_breaks_before(breaks, part) * height < item->offset + item->seen) {
        if (breaks->parts[part].is_known) {
            part++;
            continue;
        }
        know(item, part);
        part = tti_breaks_part_of(breaks, item->offset / height); /* it may have moved */
    }
}

static tti_row cursor_row(tti_item *item)
{
    const tti_editor *editor = &item->field->editor;
    tti_breaks *breaks = &item->field->breaks;

    know(item, tti_breaks_part_at(breaks, editor->cursor));
    return tti_row_at(breaks, editor, editor->cursor);
}

void tti_area_scrolled(int index)
{
    if (tti_items[index].field->breaks.unknown > 0)
        know_seen(&tti_items[index]);
}

static void scroll_to(int index, int64_t offset)
{
    tti_area_scrolled(index);
    tti_input_scroll_to(index, offset);
}

/* Then it moves on with each new line. As long as it has no size, too. */
int tti_area_is_log_at_end(const tti_item *item)
{
    return item->kind == TTI_LOG &&
           (item->seen <= 0 || item->offset >= item->content - item->seen);
}

/* Where the first row is, from the top of the area. The rows of a log that is not full
 * stand at its lower end. */
static int64_t first_row_y(const tti_item *item)
{
    int64_t empty = item->kind == TTI_LOG ? item->seen - item->content : 0;

    return TTI_AREA_ABOVE - item->offset + (empty > 0 ? empty : 0);
}

/* ---- Changes ---- */

static void work_later(const tti_item *item)
{
    if (item->field->breaks.unknown > 0)
        has_work = 1;
}

int tti_area_set(int index)
{
    tti_item *item = &tti_items[index];
    tti_field *field = item->field;
    int error = tti_breaks_set(&field->breaks, &field->editor);

    if (error != 0)
        return error;
    measure(item);
    know_first(item, AT_ONCE);
    if (field->breaks.unknown > 0) {
        tti_breaks_guess(&field->breaks);
        measure(item);
        work_later(item);
    }
    return 0;
}

int tti_area_reserve(int index, int64_t added)
{
    return tti_breaks_reserve(&tti_items[index].field->breaks, added);
}

int tti_area_drop(int index, int64_t length)
{
    tti_item *item = &tti_items[index];
    tti_field *field = item->field;
    int error = tti_pieces_reserve(&field->editor.text, 2);

    if (error != 0)
        return error;
    item->offset -= tti_breaks_drop(&field->breaks, &field->editor, length) * row_height(item);
    item->offset = item->offset < 0 ? 0 : item->offset;
    tti_editor_drop(&field->editor, length); /* there is room */
    measure(item);
    return 0;
}

void tti_area_changed(int index)
{
    tti_item *item = &tti_items[index];
    tti_field *field = item->field;

    int first;
    int count = tti_breaks_change(&field->breaks, &field->editor, &first);

    /* The area shows as many rows from the start of the text as before. So nothing that is
     * counted here may move it. */
    for (int i = 0; i < count && i < AT_ONCE; i++)
        tti_breaks_count(&field->breaks, &field->editor, first + i);
    measure(item);
    know_first(item, AT_ONCE);
    work_later(item);
    scroll_to(index, item->offset);
    tti_area_scrolled(index);
}

void tti_area_show_cursor(int index)
{
    tti_item *item = &tti_items[index];
    int height = row_height(item);

    if (!tti_input_has_focus(index)) {
        if (item->kind == TTI_AREA)
            scroll_to(index, 0);
        return;
    }
    /* Again if rows between the top and the cursor turned out to be more or fewer. */
    for (int i = 0; i < AT_ONCE; i++) {
        int64_t top = cursor_row(item).number * height;
        if (top < item->offset)
            tti_input_scroll_to(index, top);
        else if (top + height + 2 * TTI_AREA_ABOVE > item->offset + item->seen)
            tti_input_scroll_to(index, top + height + 2 * TTI_AREA_ABOVE - item->seen);
        else
            break;
    }
}

static int can_see_cursor(tti_item *item)
{
    int height = row_height(item);
    int64_t top = TTI_AREA_ABOVE + cursor_row(item).number * height - item->offset;

    return top >= 0 && top + height <= item->seen;
}

void tti_area_fit(int index)
{
    tti_item *item = &tti_items[index];
    tti_field *field = item->field;
    tti_breaks *breaks = &field->breaks;
    int width = tti_layout_body(item).width - 2 * padding_of(item) - TTI_CARET;
    int is_at_end = tti_area_is_log_at_end(item);
    int is_cursor_seen = item->kind == TTI_AREA && tti_input_has_focus(index) &&
                         can_see_cursor(item);

    if (width != breaks->width) {
        int height = row_height(item);
        int64_t first = item->offset / height; /* row that is seen */
        int64_t letter = 0;                    /* where it begins */
        if (first > 0) {
            tti_row row = tti_row_numbered(breaks, &field->editor, first);
            letter = row.part_at + row.start;
        }
        tti_breaks_fit(breaks, width);
        know_first(item, AT_ONCE);
        know(item, tti_breaks_part_at(breaks, letter));
        tti_breaks_guess(breaks);
        /* The user goes on reading at the same place. */
        if (letter > 0)
            item->offset = item->offset % height +
                           tti_row_at(breaks, &field->editor, letter).number * height;
        else
            item->offset = first > 0 ? 0 : item->offset % height;
        work_later(item);
    }
    measure(item);
    /* It may be too far now. */
    scroll_to(index, is_at_end ? item->content - item->seen : item->offset);
    if (is_cursor_seen)
        tti_area_show_cursor(index);
}

/* ---- Places ---- */

/* The place in a row that is nearest to x, from the start of the text. */
static int64_t place_in_row(const tti_field *field, const tti_row *row, int x)
{
    int64_t start = row->part_at + row->start;
    int place = tti_edited_place(tti_pieces_view(&field->editor.text, start, row->length),
                                 row->length, 0, x);

    /* The end of a broken line is the start of the next one. */
    if (place == row->length && place > 0) {
        tti_row next = *row;
        if (tti_row_next(&field->breaks, &field->editor, &next) &&
            next.part_at + next.start == start + place)
            return tti_editor_before(&field->editor, start + place);
    }
    return start + place;
}

int64_t tti_area_place_at(int index, int x, int y)
{
    const tti_item *item = &tti_items[index];
    tti_field *field = item->field;
    tti_rect area = tti_layout_body(item);
    int64_t from_first = y - area.y - first_row_y(item);
    int64_t number = from_first / row_height(item);
    tti_row row;

    if (from_first < 0)
        return 0;
    if (number >= field->breaks.rows)
        return field->editor.text.length;
    row = tti_row_numbered(&field->breaks, &field->editor, number);
    return place_in_row(field, &row, x - area.x - padding_of(item));
}

int64_t tti_area_row_start(int index)
{
    tti_row row = cursor_row(&tti_items[index]);

    return row.part_at + row.start;
}

int64_t tti_area_row_end(int index)
{
    tti_row row = cursor_row(&tti_items[index]);

    return place_in_row(tti_items[index].field, &row, INT_MAX);
}

int64_t tti_area_rows_away(int index, int rows)
{
    tti_item *item = &tti_items[index];
    tti_field *field = item->field;
    tti_breaks *breaks = &field->breaks;
    tti_row row = cursor_row(item);
    int64_t start = row.part_at + row.start;

    if (field->wish_x < 0)
        field->wish_x = tti_edited_width(
            tti_pieces_view(&field->editor.text, start, row.length),
            (int)(field->editor.cursor - start), 0);
    /* The number is only right when all parts up to there are known. */
    for (;;) {
        int64_t number = row.number + rows;
        int part;
        if (number < 0)
            return 0;
        part = tti_breaks_part_of(breaks, number);
        for (int i = part; i != row.part; i += part < row.part ? 1 : -1)
            if (!breaks->parts[i].is_known)
                part = i; /* the nearest one to the cursor */
        if (breaks->parts[part].is_known && number >= breaks->rows)
            return field->editor.text.length;
        if (breaks->parts[part].is_known) {
            row = tti_row_numbered(breaks, &field->editor, number);
            return place_in_row(field, &row, field->wish_x);
        }
        know(item, part);
        row = cursor_row(item);
    }
}

/* ---- Drawing ---- */

static int inside(int64_t at, int64_t start, int length)
{
    return at < start ? 0 : at > start + length ? length : (int)(at - start);
}

void tti_area_draw(tti_picture *picture, const tti_item *item, int state)
{
    tti_field *field = item->field;
    const tti_editor *editor = &field->editor;
    tti_rect area = tti_layout_body(item);
    tti_rect before = picture->clip;
    int height = row_height(item);
    int64_t first = (item->offset - TTI_AREA_ABOVE) / height;
    int frame = tti_layout_frame(item);
    tti_row row;

    if (item->kind == TTI_LOG)
        state &= ~TTI_READ_ONLY; /* it always is: that needs no sign */
    if (frame > 0)
        tti_paint_box(picture, item->rect, state);
    tti_input_draw_bar(picture, (int)(item - tti_items));
    picture->clip = tti_rect_common(before, tti_picture_pixels(picture, area));
    row = tti_row_numbered(&field->breaks, editor, first > 0 ? first : 0);
    do {
        int64_t start = row.part_at + row.start;
        int64_t y = area.y + first_row_y(item) + row.number * height;
        tti_rect room = {area.x + padding_of(item), (int)y, area.width - 2 * padding_of(item),
                         height};
        tti_edited line = {NULL, row.length, 0, 0, -1, 0};
        tti_row next = row;
        int is_last;
        if (y >= area.y + area.height)
            break;
        /* A cursor at the end of a broken row stands at the start of the next one. */
        is_last = !tti_row_next(&field->breaks, editor, &next);
        if (state & TTI_FOCUSED) {
            line.from = inside(tti_editor_from(editor), start, row.length);
            line.to = inside(tti_editor_to(editor), start, row.length);
            if (editor->cursor >= start &&
                (is_last || editor->cursor < next.part_at + next.start))
                line.cursor = inside(editor->cursor, start, row.length);
        }
        line.text = tti_pieces_view(&editor->text, start, row.length);
        tti_paint_edited(picture, room, room.x, &line);
    } while (tti_row_next(&field->breaks, editor, &row));
    picture->clip = before;
    if (frame == 0 && (state & TTI_FOCUSED)) /* outside there is no room for it */
        tti_paint_inner_ring(picture, area);
}

/* ---- Files ---- */

int tti_area_is_reading(int index) { return tti_items[index].field->reading != NULL; }

int tti_area_read(int index, int fd)
{
    tti_field *field = tti_items[index].field;
    tti_reading *reading = tti_reading_start(fd);
    int error;

    if (reading == NULL)
        return TT_ERROR_SYSTEM;
    error = tti_field_empty(index);
    if (error != 0) {
        tti_reading_stop(reading);
        return error;
    }
    field->reading = reading;
    is_reading = 1;
    tti_input_changed(index);
    return 0;
}

static int add_block(int index, tti_block *block)
{
    tti_field *field = tti_items[index].field;
    tti_pieces fresh = {0};
    int error = tti_pieces_add(&fresh, block, block->bytes, block->used);
    int64_t cursor = field->editor.cursor;
    int64_t mark = field->editor.mark;

    if (error == 0)
        error = tti_area_reserve(index, block->used);
    if (error == 0)
        error = tti_editor_append(&field->editor, &fresh);
    if (error == 0) {
        /* Both stay, also where the text ended so far. That may be within a letter now. */
        tti_editor_move(&field->editor, mark, 0);
        tti_editor_move(&field->editor, cursor, 1);
        tti_area_changed(index);
        tti_input_changed(index);
    }
    tti_pieces_free(&fresh);
    return error;
}

static void end_reading(int index, int error)
{
    tti_item *item = &tti_items[index];
    tt_event event = {0};

    tti_reading_stop(item->field->reading);
    item->field->reading = NULL;
    /* Half a file looks like a whole one, and somebody could save it. */
    if (error != 0)
        tti_field_empty(index);
    tti_input_changed(index);
    event.type = TT_EVENT_LOADED;
    event.window = tti_item_handle(tti_windows[item->window].item);
    event.item = tti_item_handle(index);
    event.value = error;
    tti_event_add(&event);
}

/* 1 if there is more already. The thread can be faster than this is. */
static int go_on_reading(int index, int64_t end)
{
    tti_reading *reading = tti_items[index].field->reading;

    do {
        int state;
        tti_block *block = tti_reading_take(reading, &state);
        if (block == NULL) {
            if (state != 1)
                end_reading(index, state);
            return 0;
        }
        state = block->used > 0 ? add_block(index, block) : 0;
        tti_block_leave(block);
        if (state != 0) {
            end_reading(index, state);
            return 0;
        }
    } while (tti_clock_ms() < end);
    return 1;
}

/* ---- Work that takes long ---- */

/* 1 if there was not enough time for all of it. */
static int count_until(int index, int64_t end)
{
    tti_item *item = &tti_items[index];
    tti_rect before = tti_input_bar_handle(index);
    tti_rect after;

    while (item->field->breaks.unknown > 0 && tti_clock_ms() < end)
        know(item, item->field->breaks.next);
    after = tti_input_bar_handle(index);
    if (memcmp(&before, &after, sizeof before) != 0)
        tti_input_changed(index);
    return item->field->breaks.unknown > 0;
}

int tti_areas_work(void)
{
    int64_t end;
    int is_more = 0;

    if (!has_work && !is_reading)
        return 0;
    end = tti_clock_ms() + STEP_MS;
    has_work = is_reading = 0;
    for (int i = 0; i < tti_item_count; i++) {
        tti_field *field = tti_items[i].kind == TTI_AREA || tti_items[i].kind == TTI_LOG
                               ? tti_items[i].field
                               : NULL;
        if (field == NULL)
            continue;
        if (field->reading != NULL)
            is_more |= go_on_reading(i, end);
        is_reading |= field->reading != NULL;
        /* Without a size, nothing can be counted for good. */
        if (field->breaks.width > 0 && field->breaks.unknown > 0)
            is_more |= count_until(i, end);
    }
    has_work |= is_more;
    return is_more;
}
