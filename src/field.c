#include "field.h"
#include "clipboard.h"
#include "input.h"
#include "item.h"
#include "layout.h"
#include "look.h"
#include "paint.h"
#include "twotone.h"

#include <limits.h>
#include <locale.h>
#include <langinfo.h>
#include <stdlib.h>
#include <string.h>

int tti_field_is(int item) { return tti_items[item].field != NULL; }

/* A text area or a log. All others have one line. */
static int has_lines(const tti_item *item) { return !item->field->editor.one_line; }
static int line_height(const tti_item *item)
{
    return item->kind == TTI_LOG ? TTI_LOG_LINE : TTI_AREA_LINE;
}
static int padding_of(const tti_item *item)
{
    return item->kind == TTI_LOG ? TTI_LOG_PADDING : TTI_FIELD_PADDING;
}


tti_field *tti_field_new(int kind)
{
    tti_field *field = calloc(1, sizeof *field);

    if (field == NULL)
        return NULL;
    field->editor.one_line = kind != TTI_AREA && kind != TTI_LOG;
    field->editor.most = field->editor.one_line ? TTI_FIELD_MOST : TTI_AREA_MOST;
    field->read_only = kind == TTI_LOG;
    field->wish_x = -1;
    field->line_room = 16;
    field->line_count = 1;
    if (!field->editor.one_line && (field->lines = calloc(16, sizeof *field->lines)) == NULL) {
        free(field);
        return NULL;
    }
    return field;
}

void tti_field_free(tti_field *field)
{
    if (field == NULL)
        return;
    tti_editor_free(&field->editor);
    free(field->lines);
    free(field);
}

/* ---- Lines of an area ---- */

/* Where the next line starts, or -1 after the last one. A space may stick out: nobody
 * sees it. A word that is too long for a line is broken. Before the window has a size,
 * there is no room, and nothing is broken yet. */
static int line_after(const tti_editor *editor, int start, int room)
{
    const char *text = tti_editor_text(editor);
    const char *at = text + start;
    int after_space = -1;
    int width = 0;

    while (*at != '\0') {
        const char *here = at;
        int32_t code = tti_next_character(&at);
        if (code == '\n')
            return (int)(at - text);
        width += tti_edited_width(here, (int)(at - here), 0);
        if (code == ' ')
            after_space = (int)(at - text);
        else if (room > 0 && width > room && here > text + start)
            return after_space >= 0 ? after_space : (int)(here - text);
    }
    return -1;
}

/* Without memory, all is shown in one line: ugly, but nothing is lost. */
static int add_line(int **lines, int *count, int *room, int start)
{
    if (*count == *room) {
        int *larger = realloc(*lines, (size_t)*room * 2 * sizeof *larger);
        if (larger == NULL)
            return 0;
        *lines = larger;
        *room *= 2;
    }
    (*lines)[(*count)++] = start;
    return 1;
}

static void break_all(tti_field *field)
{
    int next = 0;

    field->line_count = 0;
    do {
        if (!add_line(&field->lines, &field->line_count, &field->line_room, next)) {
            field->line_count = 1;
            break;
        }
        next = line_after(&field->editor, next, field->width);
    } while (next >= 0);
}

/* The line in which this place is. */
static int line_of(const tti_field *field, int at)
{
    int first = 0;
    int last = field->line_count - 1;

    while (first < last) {
        int middle = (first + last + 1) / 2;
        if (field->lines[middle] <= at)
            first = middle;
        else
            last = middle - 1;
    }
    return first;
}

/* A text can have many thousands of lines. After a change, they are only broken again
 * from the line before it until a line starts where one started before. */
static void break_changed(tti_field *field)
{
    const tti_editor *editor = &field->editor;
    int moved = editor->changed_by;
    int first = line_of(field, editor->changed_at);
    int kept;       /* the first of the old lines that stays */
    int room = 16;
    int count = 0;
    int *fresh = malloc((size_t)room * sizeof *fresh);
    int next;

    first = first > 0 ? first - 1 : 0;
    kept = first + 1;
    next = field->lines[first];
    while (fresh != NULL && (next = line_after(editor, next, field->width)) >= 0) {
        while (kept < field->line_count && field->lines[kept] + moved < next)
            kept++;
        if (next >= editor->changed_to && kept < field->line_count &&
            field->lines[kept] + moved == next)
            break;
        if (!add_line(&fresh, &count, &room, next)) {
            free(fresh);
            fresh = NULL;
        }
    }
    if (next < 0)
        kept = field->line_count;
    if (fresh == NULL || first + 1 + count + field->line_count - kept > field->line_room) {
        free(fresh);
        break_all(field); /* makes room, too */
        return;
    }
    memmove(field->lines + first + 1 + count, field->lines + kept,
            (size_t)(field->line_count - kept) * sizeof *fresh);
    memcpy(field->lines + first + 1, fresh, (size_t)count * sizeof *fresh);
    field->line_count += count - (kept - first - 1);
    for (int i = first + 1 + count; i < field->line_count; i++)
        field->lines[i] += moved;
    free(fresh);
}

