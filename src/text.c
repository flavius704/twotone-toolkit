/* What a program can do with a text area, beside filling it. */
#include "area.h"
#include "clipboard.h"
#include "editor.h"
#include "event.h"
#include "input.h"
#include "toolkit.h"
#include "twotone.h"

#include <string.h>

static int find_area(int handle) { return tti_find_kind(handle, TTI_AREA); }

int tt_text_state(int handle, tt_text_info *info)
{
    int item = find_area(handle);
    const tti_field *field;
    const tti_editor *editor;
    const tti_breaks *breaks;
    int64_t start;
    int64_t returns;

    if (item < 0)
        return item;
    if (info == NULL)
        return TT_ERROR_VALUE;
    field = tti_items[item].field;
    editor = &field->editor;
    breaks = &field->breaks;
    memset(info, 0, sizeof *info);
    info->length = editor->text.length;
    info->cursor = editor->cursor;
    info->from = tti_editor_from(editor);
    info->to = tti_editor_to(editor);
    info->line = tti_breaks_line_at(breaks, editor, editor->cursor, &start) + 1;
    info->column = tti_breaks_letters(breaks, editor, start, editor->cursor);
    info->column += info->column >= 0;
    info->lines = tti_breaks_lines(breaks);
    info->invalid = tti_breaks_invalid(breaks);
    returns = tti_breaks_returns(breaks);
    info->possible = tti_field_possible(item);
    info->changed = tti_editor_is_changed(editor);
    info->line_ending = editor->with_return ? TT_LINES_CRLF : TT_LINES_LF;
    info->mixed = returns > 0 && returns < info->lines - 1;
    info->loading = field->reading != NULL;
    return 0;
}

int tt_text_part(int handle, int64_t from, void *buffer, int size)
{
    int item = find_area(handle);
    const tti_pieces *text;

    if (item < 0)
        return item;
    text = &tti_items[item].field->editor.text;
    if (from < 0 || from > text->length || size < 0 || (buffer == NULL && size > 0))
        return TT_ERROR_VALUE;
    return (int)tti_pieces_copy(text, from, buffer, size);
}

static void select_part(int item, int64_t from, int64_t to)
{
    tti_field *field = tti_items[item].field;

    tti_editor_move(&field->editor, from, 0);
    tti_editor_move(&field->editor, to, 1);
    field->wish_x = -1;
    tti_area_scroll_to_cursor(item);
    tti_input_changed(item);
}

int tt_select(int handle, int64_t from, int64_t to)
{
    int item = find_area(handle);
    int64_t length;

    if (item < 0)
        return item;
    length = tti_items[item].field->editor.text.length;
    if (from < 0 || from > length || to < 0 || to > length)
        return TT_ERROR_VALUE;
    select_part(item, from, to);
    return 0;
}

int tt_go_to_line(int handle, int64_t line)
{
    int item = find_area(handle);
    const tti_field *field;
    int64_t at;

    if (item < 0)
        return item;
    if (line < 1)
        return TT_ERROR_VALUE;
    field = tti_items[item].field;
    at = tti_breaks_line_start(&field->breaks, &field->editor, line - 1);
    select_part(item, at, at);
    return 0;
}

/* Are they in their order, and all of them in the text? Tells how much text is between the
 * first and the last one. */
static int are_ranges(const tt_range *ranges, int count, int64_t length)
{
    int64_t end = 0;

    for (int i = 0; i < count; i++) {
        if (ranges[i].from < end || ranges[i].to < ranges[i].from || ranges[i].to > length)
            return 0;
        end = ranges[i].to;
    }
    return 1;
}

