#include "editor.h"
#include "font.h"
#include "twotone.h"

#include <stdlib.h>
#include <string.h>

const char *tti_editor_text(const tti_editor *editor)
{
    return editor->bytes == NULL ? "" : editor->bytes;
}

/* ---- Memory ---- */

/* The compiler must not leave this out because nobody reads the bytes again. */
void tti_editor_wipe(char *bytes, int length)
{
    volatile char *at = bytes;

    for (int i = 0; i < length; i++)
        at[i] = 0;
}

/* realloc() could leave a copy of a password behind. */
static int make_room(tti_editor *editor, int length)
{
    char *larger;
    int room;

    if (editor->bytes != NULL && length < editor->room)
        return 0;
    room = length < 32 ? 64 : length + length / 2 + 1;
    larger = malloc((size_t)room);
    if (larger == NULL)
        return TT_ERROR_MEMORY;
    memcpy(larger, tti_editor_text(editor), (size_t)editor->length + 1);
    if (editor->bytes != NULL && editor->secret)
        tti_editor_wipe(editor->bytes, editor->room);
    free(editor->bytes);
    editor->bytes = larger;
    editor->room = room;
    return 0;
}

static void forget_changes(tti_changes *list)
{
    for (int i = 0; i < list->count; i++)
        free(list->changes[i].removed);
    list->count = 0;
}

void tti_editor_free(tti_editor *editor)
{
    if (editor->bytes != NULL && editor->secret)
        tti_editor_wipe(editor->bytes, editor->room);
    free(editor->bytes);
    forget_changes(&editor->done);
    forget_changes(&editor->undone);
    free(editor->done.changes);
    free(editor->undone.changes);
    memset(editor, 0, sizeof *editor);
}

/* ---- Letters ---- */

/* What belongs to the letter before it: accents, joiners, colours of small pictures. */
static int is_mark(int32_t code)
{
    return tti_is_mark(code) || code == 0x200D || (code >= 0xFE00 && code <= 0xFE0F) ||
           (code >= 0x1F3FB && code <= 0x1F3FF);
}

static int32_t code_at(const tti_editor *editor, int at)
{
    const char *text = tti_editor_text(editor) + at;

    return tti_next_character(&text);
}

static int code_after(const tti_editor *editor, int at)
{
    const char *start = tti_editor_text(editor);
    const char *text = start + at;

    tti_next_character(&text);
    return (int)(text - start);
}

static int code_before(const tti_editor *editor, int at)
{
    do
        at--;
    while (at > 0 && (editor->bytes[at] & 0xC0) == 0x80);
    return at;
}

/* U+200D joins the letters at both of its sides. */
static int is_joined(const tti_editor *editor, int at)
{
    return at > 0 && at < editor->length &&
           (is_mark(code_at(editor, at)) || code_at(editor, code_before(editor, at)) == 0x200D);
}

int tti_editor_after(const tti_editor *editor, int at)
{
    if (at >= editor->length)
        return editor->length;
    do
        at = code_after(editor, at);
    while (is_joined(editor, at));
    return at;
}

int tti_editor_before(const tti_editor *editor, int at)
{
    if (at <= 0)
        return 0;
    do
        at = code_before(editor, at);
    while (is_joined(editor, at));
    return at;
}

/* The nearest place that is not inside of a letter. */
static int whole(const tti_editor *editor, int at)
{
    if (at <= 0)
        return 0;
    if (at >= editor->length)
        return editor->length;
    while (at > 0 && ((editor->bytes[at] & 0xC0) == 0x80 || is_joined(editor, at)))
        at--;
    return at;
}

/* ---- Words ---- */

enum { SPACE, SIGN, WORD };

static int class_of(int32_t code)
{
    if (code <= ' ' || code == 0xA0)
        return SPACE;
    if (code < 0x80 && code != '_' && !(code >= '0' && code <= '9') &&
        !((code | 32) >= 'a' && (code | 32) <= 'z'))
        return SIGN;
    return WORD;
}

static int class_at(const tti_editor *editor, int at) { return class_of(code_at(editor, at)); }

int tti_editor_word_after(const tti_editor *editor, int at)
{
    int first;

    if (at >= editor->length)
        return editor->length;
    first = class_at(editor, at);
    while (at < editor->length && class_at(editor, at) == first)
        at = tti_editor_after(editor, at);
    while (at < editor->length && class_at(editor, at) == SPACE)
        at = tti_editor_after(editor, at);
    return at;
}