static void measure_area(tti_item *item)
{
    int64_t height = (int64_t)item->field->line_count * line_height(item) + 2 * TTI_AREA_ABOVE;

    item->content = height > INT_MAX ? INT_MAX : (int)height;
    item->seen = tti_layout_body(item).height;
}

/* The bytes of a line, without its line feed. */
static int line_length(const tti_field *field, int line)
{
    int end = line + 1 < field->line_count ? field->lines[line + 1] : field->editor.length;

    if (end > field->lines[line] && field->editor.bytes[end - 1] == '\n')
        end--;
    return end - field->lines[line];
}

/* ---- Where the text is ---- */

/* The part of a number without the two buttons. */
static tti_rect frame_of(const tti_item *item)
{
    tti_rect rect = item->rect;

    if (item->kind == TTI_NUMBER)
        rect.width -= 2 * (TTI_SMALL_BUTTON + TTI_SMALL_GAP);
    return tti_rect_sane(rect);
}

static tti_rect small_button(const tti_item *item, int is_plus)
{
    int from_right = is_plus ? TTI_SMALL_BUTTON : 2 * TTI_SMALL_BUTTON + TTI_SMALL_GAP;

    return (tti_rect){item->rect.x + item->rect.width - from_right, item->rect.y,
                      TTI_SMALL_BUTTON, TTI_SMALL_BUTTON};
}

static int is_wrong(const tti_item *item)
{
    int value;

    if (item->kind == TTI_NUMBER)
        return item->field->is_changed &&
               !(tti_number_read(tti_editor_text(&item->field->editor), item->field->places,
                                 &value) &&
                 value >= item->least && value <= item->most);
    return item->field->wrong;
}

/* Dots instead of letters? */
static int hides(const tti_field *field) { return field->editor.secret && !field->revealed; }

static int width_until(const tti_field *field, int at)
{
    return tti_edited_width(tti_editor_text(&field->editor), at, hides(field));
}

/* What stands at the end of its frame. */
static int marks_of(const tti_item *item)
{
    return (is_wrong(item) ? TTI_WRONG : 0) |
           (item->field->editor.secret ? TTI_WITH_EYE : 0) |
           (item->field->revealed ? TTI_REVEALED : 0);
}

/* Where the text of one line begins, and at which ends it is cut. */
static int start_of(const tti_item *item, int *cut)
{
    tti_rect room = tti_field_room(frame_of(item), 0, marks_of(item));
    int width = width_until(item->field, item->field->editor.length);

    *cut = 0;
    if (width <= room.width)
        return item->kind == TTI_NUMBER ? room.x + room.width - width : room.x;
    if (item->field->shift > 0)
        *cut |= TTI_CUT_LEFT;
    if (width - item->field->shift > room.width)
        *cut |= TTI_CUT_RIGHT;
    return room.x - item->field->shift;
}

/* Scrolls one line until the cursor can be seen. While the user is elsewhere, the
 * beginning says more. */
static void show_in_line(int index)
{
    enum { MARK = TTI_CUT_WIDTH + TTI_CUT_GAP - TTI_FIELD_PADDING };
    tti_item *item = &tti_items[index];
    tti_field *field = item->field;
    int room = tti_field_room(frame_of(item), 0, marks_of(item)).width;
    int hidden = width_until(field, field->editor.length) - room;
    int cursor = width_until(field, field->editor.cursor);

    if (!tti_input_has_focus(index)) {
        field->shift = 0;
        return;
    }
    /* Some of what comes next is shown, too. */
    if (cursor - field->shift < MARK)
        field->shift = cursor - MARK - room / 4;
    if (cursor - field->shift > room - MARK)
        field->shift = cursor - room + MARK;
    if (field->shift > hidden)
        field->shift = hidden;
    if (field->shift < 0)
        field->shift = 0;
}

static int can_see_cursor(const tti_item *item)
{
    int top = TTI_AREA_ABOVE +
              line_of(item->field, item->field->editor.cursor) * line_height(item) - item->offset;

    return top >= 0 && top + line_height(item) <= item->seen;
}