int tt_replace(int handle, const tt_range *ranges, int count, const char *text)
{
    int item = find_area(handle);
    tti_pieces fresh = {0};
    tti_editor *editor;
    int64_t span;
    int before;
    int error;

    if (item < 0)
        return item;
    editor = &tti_items[item].field->editor;
    if (text == NULL || count < 0 || (ranges == NULL && count > 0) ||
        tti_area_is_reading(item) || !are_ranges(ranges, count, editor->text.length))
        return TT_ERROR_VALUE;
    if (count == 0)
        return 0;
    before = editor->changes;
    error = tti_pieces_append(&fresh, text, (int64_t)strlen(text));
    if (error == 0)
        error = tti_editor_adapt(editor, &fresh);
    span = ranges[count - 1].to - ranges[0].from;
    if (error == 0 && fresh.length > (INT64_MAX - span) / count)
        error = TT_ERROR_MEMORY;
    if (error == 0 && !tti_field_has_room(item, span + count * fresh.length))
        error = TT_ERROR_MEMORY;
    if (error == 0)
        error = tti_editor_replace(editor, ranges, count, &fresh);
    tti_pieces_free(&fresh);
    /* An empty text in place of nothing is no change, and the last one must not count again. */
    if (error == 0 && editor->changes != before) {
        tti_field_changed(item);
        tti_input_changed(item);
    }
    return error;
}

int tt_edit(int handle, int command)
{
    int item = tti_find(handle);

    if (item < 0)
        return item;
    if (tti_items[item].field == NULL || tti_items[item].kind == TTI_LOG)
        return TT_ERROR_HANDLE;
    if (command < TT_EDIT_UNDO || command > TT_EDIT_SELECT_ALL || (command & (command - 1)) != 0)
        return TT_ERROR_VALUE;
    tti_field_edit(item, command);
    return 0;
}

int tt_copy_text(const char *text)
{
    tti_pieces content = {0};
    int error;

    if (tti_server == NULL)
        return TT_ERROR_NOT_STARTED;
    if (text == NULL || text[0] == '\0')
        return TT_ERROR_VALUE;
    error = tti_pieces_append(&content, text, (int64_t)strlen(text));
    if (error == 0)
        error = tti_clipboard_give(TTI_CLIPBOARD, &content, 0);
    tti_pieces_free(&content); /* the clipboard has taken it, or it is half done */
    return error;
}

int tt_set_saved(int handle)
{
    int item = find_area(handle);

    if (item < 0)
        return item;
    tti_editor_set_saved(&tti_items[item].field->editor);
    return 0;
}

int tt_set_wrap(int handle, int wrap)
{
    int item = find_area(handle);
    const tti_field *field;

    if (item < 0)
        return item;
    field = tti_items[item].field;
    if (field->breaks.is_unbroken == !wrap)
        return 0;
    tti_area_look(item, field->breaks.font, field->row_height, !wrap);
    return 0;
}

int tt_set_line_ending(int handle, int ending)
{
    int item = find_area(handle);
    tti_editor *editor;
    int before;
    int error;

    if (item < 0)
        return item;
    if ((ending != TT_LINES_LF && ending != TT_LINES_CRLF) || tti_area_is_reading(item))
        return TT_ERROR_VALUE;
    editor = &tti_items[item].field->editor;
    before = editor->changes;
    /* At most one byte more for each line. */
    if (!tti_field_has_room(item, editor->text.length +
                                      tti_breaks_lines(&tti_items[item].field->breaks)))
        return TT_ERROR_MEMORY;
    error = tti_editor_set_breaks(editor, ending == TT_LINES_CRLF);
    if (error == 0 && editor->changes != before) {
        tti_field_changed(item);
        tti_input_changed(item);
    }
    return error;
}

int tt_set_line_height(int handle, int height)
{
    enum { LEAST = 8, MOST = 200 };
    int item = find_area(handle);
    const tti_field *field;

    if (item < 0)
        return item;
    if (height != 0 && (height < LEAST || height > MOST))
        return TT_ERROR_VALUE;
    field = tti_items[item].field;
    tti_area_look(item, field->breaks.font, height, field->breaks.is_unbroken);
    return 0;
}
