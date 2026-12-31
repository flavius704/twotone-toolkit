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
    const tti_field *field = item->field;

    if (item->kind == TTI_LOG)
        return TTI_LOG_LINE;
    return field->row_height > 0
               ? field->row_height
               : field->breaks.font->height + TTI_AREA_LINE - tti_font_normal.height;
}

/* A text that fills its page has more air around it, but no frame. */
static int is_document(const tti_item *item)
{
    return item->kind == TTI_AREA && tti_layout_frame(item) == 0;
}

static int padding_of(const tti_item *item)
{
    return item->kind == TTI_LOG ? TTI_LOG_PADDING
                                 : TTI_FIELD_PADDING + (is_document(item) ? TTI_DOCUMENT_AIR : 0);
}

static int above_of(const tti_item *item)
{
    return TTI_AREA_ABOVE + (is_document(item) ? TTI_DOCUMENT_AIR : 0);
}

/* For the letters, with the cursor behind the last one. */
int tti_area_width(const tti_item *item)
{
    return tti_layout_body(item).width - 2 * padding_of(item) - TTI_CARET;
}

int tti_area_page(const tti_item *item) { return item->seen / row_height(item); }

/* ---- Rows that are known, and others ---- */

static void measure(tti_item *item)
{
    item->content = item->field->breaks.rows * row_height(item) + 2 * above_of(item);
    item->seen = tti_layout_body(item).height;
}