static void show_cursor(int index)
{
    tti_item *item = &tti_items[index];
    int top;
    int height;

    tti_input_changed(index);
    if (!has_lines(item)) {
        show_in_line(index);
        return;
    }
    if (!tti_input_has_focus(index)) {
        if (item->kind == TTI_AREA)
            tti_input_scroll_to(index, 0);
        return;
    }
    height = line_height(item);
    top = TTI_AREA_ABOVE + line_of(item->field, item->field->editor.cursor) * height;
    if (top - TTI_AREA_ABOVE < item->offset)
        tti_input_scroll_to(index, top - TTI_AREA_ABOVE);
    else if (top + height + TTI_AREA_ABOVE > item->offset + item->seen)
        tti_input_scroll_to(index, top + height + TTI_AREA_ABOVE - item->seen);
}

/* Then it moves on with each new line. As long as it has no size, too. */
static int is_log_at_end(const tti_item *item)
{
    return item->kind == TTI_LOG &&
           (item->seen <= 0 || item->offset >= item->content - item->seen);
}

/* Where the first line is, from the top of the area. The lines of a log that is not full
 * stand at its lower end. */
static int first_line(const tti_item *item)
{
    int empty = item->kind == TTI_LOG ? item->seen - item->content : 0;

    return TTI_AREA_ABOVE - item->offset + (empty > 0 ? empty : 0);
}

void tti_field_fit(int index)
{
    tti_item *item = &tti_items[index];
    tti_field *field = item->field;
    int width = tti_layout_body(item).width - 2 * padding_of(item) - TTI_CARET;
    int is_at_end = is_log_at_end(item);
    int is_cursor_seen;
    int first; /* of the lines that are seen, and the letter where it begins */
    int letter;

    if (!has_lines(item)) {
        show_in_line(index);
        return;
    }
    first = item->offset / line_height(item);
    letter = first > 0 && first < field->line_count ? field->lines[first] : 0;
    is_cursor_seen = item->kind == TTI_AREA && tti_input_has_focus(index) && can_see_cursor(item);
    if (width != field->width) {
        field->width = width;
        break_all(field);
        /* The user goes on reading at the same place. */
        if (letter > 0)
            item->offset += (line_of(field, letter) - first) * line_height(item);
    }
    measure_area(item);
    /* It may be too far now. */
    tti_input_scroll_to(index, is_at_end ? item->content - item->seen : item->offset);
    if (is_cursor_seen)
        show_cursor(index);
}

/* The place in a line of an area that is nearest to x, from the start of the text. */
static int place_in_line(const tti_field *field, int line, int x)
{
    const char *text = tti_editor_text(&field->editor) + field->lines[line];
    int length = line_length(field, line);
    int place = tti_edited_place(text, length, 0, x);

    /* The end of a broken line is the start of the next one. */
    if (place == length && line + 1 < field->line_count &&
        field->lines[line] + length == field->lines[line + 1] && length > 0)
        return tti_editor_before(&field->editor, field->lines[line] + length);
    return field->lines[line] + place;
}

static int place_at(const tti_item *item, int x, int y)
{
    const tti_field *field = item->field;

    if (has_lines(item)) {
        tti_rect area = tti_layout_body(item);
        int from_first = y - area.y - first_line(item);
        int line = from_first / line_height(item);
        if (from_first < 0)
            return 0;
        if (line >= field->line_count)
            return field->editor.length;
        return place_in_line(field, line, x - area.x - padding_of(item));
    } else {
        int cut;
        int start = start_of(item, &cut);
        return tti_edited_place(tti_editor_text(&field->editor), field->editor.length,
                                hides(field), x - start);
    }
}

/* ---- Drawing ---- */

static void draw_line(tti_picture *picture, const tti_item *item, int state)
{
    const tti_field *field = item->field;
    const tti_editor *editor = &field->editor;
    tti_rect frame = frame_of(item);
    tti_rect room;
    tti_edited line = {tti_editor_text(editor), editor->length, 0, 0, -1, hides(field)};
    int cut;
    int start = start_of(item, &cut);

    tti_paint_field(picture, frame, cut, state);
    room = tti_field_room(frame, cut, state);
    if (editor->length == 0 && item->text[0] != '\0') {
        tti_paint_text(picture, room, &tti_font_normal, item->text, TTI_AT_LEFT, TTI_INK);
        start = room.x;
    }
    if (state & TTI_FOCUSED) {
        line.from = tti_editor_from(editor);
        line.to = tti_editor_to(editor);
        line.cursor = editor->cursor;
    }
    room.width += TTI_CARET; /* for the cursor after the last letter */
    tti_paint_edited(picture, room, start, &line);
}

