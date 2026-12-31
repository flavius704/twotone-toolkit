#include "field.h"
#include "area.h"
#include "clipboard.h"
#include "event.h"
#include "input.h"
#include "item.h"
#include "layout.h"
#include "look.h"
#include "paint.h"
#include "toolkit.h"
#include "twotone.h"

#include <limits.h>
#include <locale.h>
#include <langinfo.h>
#include <stdlib.h>
#include <string.h>

int tti_field_is(int item) { return tti_items[item].field != NULL; }

/* A text area or a log. All others have one line. */
static int has_lines(const tti_item *item) { return !item->field->editor.one_line; }

tti_field *tti_field_new(int kind)
{
    tti_field *field = calloc(1, sizeof *field);

    if (field == NULL)
        return NULL;
    field->editor.one_line = kind != TTI_AREA && kind != TTI_LOG;
    field->editor.most = field->editor.one_line ? TTI_FIELD_MOST
                         : kind == TTI_LOG      ? TTI_LOG_MOST
                                                : INT64_MAX;
    field->read_only = kind == TTI_LOG;
    field->wish_x = -1;
    field->breaks.font = &tti_font_normal;
    field->breaks.is_log = kind == TTI_LOG;
    if (!field->editor.one_line && tti_breaks_set(&field->breaks, &field->editor) != 0) {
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
    tti_breaks_free(&field->breaks);
    tti_reading_stop(field->reading);
    free(field);
}

/* ---- Where the text is ---- */

static int has_buttons(const tti_item *item)
{
    return item->kind == TTI_NUMBER && !item->is_plain;
}

/* The part of a number without the two buttons. */
static tti_rect frame_of(const tti_item *item)
{
    tti_rect rect = item->rect;

    if (has_buttons(item))
        rect.width -= 2 * (TTI_SMALL_BUTTON + TTI_SMALL_GAP);
    return tti_rect_sane(rect);
}

static tti_rect small_button(const tti_item *item, int is_plus)
{
    int from_right = is_plus ? TTI_SMALL_BUTTON : 2 * TTI_SMALL_BUTTON + TTI_SMALL_GAP;

    return (tti_rect){item->rect.x + item->rect.width - from_right, item->rect.y,
                      TTI_SMALL_BUTTON, TTI_SMALL_BUTTON};
}

/* Whoever types over a number may write the unit, too. */
static int read_typed(const tti_item *item, int *value)
{
    enum { LONGEST = 100 };
    const char *text = tti_editor_text(&item->field->editor);
    size_t length = strlen(text);
    size_t unit = strlen(item->text);
    char number[LONGEST];

    while (length > 0 && text[length - 1] == ' ')
        length--;
    if (unit == 0 || length < unit || length - unit >= LONGEST ||
        memcmp(text + length - unit, item->text, unit) != 0)
        return tti_number_read(text, item->field->places, value);
    memcpy(number, text, length - unit);
    number[length - unit] = '\0';
    return tti_number_read(number, item->field->places, value);
}

static int is_wrong(const tti_item *item)
{
    int value;

    if (item->kind == TTI_NUMBER)
        return item->field->is_changed &&
               !(read_typed(item, &value) && value >= item->least && value <= item->most);
    return item->field->wrong;
}

/* Dots instead of letters? */
static int hides(const tti_field *field) { return field->editor.secret && !field->revealed; }

static int width_until(const tti_field *field, int64_t at)
{
    return tti_edited_width(&tti_font_normal, tti_editor_text(&field->editor), (int)at,
                            hides(field));
}

/* What stands at the end of its frame. */
static int marks_of(const tti_item *item)
{
    return (is_wrong(item) ? TTI_WRONG : 0) |
           (item->field->editor.secret ? TTI_WITH_EYE : 0) |
           (item->field->revealed ? TTI_REVEALED : 0);
}

/* What the unit of a number takes at the end, with the space before it. */
static int unit_width(const tti_item *item)
{
    if (item->kind != TTI_NUMBER || item->text[0] == '\0')
        return 0;
    return tti_text_width(&tti_font_normal, item->text) + tti_font_normal.width / 2;
}

/* The room for the text itself. */
static tti_rect room_of(const tti_item *item, int cut, int state)
{
    tti_rect room = tti_field_room(frame_of(item), cut, state);

    room.width -= unit_width(item);
    return tti_rect_sane(room);
}

/* Where the text of one line begins, and at which ends it is cut. */
static int start_of(const tti_item *item, int *cut)
{
    tti_rect room = room_of(item, 0, marks_of(item));
    int width = width_until(item->field, item->field->editor.text.length);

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
    int room = room_of(item, 0, marks_of(item)).width;
    int hidden = width_until(field, field->editor.text.length) - room;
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

static void show_cursor(int index)
{
    tti_input_changed(index);
    if (has_lines(&tti_items[index]))
        tti_area_show_cursor(index);
    else
        show_in_line(index);
}

void tti_field_fit(int index)
{
    if (has_lines(&tti_items[index]))
        tti_area_fit(index);
    else
        show_in_line(index);
}

static int64_t place_at(int index, int x, int y)
{
    const tti_item *item = &tti_items[index];
    const tti_field *field = item->field;
    int cut;

    if (has_lines(item))
        return tti_area_place_at(index, x, y);
    return tti_edited_place(&tti_font_normal, tti_editor_text(&field->editor),
                            (int)field->editor.text.length, hides(field), x - start_of(item, &cut));
}

/* ---- Drawing ---- */

static void draw_line(tti_picture *picture, const tti_item *item, int state)
{
    const tti_field *field = item->field;
    const tti_editor *editor = &field->editor;
    tti_rect room;
    int cut;
    int start = start_of(item, &cut);
    tti_edited line = {&tti_font_normal, tti_editor_text(editor), (int)editor->text.length,
                       0, 0, -1, hides(field)};

    tti_paint_field(picture, frame_of(item), cut, state);
    room = room_of(item, cut, state);
    if (unit_width(item) > 0) {
        tti_rect unit = tti_field_room(frame_of(item), cut, state);
        tti_paint_text(picture, unit, &tti_font_normal, item->text, TTI_AT_RIGHT, TTI_INK);
    } else if (line.length == 0 && item->text[0] != '\0') { /* the hint */
        tti_paint_text(picture, room, &tti_font_normal, item->text, TTI_AT_LEFT, TTI_INK);
        start = room.x;
    }
    if (state & TTI_FOCUSED) {
        line.from = (int)tti_editor_from(editor);
        line.to = (int)tti_editor_to(editor);
        if (tti_windows[item->window].has_keyboard)
            line.cursor = (int)editor->cursor;
    }
    room.width += TTI_CARET; /* for the cursor after the last letter */
    tti_paint_edited(picture, room, start, &line);
}

void tti_field_draw(tti_picture *picture, int index, int state)
{
    const tti_item *item = &tti_items[index];
    int held = tti_input_scroll_part(index);

    state |= marks_of(item);
    if (item->field->read_only)
        state |= TTI_READ_ONLY;
    if (has_lines(item)) {
        tti_area_draw(picture, item, state);
        return;
    }
    draw_line(picture, item, state);
    if (has_buttons(item)) {
        int is_off = state & TTI_READ_ONLY ? TTI_DISABLED : state & TTI_DISABLED;
        tti_paint_small_button(picture, small_button(item, 0), "-",
                               is_off | (held == TTI_BELOW ? TTI_PRESSED : 0));
        tti_paint_small_button(picture, small_button(item, 1), "+",
                               is_off | (held == TTI_ABOVE ? TTI_PRESSED : 0));
    }
}

/* ---- Changes ---- */

void tti_field_changed(int index)
{
    if (has_lines(&tti_items[index]))
        tti_area_changed(index);
    show_cursor(index);
}

static void take_number(int index);

static void user_changed(int index)
{
    tti_field_changed(index);
    if (tti_items[index].kind != TTI_NUMBER) {
        tti_input_tell_change(index);
        return;
    }
    tti_items[index].field->is_changed = 1; /* it counts when it is complete */
    if (!tti_input_has_focus(index)) /* tt_edit(): nobody will leave it, or press Enter */
        take_number(index);
}

int tti_field_is_fixed(int index)
{
    return tti_items[index].field->read_only || tti_items[index].field->reading != NULL;
}

static int set_text(int index, const char *text)
{
    tti_field *field = tti_items[index].field;
    size_t length = strlen(text);
    char *copy;
    int error;

    if (tti_items[index].kind == TTI_AREA) { /* it keeps every byte */
        error = tti_editor_set(&field->editor, text, (int64_t)length);
    } else {
        copy = tti_text_copy(text);
        if (copy == NULL)
            return TT_ERROR_MEMORY;
        error = tti_editor_set(&field->editor, copy,
                               tti_editor_clean(&field->editor, copy, (int)length));
        tti_editor_wipe(copy, (int)length);
        free(copy);
    }
    if (error != 0)
        return error;
    if (has_lines(&tti_items[index])) {
        tti_editor_move(&field->editor, 0, 0);
        error = tti_area_set(index);
        if (error != 0) { /* there is always room for an empty one */
            tti_editor_set(&field->editor, "", 0);
            tti_area_set(index);
        }
        if (tti_items[index].kind == TTI_AREA)
            tti_input_scroll_to(index, 0);
    }
    show_cursor(index);
    return error;
}

static void reveal(int index, int on)
{
    if (tti_items[index].field->revealed == on)
        return;
    tti_items[index].field->revealed = on;
    show_cursor(index);
}

/* What a file still brings is not wanted any more, and neither is the news that all of it is
 * there: the program might save what is in the area then. */
static void stop_reading(int index)
{
    tti_reading_stop(tti_items[index].field->reading);
    tti_items[index].field->reading = NULL;
    tti_event_forget(TT_EVENT_LOADED, tti_item_handle(index));
}

int tti_field_empty(int index)
{
    stop_reading(index);
    return set_text(index, "");
}

int tti_field_set(int index, const char *text)
{
    tti_field *field = tti_items[index].field;

    reveal(index, 0); /* another password may follow, and other people see the screen */
    stop_reading(index);
    /* What is there already keeps its cursor. */
    if (tti_pieces_equal(&field->editor.text, text, (int64_t)strlen(text))) {
        if (tti_items[index].kind == TTI_AREA) { /* it can be another file nevertheless */
            tti_editor_begin(&field->editor);
            tti_area_choose_break(index);
        }
        return 0;
    }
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
static int drop_old_lines(int index, int lines, int bytes)
{
    tti_field *field = tti_items[index].field;
    const tti_pieces *text = &field->editor.text;
    int64_t at = 0;
    int kept = field->kept;
    int error;

    while (kept > 0 && (kept + lines > field->lines_most ||
                        text->length - at + bytes > field->editor.most)) {
        int64_t feed = tti_pieces_find(text, at, text->length, '\n');
        at = feed < 0 ? text->length : feed + 1;
        kept--;
    }
    if (at == 0)
        return 0;
    error = tti_area_drop(index, at);
    if (error == 0)
        field->kept = kept;
    return error;
}

int tti_field_log(int index, const char *text)
{
    tti_item *item = &tti_items[index];
    tti_field *field = item->field;
    int is_at_end = tti_area_is_log_at_end(item);
    tti_pieces fresh = {0};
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
    error = tti_area_reserve(index, length);
    if (error == 0)
        error = drop_old_lines(index, lines, length - from);
    is_first = field->kept == 0; /* it needs no line feed before it */
    from += is_first;
    /* Lines are written one behind the other, as long as there is room in the block. */
    fresh.spare = field->editor.text.spare;
    if (error == 0)
        error = tti_pieces_append(&fresh, copy + from, length - from);
    field->editor.text.spare = fresh.spare;
    fresh.spare = NULL;
    if (error == 0)
        error = tti_editor_append(&field->editor, &fresh);
    tti_pieces_free(&fresh);
    free(copy);
    tti_input_changed(index); /* old lines may be gone, whatever happened then */
    if (error != 0)
        return error;
    field->kept += lines;
    tti_area_changed(index);
    tti_input_scroll_to(index, is_at_end ? item->content - item->seen : item->offset);
    return 0;
}

void tti_field_clear_log(int index)
{
    if (set_text(index, "") == 0)
        tti_items[index].field->kept = 0;
    tti_items[index].offset = 0;
}

int64_t tti_field_paste_most(int index)
{
    /* Some of it is left out in a field, such as line breaks. */
    enum { TIMES = 4 };
    int64_t most = tti_items[index].field->editor.most;

    return most > INT64_MAX / TIMES ? most : TIMES * most;
}

/* 1 if it has changed the text, 0 if there was nothing to paste, or an error. */
static int paste_in_line(int index, const tti_pieces *text)
{
    tti_editor *editor = &tti_items[index].field->editor;
    int64_t room = editor->most - editor->text.length + tti_editor_to(editor) -
                   tti_editor_from(editor);
    int64_t size = text->length;
    char *copy;
    int length;
    int before = editor->changes;

    if (size > tti_field_paste_most(index))
        return TT_ERROR_FULL;
    copy = malloc((size_t)size + 1);
    if (copy == NULL)
        return TT_ERROR_MEMORY;
    length = (int)tti_pieces_copy(text, 0, copy, size);
    length = tti_editor_clean(editor, copy, length);
    if (length > 0 && length <= room)
        tti_editor_paste(editor, copy, length);
    tti_editor_wipe(copy, (int)size); /* it may be a password */
    free(copy);
    return length > room ? TT_ERROR_FULL : editor->changes != before;
}

static int paste_in_area(int index, tti_pieces *text)
{
    tti_editor *editor = &tti_items[index].field->editor;
    int error = text->length == 0 ? 0 : tti_editor_adapt(editor, text);

    if (error == 0)
        error = tti_area_reserve(index, text->length);
    if (error == 0 && text->length > 0)
        error = tti_editor_insert(editor, text);
    return error == 0 ? text->length > 0 : error;
}

/* A part of it would be worse than nothing: nobody might see that the rest is missing. */
void tti_field_paste_failed(int index, int error)
{
    tti_say(tti_items[index].window,
            error == TT_ERROR_FULL
                ? "This text is too long to be pasted here. Nothing has been changed."
                : "There is not enough memory to paste this text. Nothing has been changed.");
}

void tti_field_paste(int index, tti_pieces *text)
{
    int result;

    if (tti_field_is_fixed(index) || tti_items[index].disabled)
        return;
    result = has_lines(&tti_items[index]) ? paste_in_area(index, text)
                                          : paste_in_line(index, text);
    if (result > 0)
        user_changed(index);
    if (result < 0)
        tti_field_paste_failed(index, result);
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
        read_typed(item, &value);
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
        tti_editor_move(editor, editor->text.length, 1);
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

    if (!has_buttons(item))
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
    int64_t from = tti_editor_from(editor);
    int64_t to = tti_editor_to(editor);

    if (from < to && !editor->secret)
        tti_clipboard_offer(TTI_SELECTED, &editor->text, from, to);
}

static void move(int index, int64_t to, int select)
{
    tti_items[index].field->wish_x = -1;
    tti_editor_move(&tti_items[index].field->editor, to, select);
    show_cursor(index);
}

void tti_field_press(int index, int x, int y, int clicks)
{
    tti_editor *editor = &tti_items[index].field->editor;
    int64_t place = place_at(index, x, y);

    tti_clipboard_forget_question();
    move(index, place, 0);
    if (clicks == 2 && !editor->secret) {
        tti_editor_select_word(editor, place);
    } else if (clicks == 3 || clicks == 2) {
        tti_editor_move(editor, 0, 0);
        tti_editor_move(editor, editor->text.length, 1);
    }
    tti_input_changed(index);
}

void tti_field_point(int index, int x, int y)
{
    const tti_editor *editor = &tti_items[index].field->editor;
    int64_t place = place_at(index, x, y);

    if (place < tti_editor_from(editor) || place > tti_editor_to(editor) ||
        editor->cursor == editor->mark)
        move(index, place, 0);
}

tti_rect tti_field_cursor(int index)
{
    const tti_item *item = &tti_items[index];
    tti_rect rect = item->rect;
    int cut;

    if (has_lines(item))
        return tti_area_cursor(index);
    rect.x = start_of(item, &cut) + width_until(item->field, item->field->editor.cursor);
    rect.width = 1;
    return rect;
}

void tti_field_drag(int index, int x, int y)
{
    int64_t place = place_at(index, x, y);

    if (place != tti_items[index].field->editor.cursor)
        move(index, place, 1);
}

void tti_field_release(int index) { offer_selected(index); }

void tti_field_middle(int index, int x, int y)
{
    if (tti_field_is_fixed(index))
        return;
    move(index, place_at(index, x, y), 0);
    tti_clipboard_ask(TTI_SELECTED, index);
}

/* ---- Keyboard ---- */

/* Where a key moves the cursor, or -1 if it does not. */
static int64_t target_of(int index, int key, int with_ctrl)
{
    const tti_item *item = &tti_items[index];
    const tti_editor *editor = &item->field->editor;
    int by_row = has_lines(item) && !with_ctrl;
    int by_word = with_ctrl && !editor->secret; /* and tells nobody where words end */
    int page;

    switch (key) {
    case TT_KEY_LEFT:
        return by_word ? tti_editor_word_before(editor, editor->cursor)
                       : tti_editor_before(editor, editor->cursor);
    case TT_KEY_RIGHT:
        return by_word ? tti_editor_word_after(editor, editor->cursor)
                       : tti_editor_after(editor, editor->cursor);
    case TT_KEY_HOME: return by_row ? tti_area_row_start(index) : 0;
    case TT_KEY_END: return by_row ? tti_area_row_end(index) : editor->text.length;
    default: break;
    }
    if (!by_row)
        return -1;
    page = tti_area_page(item) > 2 ? tti_area_page(item) - 1 : 1;
    switch (key) {
    case TT_KEY_UP: return tti_area_rows_away(index, -1);
    case TT_KEY_DOWN: return tti_area_rows_away(index, 1);
    case TT_KEY_PAGE_UP: return tti_area_rows_away(index, -page);
    case TT_KEY_PAGE_DOWN: return tti_area_rows_away(index, page);
    default: return -1;
    }
}

static int moving_key(int index, int key, int modifiers)
{
    tti_editor *editor = &tti_items[index].field->editor;
    int select = (modifiers & TT_SHIFT) != 0;
    int64_t target = target_of(index, key, (modifiers & TT_CTRL) != 0);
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

int tti_field_has_room(int index, int64_t added)
{
    return !has_lines(&tti_items[index]) || tti_area_reserve(index, added) == 0;
}

static void take_back(int index, int again)
{
    tti_editor *editor = &tti_items[index].field->editor;
    const tti_changes *list = again ? &editor->undone : &editor->done;

    if (list->count == 0 ||
        !tti_field_has_room(index, list->changes[list->count - 1].removed.length))
        return;
    if (again)
        tti_editor_redo(editor);
    else
        tti_editor_undo(editor);
}

static void removing_key(int index, int key, int with_ctrl)
{
    tti_editor *editor = &tti_items[index].field->editor;
    int before = editor->changes;
    int direction = key == TT_KEY_BACKSPACE ? TT_KEY_LEFT : TT_KEY_RIGHT;

    if (tti_field_has_room(index, 0))
        tti_editor_remove(editor, target_of(index, direction, with_ctrl));
    if (editor->changes != before)
        user_changed(index);
}

int tti_field_possible(int index)
{
    const tti_field *field = tti_items[index].field;
    const tti_editor *editor = &field->editor;
    int is_selected = editor->cursor != editor->mark;
    int possible = editor->text.length > 0 ? TT_EDIT_SELECT_ALL : 0;

    if (is_selected && !editor->secret)
        possible |= TT_EDIT_COPY;
    if (tti_field_is_fixed(index) || tti_items[index].disabled)
        return possible;
    if (is_selected)
        possible |= TT_EDIT_DELETE | (editor->secret ? 0 : TT_EDIT_CUT);
    return possible | TT_EDIT_PASTE | (editor->done.count > 0 ? TT_EDIT_UNDO : 0) |
           (editor->undone.count > 0 ? TT_EDIT_REDO : 0);
}

void tti_field_edit(int index, int command)
{
    tti_editor *editor = &tti_items[index].field->editor;
    int before = editor->changes;
    int64_t from = tti_editor_from(editor);

    if (!(tti_field_possible(index) & command))
        return;
    if (command == TT_EDIT_CUT || command == TT_EDIT_COPY)
        tti_clipboard_offer(TTI_CLIPBOARD, &editor->text, from, tti_editor_to(editor));
    switch (command) {
    case TT_EDIT_UNDO:
    case TT_EDIT_REDO: take_back(index, command == TT_EDIT_REDO); break;
    case TT_EDIT_CUT:
    case TT_EDIT_DELETE:
        if (tti_field_has_room(index, 0))
            tti_editor_remove(editor, from);
        break;
    case TT_EDIT_PASTE: /* comes to tti_field_paste(), at once or later */
        tti_clipboard_ask(TTI_CLIPBOARD, index);
        return;
    case TT_EDIT_SELECT_ALL:
        tti_editor_move(editor, 0, 0);
        tti_editor_move(editor, editor->text.length, 1);
        offer_selected(index);
        tti_input_changed(index);
        break;
    default: break;
    }
    if (editor->changes != before)
        user_changed(index);
}

/* Ctrl with a letter. 1 if it was one of ours. */
static int command_key(int index, int key, int with_shift)
{
    const tti_field *field = tti_items[index].field;
    int command;

    switch (key) {
    case 'a': command = TT_EDIT_SELECT_ALL; break;
    case 'c': command = TT_EDIT_COPY; break;
    case 'x': command = TT_EDIT_CUT; break;
    case 'v': command = TT_EDIT_PASTE; break;
    case 'y': command = TT_EDIT_REDO; break;
    case 'z': command = with_shift ? TT_EDIT_REDO : TT_EDIT_UNDO; break;
    case 'e': /* the eye */
        if (!field->editor.secret)
            return 0;
        reveal(index, !field->revealed);
        return 1;
    default: return 0;
    }
    /* What cannot be changed can still be copied. */
    if (command == TT_EDIT_CUT && tti_field_is_fixed(index))
        command = TT_EDIT_COPY;
    tti_field_edit(index, command);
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
    if (tti_field_has_room(index, length))
        tti_editor_type(editor, copy, strcmp(text, "\r\n") == 0
                                          ? length
                                          : tti_editor_clean(editor, copy, length));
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
        if (!tti_field_is_fixed(index))
            removing_key(index, key, with_ctrl);
        return 1;
    }
    if (key == TT_KEY_ENTER && item->kind == TTI_AREA && !with_ctrl)
        text = tti_editor_break(&item->field->editor);
    else if (with_ctrl || (unsigned char)text[0] < ' ' || text[0] == 0x7F)
        return 0;
    /* The keys of buttons still work there. In a log it may be one that stops something. */
    if (tti_field_is_fixed(index))
        return item->kind != TTI_LOG && key != ' ' && key != TT_KEY_ENTER;
    type(index, text);
    return 1;
}