/* How far it goes to the side. */
static void measure_across(tti_item *item)
{
    tti_field *field = item->field;
    int64_t hidden;

    if (!field->breaks.is_unbroken)
        return;
    field->widest = tti_breaks_widest(&field->breaks);
    hidden = field->widest - tti_area_width(item);
    if (field->breaks.unknown == 0 && field->across > hidden)
        field->across = hidden > 0 ? hidden : 0;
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

    while (!breaks->is_unbroken && part < breaks->count &&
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

    return above_of(item) - item->offset + (empty > 0 ? empty : 0);
}

/* ---- Changes ---- */

static void work_later(const tti_item *item)
{
    if (item->field->breaks.unknown > 0)
        has_work = 1;
}

/* What is written gets the more common kind of line break. If there are as many of both, or none
 * at all, it stays as it is. */
void tti_area_choose_break(int index)
{
    tti_field *field = tti_items[index].field;
    int64_t all = tti_breaks_lines(&field->breaks) - 1;
    int64_t returns = tti_breaks_returns(&field->breaks);

    if (all > 0 && returns * 2 != all)
        field->editor.with_return = returns * 2 > all;
}

int tti_area_set(int index)
{
    tti_item *item = &tti_items[index];
    tti_field *field = item->field;
    int error = tti_breaks_set(&field->breaks, &field->editor);

    if (error != 0)
        return error;
    tti_area_choose_break(index);
    measure(item);
    know_first(item, AT_ONCE);
    field->across = 0;
    measure_across(item);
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

    tti_area_choose_break(index);

    /* The area shows as many rows from the start of the text as before. So nothing that is
     * counted here may move it. */
    for (int i = 0; i < count && i < AT_ONCE; i++)
        tti_breaks_count(&field->breaks, &field->editor, first + i);
    measure(item);
    know_first(item, AT_ONCE);
    measure_across(item);
    work_later(item);
    scroll_to(index, item->offset);
    tti_area_scrolled(index);
}

void tti_area_scroll_across(int index, int64_t across)
{
    tti_item *item = &tti_items[index];
    int64_t hidden = item->field->widest - tti_area_width(item);

    across = across > hidden ? hidden : across;
    across = across < 0 ? 0 : across;
    if (across != item->field->across)
        tti_input_changed(index);
    item->field->across = across;
}

/* It moves by more than a letter, so that not every key moves all of the text. */
static void show_cursor_across(int index)
{
    tti_item *item = &tti_items[index];
    tti_field *field = item->field;
    tti_row row = cursor_row(item);
    int64_t x = tti_row_x(&field->breaks, &field->editor, &row, field->editor.cursor);
    int width = tti_area_width(item);

    if (width <= 0)
        return;
    field->widest = x > field->widest ? x : field->widest;
    if (x < field->across)
        tti_area_scroll_across(index, x - width / 4);
    else if (x > field->across + width)
        tti_area_scroll_across(index, x - width + width / 4);
    if (x > field->across + width) /* there is nothing behind it */
        tti_area_scroll_across(index, x - width);
}

void tti_area_show_cursor(int index)
{
    if (tti_input_has_focus(index))
        tti_area_scroll_to_cursor(index);
}

void tti_area_scroll_to_cursor(int index)
{
    tti_item *item = &tti_items[index];
    int height = row_height(item);

    /* Again if rows between the top and the cursor turned out to be more or fewer. */
    for (int i = 0; i < AT_ONCE; i++) {
        int64_t top = cursor_row(item).number * height;
        if (top < item->offset)
            tti_input_scroll_to(index, top);
        else if (top + height + 2 * above_of(item) > item->offset + item->seen)
            tti_input_scroll_to(index, top + height + 2 * above_of(item) - item->seen);
        else
            break;
    }
    if (item->field->breaks.is_unbroken)
        show_cursor_across(index);
}

static int can_see_cursor(tti_item *item)
{
    int height = row_height(item);
    int64_t top = above_of(item) + cursor_row(item).number * height - item->offset;

    return top >= 0 && top + height <= item->seen;
}

/* Breaks the rows anew. The user goes on reading at the same place. */
static void break_anew(tti_item *item, int width, const tti_font *font, int row_height_wanted,
                       int is_unbroken)
{
    tti_field *field = item->field;
    tti_breaks *breaks = &field->breaks;
    int height = row_height(item);
    int64_t first = item->offset / height; /* row that is seen */
    int64_t rest = item->offset % height;
    int64_t letter = 0; /* where it begins */

    if (first > 0) {
        tti_row row = tti_row_numbered(breaks, &field->editor, first);
        letter = row.part_at + row.start;
    }
    tti_breaks_fit(breaks, width);
    if (font != breaks->font || is_unbroken != breaks->is_unbroken)
        tti_breaks_look(breaks, font, is_unbroken);
    field->row_height = row_height_wanted;
    height = row_height(item);
    know_first(item, AT_ONCE);
    know(item, tti_breaks_part_at(breaks, letter));
    tti_breaks_guess(breaks);
    if (letter > 0)
        item->offset = rest + tti_row_at(breaks, &field->editor, letter).number * height;
    else
        item->offset = first > 0 ? 0 : rest;
    work_later(item);
}

void tti_area_look(int index, const tti_font *font, int height, int is_unbroken)
{
    tti_item *item = &tti_items[index];
    tti_field *field = item->field;

    field->across = is_unbroken ? field->across : 0;
    field->wish_x = -1;
    break_anew(item, field->breaks.width, font, height, is_unbroken);
    item->has_bar_below = is_unbroken;
    measure(item);
    measure_across(item);
    tti_window_arrange(item->window); /* the bar takes room */
}

void tti_area_fit(int index)
{
    tti_item *item = &tti_items[index];
    tti_field *field = item->field;
    tti_breaks *breaks = &field->breaks;
    int width = tti_area_width(item);
    int is_at_end = tti_area_is_log_at_end(item);
    int is_cursor_seen = item->kind == TTI_AREA && tti_input_has_focus(index) &&
                         can_see_cursor(item);

    if (breaks->is_unbroken)
        tti_breaks_fit(breaks, width);
    else if (width != breaks->width)
        break_anew(item, width, breaks->font, field->row_height, 0);
    measure(item);
    measure_across(item);
    /* It may be too far now. */
    scroll_to(index, is_at_end ? item->content - item->seen : item->offset);
    if (is_cursor_seen)
        tti_area_show_cursor(index);
}

/* ---- Places ---- */

/* The place in a row that is nearest to x, from the start of the text. */
static int64_t place_in_row(tti_field *field, const tti_row *row, int64_t x)
{
    int64_t start = row->part_at + row->start;
    int64_t place = tti_row_place(&field->breaks, &field->editor, row, &x);

    /* The end of a broken line is the start of the next one. */
    if (place == start + row->length && row->length > 0) {
        tti_row next = *row;
        if (tti_row_next(&field->breaks, &field->editor, &next) &&
            next.part_at + next.start == place)
            return tti_editor_before(&field->editor, place);
    }
    return place;
}

static int limited_to(int64_t length, int most)
{
    return length < -most ? -most : length > most ? most : (int)length;
}

tti_rect tti_area_cursor(int index)
{
    tti_item *item = &tti_items[index];
    tti_field *field = item->field;
    tti_rect body = tti_layout_body(item);
    tti_row row = cursor_row(item);
    int64_t x = tti_row_x(&field->breaks, &field->editor, &row, field->editor.cursor);
    int64_t y = first_row_y(item) + row.number * row_height(item);

    /* One that is far away is only far. */
    return (tti_rect){body.x + padding_of(item) + limited_to(x - field->across, INT16_MAX),
                      body.y + limited_to(y, INT16_MAX), 1, row_height(item)};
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
    return place_in_row(field, &row, x - area.x - padding_of(item) + field->across);
}

int64_t tti_area_row_start(int index)
{
    tti_row row = cursor_row(&tti_items[index]);

    return row.part_at + row.start;
}

int64_t tti_area_row_end(int index)
{
    tti_row row = cursor_row(&tti_items[index]);

    return place_in_row(tti_items[index].field, &row, INT64_MAX);
}

int64_t tti_area_rows_away(int index, int rows)
{
    tti_item *item = &tti_items[index];
    tti_field *field = item->field;
    tti_breaks *breaks = &field->breaks;
    tti_row row = cursor_row(item);

    if (field->wish_x < 0)
        field->wish_x = tti_row_x(breaks, &field->editor, &row, field->editor.cursor);
    /* The number is only right when all parts up to there are known. */
    for (;;) {
        int64_t number = row.number + rows;
        int part;
        if (number < 0)
            return 0;
        part = tti_breaks_part_of(breaks, number);
        for (int i = part; i != row.part; i += part < row.part ? 1 : -1)
            if (!breaks->parts[i].is_known && !breaks->is_unbroken)
                part = i; /* the nearest one to the cursor */
        if ((breaks->parts[part].is_known || breaks->is_unbroken) && number >= breaks->rows)
            return field->editor.text.length;
        if (breaks->parts[part].is_known || breaks->is_unbroken) {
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

/* What can be seen of a row. In a very long one, only a small part is even looked at. */
static void draw_row(tti_picture *picture, const tti_item *item, const tti_row *row,
                     tti_rect room, int state)
{
    enum { ENOUGH = 16 * 1024 }; /* for the widest window */
    tti_field *field = item->field;
    const tti_editor *editor = &field->editor;
    int64_t end = row->part_at + row->start + row->length;
    int64_t from = row->part_at + row->start;
    int64_t x = field->across - 2 * field->breaks.font->height; /* some letters before it */
    tti_edited line = {field->breaks.font, NULL, 0, 0, 0, -1, 0};

    if (x > 0)
        from = tti_row_place(&field->breaks, editor, row, &x);
    else
        x = 0;
    line.length = (int)(end - from);
    if (field->breaks.is_unbroken && end - from > ENOUGH)
        line.length = ENOUGH;
    /* A selection stays black in an area without the keyboard: a window for searching shows
     * there what it has found. */
    if ((state & TTI_FOCUSED) || item->kind == TTI_AREA) {
        line.from = inside(tti_editor_from(editor), from, line.length);
        line.to = inside(tti_editor_to(editor), from, line.length);
    }
    if ((state & TTI_FOCUSED) && tti_windows[item->window].has_keyboard) {
        tti_row next = *row;
        /* A cursor at the end of a broken row stands at the start of the next one. */
        if (editor->cursor >= from && (!tti_row_next(&field->breaks, editor, &next) ||
                                       editor->cursor < next.part_at + next.start))
            line.cursor = inside(editor->cursor, from, line.length);
    }
    line.text = tti_pieces_view(&editor->text, from, line.length);
    tti_paint_edited(picture, room, room.x - (int)(field->across - x), &line);
}

void tti_area_draw(tti_picture *picture, const tti_item *item, int state)
{
    tti_field *field = item->field;
    const tti_editor *editor = &field->editor;
    tti_rect area = tti_layout_body(item);
    tti_rect before = picture->clip;
    int height = row_height(item);
    int64_t first = (item->offset - above_of(item)) / height;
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
        int64_t y = area.y + first_row_y(item) + row.number * height;
        tti_rect room = {area.x + padding_of(item), (int)y, area.width - 2 * padding_of(item),
                         height};
        if (y >= area.y + area.height)
            break;
        draw_row(picture, item, &row, room, state);
    } while (tti_row_next(&field->breaks, editor, &row));
    picture->clip = before;
    /* Outside there is no room for it. In a document the cursor is enough. */
    if (frame == 0 && !is_document(item) && (state & TTI_FOCUSED))
        tti_paint_inner_ring(picture, area);
}

/* ---- Files ---- */

int tti_area_is_reading(int index) { return tti_items[index].field->reading != NULL; }

int tti_area_read(int index, int fd)
{
    tti_field *field = tti_items[index].field;
    tti_reading *reading;
    int error = tti_reading_start(&reading, fd);

    if (error != 0)
        return error;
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

/* ---- What the program hears ---- */

static int is_same(const tti_told *one, const tti_told *other)
{
    return one->cursor == other->cursor && one->mark == other->mark &&
           one->changes == other->changes && one->possible == other->possible &&
           one->others == other->others;
}

/* The program asks for all the rest: this only has to notice that something is new. */
static tti_told what_to_tell(int index)
{
    const tti_field *field = tti_items[index].field;
    const tti_editor *editor = &field->editor;
    int is_reading = field->reading != NULL;

    return (tti_told){1,
                      editor->cursor,
                      editor->mark,
                      is_reading ? 0 : editor->changes, /* each part of the file is one */
                      tti_field_possible(index),
                      is_reading | tti_editor_is_changed(editor) << 1 |
                          editor->with_return << 2 | (field->breaks.unknown > 0) << 3};
}

void tti_areas_tell(void)
{
    for (int i = 0; i < tti_item_count; i++) {
        tti_told *told;
        tti_told now;
        if (tti_items[i].kind != TTI_AREA)
            continue;
        told = &tti_items[i].field->told;
        now = what_to_tell(i);
        if (told->is_known && !is_same(told, &now)) {
            tt_event event = {0};
            event.type = TT_EVENT_CURSOR;
            event.window = tti_item_handle(tti_windows[tti_items[i].window].item);
            event.item = tti_item_handle(i);
            tti_event_add(&event);
        }
        *told = now;
    }
}

/* ---- Work that takes long ---- */

/* 1 if there was not enough time for all of it. */
static int count_until(int index, int64_t end)
{
    tti_item *item = &tti_items[index];
    tti_rect before = tti_input_bar_handle(index);
    tti_rect after;
    int64_t widest = item->field->widest;

    while (item->field->breaks.unknown > 0 && tti_clock_ms() < end)
        know(item, item->field->breaks.next);
    after = tti_input_bar_handle(index);
    measure_across(item);
    if (memcmp(&before, &after, sizeof before) != 0 || item->field->widest != widest)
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