static int part(int at, int start, int length)
{
    return at < start ? 0 : at > start + length ? length : at - start;
}

static void draw_area(tti_picture *picture, const tti_item *item, int state)
{
    const tti_field *field = item->field;
    const tti_editor *editor = &field->editor;
    tti_rect area = tti_layout_body(item);
    tti_rect before = picture->clip;
    int height = line_height(item);
    int first = (item->offset - TTI_AREA_ABOVE) / height;
    int frame = tti_layout_frame(item);
    int cursor_line = line_of(field, editor->cursor);

    if (state & TTI_FOCUSED && frame > 0)
        tti_paint_ring(picture, item->rect);
    tti_fill(picture, item->rect, TTI_PAPER);
    if (state & TTI_DISABLED)
        tti_dotted_frame(picture, item->rect, 0);
    else if (item->kind == TTI_LOG || !(state & TTI_READ_ONLY))
        tti_frame(picture, item->rect, frame, TTI_INK);
    tti_paint_scroll_bar(picture, tti_layout_scroll_bar(item),
                         (tti_scrolled){item->offset, item->seen,
                                        item->content > item->seen ? item->content : item->seen},
                         tti_input_scroll_part((int)(item - tti_items)));
    picture->clip = tti_rect_common(before, tti_picture_pixels(picture, area));
    for (int i = first > 0 ? first : 0; i < field->line_count; i++) {
        tti_rect room = {area.x + padding_of(item), area.y + first_line(item) + i * height,
                         area.width - 2 * padding_of(item), height};
        int start = field->lines[i];
        int length = line_length(field, i);
        tti_edited line = {tti_editor_text(editor) + start, length, 0, 0, -1, 0};
        if (room.y >= area.y + area.height)
            break;
        if (state & TTI_FOCUSED) {
            line.from = part(tti_editor_from(editor), start, length);
            line.to = part(tti_editor_to(editor), start, length);
            if (i == cursor_line)
                line.cursor = part(editor->cursor, start, length);
        }
        tti_paint_edited(picture, room, room.x, &line);
    }
    picture->clip = before;
    if (frame == 0 && (state & TTI_FOCUSED)) /* outside there is no room for it */
        tti_frame(picture, tti_rect_grown(area, -TTI_FOCUS_GAP), TTI_FOCUS_LINE, TTI_INK);
}

void tti_field_draw(tti_picture *picture, int index, int state)
{
    const tti_item *item = &tti_items[index];
    int held = tti_input_scroll_part(index);

    state |= marks_of(item);
    if (item->field->read_only)
        state |= TTI_READ_ONLY;
    if (has_lines(item)) {
        draw_area(picture, item, state);
        return;
    }
    draw_line(picture, item, state);
    if (item->kind == TTI_NUMBER) {
        int is_off = state & TTI_READ_ONLY ? TTI_DISABLED : state & TTI_DISABLED;
        tti_paint_small_button(picture, small_button(item, 0), "-",
                               is_off | (held == TTI_BELOW ? TTI_PRESSED : 0));
        tti_paint_small_button(picture, small_button(item, 1), "+",
                               is_off | (held == TTI_ABOVE ? TTI_PRESSED : 0));
    }
}

/* ---- Changes ---- */

/* After every change of the text. */
static void text_changed(int index)
{
    tti_item *item = &tti_items[index];

    if (has_lines(item)) {
        break_changed(item->field);
        measure_area(item);
        tti_input_scroll_to(index, item->offset);
    }
    show_cursor(index);
}

static void user_changed(int index)
{
    text_changed(index);
    if (tti_items[index].kind == TTI_NUMBER)
        tti_items[index].field->is_changed = 1; /* it counts when it is complete */
    else
        tti_input_tell_change(index);
}

static int set_text(int index, const char *text)
{
    tti_field *field = tti_items[index].field;
    char *copy = tti_text_copy(text);
    int error;

    if (copy == NULL)
        return TT_ERROR_MEMORY;
    error = tti_editor_set(&field->editor, copy,
                           tti_editor_clean(&field->editor, copy, (int)strlen(copy)));
    tti_editor_wipe(copy, (int)strlen(text));
    free(copy);
    if (error == 0) {
        if (has_lines(&tti_items[index])) {
            tti_editor_move(&field->editor, 0, 0);
            break_all(field);
            measure_area(&tti_items[index]);
        }
        show_cursor(index);
    }
    return error;
}

static void reveal(int index, int on)
{
    if (tti_items[index].field->revealed == on)
        return;
    tti_items[index].field->revealed = on;
    show_cursor(index);
}