int tti_editor_word_before(const tti_editor *editor, int at)
{
    int last;

    while (at > 0 && class_at(editor, tti_editor_before(editor, at)) == SPACE)
        at = tti_editor_before(editor, at);
    if (at == 0)
        return 0;
    last = class_at(editor, tti_editor_before(editor, at));
    while (at > 0 && class_at(editor, tti_editor_before(editor, at)) == last)
        at = tti_editor_before(editor, at);
    return at;
}

void tti_editor_select_word(tti_editor *editor, int at)
{
    int from = at = whole(editor, at);
    int class;

    if (at == editor->length && at > 0)
        from = at = tti_editor_before(editor, at);
    class = class_at(editor, at);
    while (from > 0 && class_at(editor, tti_editor_before(editor, from)) == class &&
           editor->bytes[tti_editor_before(editor, from)] != '\n')
        from = tti_editor_before(editor, from);
    while (at < editor->length && class_at(editor, at) == class && editor->bytes[at] != '\n')
        at = tti_editor_after(editor, at);
    editor->mark = from;
    editor->cursor = at;
    editor->is_typing = 0;
}

/* ---- Foreign bytes ---- */

int tti_editor_clean(const tti_editor *editor, char *bytes, int length)
{
    int used = 0;

    for (int at = 0; at < length;) {
        char letter[5] = {0};
        const char *next = letter;
        int32_t code;
        int size;
        /* Not further than what is there: the last letter may be cut. */
        memcpy(letter, bytes + at, length - at < 4 ? (size_t)(length - at) : 4);
        if (letter[0] == '\r')
            letter[0] = '\n';
        if (letter[0] == '\0') {
            at++;
            continue;
        }
        code = tti_next_character(&next);
        size = (int)(next - letter);
        if (bytes[at] == '\r' && at + 1 < length && bytes[at + 1] == '\n')
            at++;
        at += size;
        if (code == '\n' || code == '\t') {
            bytes[used++] = editor->one_line ? ' ' : (char)code;
        } else if (code < 0) {
            bytes[used++] = '?';
        } else if (code >= 32 && !(code >= 127 && code < 0xA0) && code != 0xFEFF) {
            memmove(bytes + used, letter, (size_t)size);
            used += size;
        }
    }
    return used;
}

/* ---- Changes ---- */

/* Where a text has to be cut so that at most this many bytes stay. */
static int cut(const char *bytes, int length, int most)
{
    if (length <= most)
        return length;
    while (most > 0 && (bytes[most] & 0xC0) == 0x80)
        most--;
    return most;
}

/* Puts these bytes where `length` others were. There must be room. */
static void put(tti_editor *editor, int at, int length, const char *bytes, int added)
{
    memmove(editor->bytes + at + added, editor->bytes + at + length,
            (size_t)(editor->length - at - length) + 1);
    if (added > 0)
        memcpy(editor->bytes + at, bytes, (size_t)added);
    if (editor->secret && added < length) /* what was moved is still there, too */
        tti_editor_wipe(editor->bytes + editor->length + added - length + 1, length - added);
    editor->length += added - length;
    editor->changes++;
    editor->changed_at = at;
    editor->changed_to = at + added;
    editor->changed_by = added - length;
}

/* Notes what will be lost. If there is no memory for it, the change cannot be undone,
 * and neither can those before it. */
static void note(tti_changes *list, const tti_editor *editor, int at, int length, int added)
{
    tti_change change = {at, added, NULL, length};

    if (list->changes == NULL)
        list->changes = malloc(TTI_CHANGES_MOST * sizeof *list->changes);
    if (length > 0)
        change.removed = malloc((size_t)length);
    if (list->changes == NULL || (length > 0 && change.removed == NULL)) {
        free(change.removed);
        forget_changes(list);
        return;
    }
    if (length > 0)
        memcpy(change.removed, editor->bytes + at, (size_t)length);
    if (list->count == TTI_CHANGES_MOST) {
        free(list->changes[0].removed);
        list->count--;
        memmove(list->changes, list->changes + 1, (size_t)list->count * sizeof change);
    }
    list->changes[list->count++] = change;
}