int tti_field_set(int index, const char *text)
{
    reveal(index, 0); /* another password may follow, and other people see the screen */
    /* What is there already keeps its cursor. */
    if (strcmp(text, tti_editor_text(&tti_items[index].field->editor)) == 0)
        return 0;
    return set_text(index, text);
}

int tti_field_set_number(int index, int value)
{
    tti_item *item = &tti_items[index];
    char text[TTI_NUMBER_SIZE];
    int error;

    tti_number_write(value, item->field->places, text);
    error = set_text(index, text);
    if (error != 0)
        return error;
    item->value = value;
    item->field->is_changed = 0;
    return 0;
}

/* ---- Logs ---- */

static int count_feeds(const char *bytes, int length)
{
    int count = 0;

    for (int i = 0; i < length; i++)
        count += bytes[i] == '\n';
    return count;
}

/* The oldest lines go until there is room for so many new lines and bytes. The user goes
 * on reading the same ones, if they are still there. */
static void drop_old_lines(tti_item *item, int lines, int bytes)
{
    tti_field *field = item->field;
    tti_editor *editor = &field->editor;
    int before = field->line_count;
    int at = 0;

    while (field->kept > 0 && (field->kept + lines > field->lines_most ||
                               editor->length - at + bytes > editor->most)) {
        const char *feed = editor->bytes == NULL ? NULL
                                                 : memchr(editor->bytes + at, '\n',
                                                          (size_t)(editor->length - at));
        at = feed == NULL ? editor->length : (int)(feed - editor->bytes) + 1;
        field->kept--;
    }
    if (at == 0)
        return;
    tti_editor_drop(editor, at);
    break_changed(field);
    item->offset -= (before - field->line_count) * TTI_LOG_LINE;
    item->offset = item->offset < 0 ? 0 : item->offset;
}

int tti_field_log(int index, const char *text)
{
    tti_item *item = &tti_items[index];
    tti_field *field = item->field;
    int is_at_end = is_log_at_end(item);
    size_t size = strlen(text);
    char *copy = malloc(size + 2);
    int length;
    int lines;
    int from = 0;
    int is_first;
    int error;

    if (copy == NULL)
        return TT_ERROR_MEMORY;
    copy[0] = '\n';
    memcpy(copy + 1, text, size + 1);
    length = tti_editor_clean(&field->editor, copy, (int)size + 1);
    lines = count_feeds(copy, length);
    for (; lines > field->lines_most; lines--) /* too many already in this text */
        from += 1 + (int)strcspn(copy + from + 1, "\n");
    drop_old_lines(item, lines, length - from);
    is_first = field->kept == 0; /* it needs no line feed before it */
    from += is_first;
    error = tti_editor_append(&field->editor, copy + from, length - from);
    free(copy);
    if (error != 0)
        return error;
    field->kept += lines;
    break_changed(field);
    measure_area(item);
    tti_input_scroll_to(index, is_at_end ? item->content - item->seen : item->offset);
    tti_input_changed(index);
    return 0;
}

void tti_field_clear_log(int index)
{
    if (set_text(index, "") == 0)
        tti_items[index].field->kept = 0;
    tti_items[index].offset = 0;
}

void tti_field_paste(int index, char *bytes, int length)
{
    tti_field *field = tti_items[index].field;

    if (field->read_only || tti_items[index].disabled)
        return;
    length = tti_editor_clean(&field->editor, bytes, length);
    if (length > 0 && tti_editor_paste(&field->editor, bytes, length) == 0)
        user_changed(index);
}

/* ---- Numbers ---- */

/* What the user's language puts between 19 and 5. The program's own language settings
 * are left alone. */
static char separator(void)
{
    static char sign;

    if (sign == '\0') {
        locale_t language = newlocale(LC_NUMERIC_MASK, "", (locale_t)0);
        sign = '.';
        if (language != (locale_t)0) {
            sign = nl_langinfo_l(RADIXCHAR, language)[0] == ',' ? ',' : '.';
            freelocale(language);
        }
    }
    return sign;
}

void tti_number_write(int value, int places, char *text)
{
    char digits[TTI_NUMBER_SIZE];
    unsigned rest = value < 0 ? 0u - (unsigned)value : (unsigned)value;
    int count = 0;

    do {
        if (count == places && places > 0)
            digits[count++] = separator();
        digits[count++] = (char)('0' + rest % 10);
        rest /= 10;
    } while (rest > 0 || count <= places + (places > 0));
    if (value < 0)
        *text++ = '-';
    while (count > 0)
        *text++ = digits[--count];
    *text = '\0';
}

int tti_number_read(const char *text, int places, int *value)
{
    int is_negative = 0;
    int after = -1; /* digits after the separator, or -1 before it */
    int digits = 0;
    int64_t number = 0;

    while (*text == ' ')
        text++;
    if (*text == '-' || *text == '+')
        is_negative = *text++ == '-';
    for (; *text != '\0' && *text != ' '; text++) {
        if ((*text == ',' || *text == '.') && after < 0) {
            after = 0;
        } else if (*text >= '0' && *text <= '9') {
            number = number * 10 + (*text - '0');
            digits++;
            after += after >= 0;
        } else {
            return 0;
        }
        if (after > places || number > (int64_t)INT_MAX + 1)
            return 0;
    }
    while (*text == ' ')
        text++;
    for (int i = after < 0 ? 0 : after; i < places; i++)
        if ((number *= 10) > (int64_t)INT_MAX + 1)
            return 0;
    number = is_negative ? -number : number;
    if (*text != '\0' || digits == 0 || number > INT_MAX)
        return 0;
    *value = (int)number;
    return 1;
}

/* Takes what was typed, if it is valid. The program hears of it only now: while
 * somebody types 195, neither 1 nor 19 is meant. */
static void take_number(int index)
{
    tti_item *item = &tti_items[index];
    int value = item->value;

    if (!item->field->is_changed)
        return;
    if (!is_wrong(item))
        tti_number_read(tti_editor_text(&item->field->editor), item->field->places, &value);
    if (tti_items[index].value != value) {
        tti_field_set_number(index, value);
        tti_input_tell_change(index);
    } else {
        tti_field_set_number(index, value); /* shows it in the usual form */
    }
}

void tti_field_finish(int index)
{
    if (tti_items[index].kind == TTI_NUMBER)
        take_number(index);
}

void tti_field_give_up(int index)
{
    if (tti_items[index].kind == TTI_NUMBER && tti_items[index].field->is_changed)
        tti_field_set_number(index, tti_items[index].value);
    reveal(index, 0);
}

void tti_field_hide(int index)
{
    if (!tti_items[index].field->revealed)
        return;
    reveal(index, 0);
    tti_input_changed(index);
}

void tti_field_leave(int index)
{
    tti_field_finish(index);
    reveal(index, 0);
    if (!has_lines(&tti_items[index]))
        show_in_line(index);
    tti_input_changed(index);
}

/* What is typed next replaces the old text. That is the usual way in one line. */
void tti_field_enter(int index)
{
    tti_editor *editor = &tti_items[index].field->editor;

    if (!has_lines(&tti_items[index])) {
        tti_editor_move(editor, 0, 0);
        tti_editor_move(editor, editor->length, 1);
    }
    if (tti_items[index].kind != TTI_LOG) /* it stays where the user reads */
        show_cursor(index);
}

void tti_field_step(int index, int up)
{
    tti_item *item = &tti_items[index];
    int64_t value;

    if (item->field->read_only)
        return;
    take_number(index);
    value = (int64_t)item->value + (up ? item->step : -(int64_t)item->step);
    value = value < item->least ? item->least : value > item->most ? item->most : value;
    if (value != item->value) {
        tti_field_set_number(index, (int)value);
        tti_input_tell_change(index);
    }
}

/* The eye of a password. */
static int is_on_eye(const tti_item *item, int x, int y)
{
    tti_rect end = frame_of(item);

    if (!item->field->editor.secret)
        return 0;
    end.x += end.width - TTI_BORDER - TTI_FIELD_END;
    end.width = TTI_FIELD_END + TTI_BORDER;
    return tti_rect_contains(end, x, y);
}

int tti_field_button_at(int index, int x, int y)
{
    const tti_item *item = &tti_items[index];

    if (item->kind != TTI_NUMBER)
        return is_on_eye(item, x, y) ? TTI_ABOVE : TTI_NOWHERE;
    return tti_rect_contains(small_button(item, 0), x, y)   ? TTI_BELOW
           : tti_rect_contains(small_button(item, 1), x, y) ? TTI_ABOVE
                                                            : TTI_NOWHERE;
}

void tti_field_press_button(int index, int button)
{
    if (tti_items[index].kind == TTI_NUMBER)
        tti_field_step(index, button == TTI_ABOVE);
    else
        reveal(index, !tti_items[index].field->revealed);
}

/* ---- Pointer ---- */

/* The middle button of all programs puts in what was selected last. */
static void offer_selected(int index)
{
    const tti_editor *editor = &tti_items[index].field->editor;
    int from = tti_editor_from(editor);
    int to = tti_editor_to(editor);

    if (from < to && !editor->secret)
        tti_clipboard_offer(TTI_SELECTED, editor->bytes + from, to - from);
}