/* All changes of the user come through here. */
static int change(tti_editor *editor, int from, int to, const char *bytes, int length)
{
    int error;

    length = cut(bytes, length, editor->most - (editor->length - (to - from)));
    if (length <= 0 && from == to)
        return 0;
    error = make_room(editor, editor->length - (to - from) + length);
    if (error != 0)
        return error;
    if (!editor->secret) {
        tti_changes *done = &editor->done;
        if (editor->is_typing && from == to && done->count > 0 &&
            done->changes[done->count - 1].at + done->changes[done->count - 1].added == from)
            done->changes[done->count - 1].added += length;
        else
            note(done, editor, from, to - from, length);
        forget_changes(&editor->undone);
    }
    put(editor, from, to - from, bytes, length);
    editor->cursor = editor->mark = whole(editor, from + length);
    editor->is_typing = 0;
    return 0;
}

int tti_editor_set(tti_editor *editor, const char *bytes, int length)
{
    int error;

    length = cut(bytes, length, editor->most);
    error = make_room(editor, length);
    if (error != 0)
        return error;
    if (editor->secret)
        tti_editor_wipe(editor->bytes, editor->room);
    memcpy(editor->bytes, bytes, (size_t)length);
    editor->bytes[length] = '\0';
    editor->length = editor->cursor = editor->mark = length;
    editor->is_typing = 0;
    forget_changes(&editor->done);
    forget_changes(&editor->undone);
    return 0;
}

int tti_editor_append(tti_editor *editor, const char *bytes, int length)
{
    int was_at_end = editor->cursor == editor->length && editor->mark == editor->length;
    int error = make_room(editor, editor->length + length);

    if (error != 0)
        return error;
    put(editor, editor->length, 0, bytes, length);
    if (was_at_end)
        editor->cursor = editor->mark = editor->length;
    return 0;
}

void tti_editor_drop(tti_editor *editor, int length)
{
    put(editor, 0, length, "", 0);
    editor->cursor = editor->cursor > length ? editor->cursor - length : 0;
    editor->mark = editor->mark > length ? editor->mark - length : 0;
}

int tti_editor_type(tti_editor *editor, const char *bytes, int length)
{
    int error = tti_editor_paste(editor, bytes, length);

    /* A space ends a word, and with it what one undo takes back. */
    editor->is_typing = error == 0 && length > 0 && bytes[length - 1] != ' ' &&
                        bytes[length - 1] != '\n';
    return error;
}

int tti_editor_paste(tti_editor *editor, const char *bytes, int length)
{
    return change(editor, tti_editor_from(editor), tti_editor_to(editor), bytes, length);
}

int tti_editor_remove(tti_editor *editor, int to)
{
    int from = editor->cursor;

    if (editor->cursor != editor->mark) {
        from = tti_editor_from(editor);
        to = tti_editor_to(editor);
    }
    return change(editor, from < to ? from : to, from < to ? to : from, "", 0);
}

/* Takes the last change of one list back, and notes in the other how to do it again. */
static int take_back(tti_editor *editor, tti_changes *from, tti_changes *to)
{
    tti_change last;
    int error;

    if (from->count == 0)
        return 0;
    last = from->changes[from->count - 1];
    error = make_room(editor, editor->length - last.added + last.length);
    if (error != 0)
        return error;
    from->count--;
    note(to, editor, last.at, last.added, last.length);
    put(editor, last.at, last.added, last.removed, last.length);
    free(last.removed);
    editor->cursor = editor->mark = whole(editor, last.at + last.length);
    editor->is_typing = 0;
    return 0;
}

int tti_editor_undo(tti_editor *editor)
{
    return take_back(editor, &editor->done, &editor->undone);
}

int tti_editor_redo(tti_editor *editor)
{
    return take_back(editor, &editor->undone, &editor->done);
}

/* ---- Cursor and selection ---- */

int tti_editor_from(const tti_editor *editor)
{
    return editor->cursor < editor->mark ? editor->cursor : editor->mark;
}

int tti_editor_to(const tti_editor *editor)
{
    return editor->cursor < editor->mark ? editor->mark : editor->cursor;
}

void tti_editor_move(tti_editor *editor, int to, int select)
{
    editor->cursor = whole(editor, to);
    if (!select)
        editor->mark = editor->cursor;
    editor->is_typing = 0;
}