static void move(int index, int to, int select)
{
    tti_items[index].field->wish_x = -1;
    tti_editor_move(&tti_items[index].field->editor, to, select);
    show_cursor(index);
}

void tti_field_press(int index, int x, int y, int clicks)
{
    tti_editor *editor = &tti_items[index].field->editor;
    int place = place_at(&tti_items[index], x, y);

    tti_clipboard_forget_question();
    move(index, place, 0);
    if (clicks == 2 && !editor->secret) {
        tti_editor_select_word(editor, place);
    } else if (clicks == 3 || clicks == 2) {
        tti_editor_move(editor, 0, 0);
        tti_editor_move(editor, editor->length, 1);
    }
    tti_input_changed(index);
}

void tti_field_drag(int index, int x, int y)
{
    int place = place_at(&tti_items[index], x, y);

    if (place != tti_items[index].field->editor.cursor)
        move(index, place, 1);
}

void tti_field_release(int index) { offer_selected(index); }

void tti_field_middle(int index, int x, int y)
{
    if (tti_items[index].field->read_only)
        return;
    move(index, place_at(&tti_items[index], x, y), 0);
    tti_clipboard_ask(TTI_SELECTED, index);
}

/* ---- Keyboard ---- */

/* Up and down in an area, some lines at once. */
static int lines_away(int index, int lines)
{
    tti_field *field = tti_items[index].field;
    int line = line_of(field, field->editor.cursor);
    int start = field->lines[line];
    int target = line + lines;

    if (field->wish_x < 0)
        field->wish_x = tti_edited_width(tti_editor_text(&field->editor) + start,
                                         field->editor.cursor - start, 0);
    if (target < 0)
        return 0;
    if (target >= field->line_count)
        return field->editor.length;
    return place_in_line(field, target, field->wish_x);
}

/* Where a key moves the cursor, or -1 if it does not. */
static int target_of(int index, int key, int with_ctrl)
{
    const tti_item *item = &tti_items[index];
    const tti_field *field = item->field;
    const tti_editor *editor = &field->editor;
    int is_area = has_lines(item);
    int by_word = with_ctrl && !editor->secret; /* and tells nobody where words end */
    int page = item->seen / line_height(item) - 1;
    int line = is_area ? line_of(field, editor->cursor) : 0;
    int start = is_area && !with_ctrl ? field->lines[line] : 0;

    switch (key) {
    case TT_KEY_LEFT:
        return by_word ? tti_editor_word_before(editor, editor->cursor)
                       : tti_editor_before(editor, editor->cursor);
    case TT_KEY_RIGHT:
        return by_word ? tti_editor_word_after(editor, editor->cursor)
                       : tti_editor_after(editor, editor->cursor);
    case TT_KEY_HOME: return start;
    case TT_KEY_END:
        return is_area && !with_ctrl ? place_in_line(field, line, INT_MAX) : editor->length;
    default: break;
    }
    if (!is_area || with_ctrl)
        return -1;
    switch (key) {
    case TT_KEY_UP: return lines_away(index, -1);
    case TT_KEY_DOWN: return lines_away(index, 1);
    case TT_KEY_PAGE_UP: return lines_away(index, page > 1 ? -page : -1);
    case TT_KEY_PAGE_DOWN: return lines_away(index, page > 1 ? page : 1);
    default: return -1;
    }
}

static int moving_key(int index, int key, int modifiers)
{
    tti_editor *editor = &tti_items[index].field->editor;
    int select = (modifiers & TT_SHIFT) != 0;
    int target = target_of(index, key, (modifiers & TT_CTRL) != 0);
    int wish_x = tti_items[index].field->wish_x;

    if (target < 0)
        return 0;
    /* Without Shift, an arrow only leaves the selection. */
    if (!select && editor->cursor != editor->mark && !(modifiers & TT_CTRL)) {
        if (key == TT_KEY_LEFT)
            target = tti_editor_from(editor);
        if (key == TT_KEY_RIGHT)
            target = tti_editor_to(editor);
    }
    /* At its end, the page of the area around this one is meant. */
    if (!select && target == editor->cursor && editor->cursor == editor->mark &&
        (key == TT_KEY_PAGE_UP || key == TT_KEY_PAGE_DOWN))
        return 0;
    move(index, target, select);
    if (key == TT_KEY_UP || key == TT_KEY_DOWN || key == TT_KEY_PAGE_UP ||
        key == TT_KEY_PAGE_DOWN)
        tti_items[index].field->wish_x = wish_x;
    if (select)
        offer_selected(index);
    return 1;
}

static void removing_key(int index, int key, int with_ctrl)
{
    tti_editor *editor = &tti_items[index].field->editor;
    int length = editor->length;
    int direction = key == TT_KEY_BACKSPACE ? TT_KEY_LEFT : TT_KEY_RIGHT;

    if (tti_editor_remove(editor, target_of(index, direction, with_ctrl)) == 0 &&
        editor->length != length)
        user_changed(index);
}

/* Ctrl with a letter. 1 if it was one of ours. */
static int command_key(int index, int key, int with_shift)
{
    tti_field *field = tti_items[index].field;
    tti_editor *editor = &field->editor;
    int from = tti_editor_from(editor);
    int to = tti_editor_to(editor);
    int before = editor->changes;

    switch (key) {
    case 'a':
        tti_editor_move(editor, 0, 0);
        tti_editor_move(editor, editor->length, 1);
        offer_selected(index);
        tti_input_changed(index);
        return 1;
    case 'c':
    case 'x':
        if (from == to || editor->secret)
            return 1;
        tti_clipboard_offer(TTI_CLIPBOARD, editor->bytes + from, to - from);
        if (key == 'x' && !field->read_only)
            tti_editor_remove(editor, from);
        break;
    case 'v':
        if (!field->read_only)
            tti_clipboard_ask(TTI_CLIPBOARD, index);
        return 1;
    case 'e': /* the eye */
        if (!editor->secret)
            return 0;
        reveal(index, !field->revealed);
        return 1;
    case 'y':
    case 'z':
        if (field->read_only)
            return 1;
        if (key == 'y' || with_shift)
            tti_editor_redo(editor);
        else
            tti_editor_undo(editor);
        break;
    default: return 0;
    }
    if (editor->changes != before)
        user_changed(index);
    return 1;
}

/* An input method can send a whole sentence at once. It is one change, and what user_changed()
 * looks at is only the last one. */
static void type(int index, const char *text)
{
    tti_editor *editor = &tti_items[index].field->editor;
    int before = editor->changes;
    int length = (int)strlen(text);
    char *copy = tti_text_copy(text);

    if (copy == NULL)
        return;
    tti_editor_type(editor, copy, tti_editor_clean(editor, copy, length));
    tti_editor_wipe(copy, length);
    free(copy);
    if (editor->changes != before)
        user_changed(index);
}

/* Enter ends a number, but not one that is wrong: then nothing happens, and the mark in
 * the field says why. Escape brings the old one back. */
static int number_key(int index, int key)
{
    tti_item *item = &tti_items[index];

    if (!item->field->is_changed)
        return 0;
    if (key == TT_KEY_ESCAPE) {
        tti_field_set_number(index, item->value);
        return 1;
    }
    if (is_wrong(item))
        return 1;
    take_number(index);
    return 0;
}

int tti_field_key(int index, int key, int modifiers, const char *text)
{
    const tti_item *item = &tti_items[index];
    int with_ctrl = (modifiers & TT_CTRL) != 0;

    if (modifiers & TT_ALT)
        return 0;
    if (item->kind == TTI_NUMBER && with_ctrl && (key == TT_KEY_UP || key == TT_KEY_DOWN)) {
        tti_field_step(index, key == TT_KEY_UP);
        return 1;
    }
    /* What was asked for belongs to the place where the cursor was. */
    tti_clipboard_forget_question();
    if (moving_key(index, key, modifiers))
        return 1;
    if (item->kind == TTI_NUMBER && (key == TT_KEY_ENTER || key == TT_KEY_ESCAPE))
        return number_key(index, key);
    if (with_ctrl && key > ' ' && key < 0x7F) {
        tti_key_simplify(&key, &modifiers);
        return command_key(index, key, (modifiers & TT_SHIFT) != 0);
    }
    if ((key == TT_KEY_BACKSPACE || key == TT_KEY_DELETE) && item->kind != TTI_LOG) {
        if (!item->field->read_only)
            removing_key(index, key, with_ctrl);
        return 1;
    }
    if (key == TT_KEY_ENTER && item->kind == TTI_AREA && !with_ctrl)
        text = "\n";
    else if (with_ctrl || (unsigned char)text[0] < ' ' || text[0] == 0x7F)
        return 0;
    /* The keys of buttons still work there. In a log it may be one that stops something. */
    if (item->field->read_only)
        return item->kind != TTI_LOG && key != ' ' && key != TT_KEY_ENTER;
    type(index, text);
    return 1;
}
