#include "editor.h"
#include "font.h"
#include "twotone.h"

#include <stdlib.h>
#include <string.h>

/* A password is one block, with a zero at the end: no copy of it lies anywhere. */
const char *tti_editor_text(const tti_editor *editor)
{
    if (editor->secret)
        return editor->text.count == 0 ? "" : editor->text.pieces[0].bytes;
    return tti_pieces_string(&editor->text, 0, (int)editor->text.length);
}

/* ---- Memory ---- */

/* The compiler must not leave this out because nobody reads the bytes again. */
void tti_editor_wipe(char *bytes, int length)
{
    volatile char *at = bytes;

    for (int i = 0; i < length; i++)
        at[i] = 0;
}

static void forget_changes(tti_changes *list)
{
    for (int i = 0; i < list->count; i++)
        tti_pieces_free(&list->changes[i].removed);
    list->count = 0;
}

void tti_editor_free(tti_editor *editor)
{
    if (editor->secret)
        tti_pieces_forget(&editor->text);
    tti_pieces_free(&editor->text);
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

/* A letter with more parts than this is none: somebody wants us to be slow. */
enum { LETTER_MOST = 64 };

/* The character at this place, or -1 for a byte that is none, and where the next one is. */
static int32_t read_code(const tti_editor *editor, int64_t at, int64_t *next)
{
    char bytes[4];
    const char *text = bytes;
    int64_t count = tti_pieces_copy(&editor->text, at, bytes, sizeof bytes);
    int32_t code = tti_next_within(&text, bytes + count);

    *next = at + (text - bytes);
    return code;
}

static int32_t code_at(const tti_editor *editor, int64_t at)
{
    int64_t next;

    return read_code(editor, at, &next);
}

static int64_t code_after(const tti_editor *editor, int64_t at)
{
    int64_t next;

    read_code(editor, at, &next);
    return next;
}

/* The longest character that ends here. The text can have bytes that are none: each of them
 * stands alone. */
static int64_t code_before(const tti_editor *editor, int64_t at)
{
    for (int64_t start = at > 4 ? at - 4 : 0; start < at - 1; start++)
        if (code_after(editor, start) == at)
            return start;
    return at - 1;
}

/* U+200D joins the letters at both of its sides. A line break can have two bytes. */
static int is_joined(const tti_editor *editor, int64_t at)
{
    int32_t code;
    int32_t before;

    if (at <= 0 || at >= editor->text.length)
        return 0;
    code = code_at(editor, at);
    before = code_at(editor, code_before(editor, at));
    return is_mark(code) || before == 0x200D || (code == '\n' && before == '\r');
}

int64_t tti_editor_after(const tti_editor *editor, int64_t at)
{
    if (at >= editor->text.length)
        return editor->text.length;
    at = code_after(editor, at);
    for (int i = 0; i < LETTER_MOST && is_joined(editor, at); i++)
        at = code_after(editor, at);
    return at;
}

int64_t tti_editor_before(const tti_editor *editor, int64_t at)
{
    if (at <= 0)
        return 0;
    at = code_before(editor, at);
    for (int i = 0; i < LETTER_MOST && is_joined(editor, at); i++)
        at = code_before(editor, at);
    return at;
}

int64_t tti_editor_whole(const tti_editor *editor, int64_t at)
{
    if (at <= 0)
        return 0;
    if (at >= editor->text.length)
        return editor->text.length;
    for (int64_t start = at > 3 ? at - 3 : 0; start < at; start++)
        if (code_after(editor, start) > at) {
            at = start;
            break;
        }
    for (int i = 0; i < LETTER_MOST && is_joined(editor, at); i++)
        at = code_before(editor, at);
    return at;
}

/* ---- Words ---- */

enum { SPACE, SIGN, WORD };

static int class_of(int32_t code)
{
    if (code == ' ' || code == '\t' || code == '\n' || code == '\r' || code == 0xA0)
        return SPACE;
    if (code < 0x80 && code != '_' && !(code >= '0' && code <= '9') &&
        !((code | 32) >= 'a' && (code | 32) <= 'z'))
        return SIGN;
    return WORD;
}

static int class_at(const tti_editor *editor, int64_t at)
{
    return class_of(code_at(editor, at));
}

static int is_break(const tti_editor *editor, int64_t at)
{
    int32_t code = code_at(editor, at);

    return code == '\n' || (code == '\r' && code_at(editor, at + 1) == '\n');
}

/* A row of a million letters without a space is gone through in steps of this size: nobody
 * waits for its end. */
enum { WORD_MOST = 65536 };

int64_t tti_editor_word_after(const tti_editor *editor, int64_t at)
{
    int64_t length = editor->text.length;
    int64_t most = at + WORD_MOST < length ? at + WORD_MOST : length;
    int first;

    if (at >= length)
        return length;
    first = class_at(editor, at);
    while (at < most && class_at(editor, at) == first)
        at = tti_editor_after(editor, at);
    while (at < most && class_at(editor, at) == SPACE)
        at = tti_editor_after(editor, at);
    return at;
}

int64_t tti_editor_word_before(const tti_editor *editor, int64_t at)
{
    int64_t least = at > WORD_MOST ? at - WORD_MOST : 0;
    int last;

    while (at > least && class_at(editor, tti_editor_before(editor, at)) == SPACE)
        at = tti_editor_before(editor, at);
    if (at <= least)
        return at;
    last = class_at(editor, tti_editor_before(editor, at));
    while (at > least && class_at(editor, tti_editor_before(editor, at)) == last)
        at = tti_editor_before(editor, at);
    return at;
}

void tti_editor_select_word(tti_editor *editor, int64_t at)
{
    int64_t length = editor->text.length;
    int64_t from = at = tti_editor_whole(editor, at);
    int64_t least;
    int64_t most;
    int class;

    if (at == length && at > 0)
        from = at = tti_editor_before(editor, at);
    least = at > WORD_MOST ? at - WORD_MOST : 0;
    most = at + WORD_MOST < length ? at + WORD_MOST : length;
    class = class_at(editor, at);
    while (from > least && class_at(editor, tti_editor_before(editor, from)) == class &&
           !is_break(editor, tti_editor_before(editor, from)))
        from = tti_editor_before(editor, from);
    while (at < most && class_at(editor, at) == class && !is_break(editor, at))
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

/* ---- Line breaks ---- */

/* A text keeps the kind of line break that it has. The first one decides here, and if there are
 * both kinds, tti_area_choose_break(). */
static void look_at_breaks(tti_editor *editor, int64_t from, int64_t to)
{
    int64_t at;
    char before = '\0';

    if (editor->knows_break || editor->one_line)
        return;
    at = tti_pieces_find(&editor->text, from, to, '\n');
    if (at < 0)
        return;
    if (at > 0)
        tti_pieces_copy(&editor->text, at - 1, &before, 1);
    editor->knows_break = 1;
    editor->with_return = before == '\r';
}

const char *tti_editor_break(const tti_editor *editor)
{
    return editor->with_return ? "\r\n" : "\n";
}

static int has_return_break(const tti_pieces *text)
{
    char after;

    for (int64_t at = tti_pieces_find(text, 0, text->length, '\r'); at >= 0;
         at = tti_pieces_find(text, at + 1, text->length, '\r'))
        if (tti_pieces_copy(text, at + 1, &after, 1) == 1 && after == '\n')
            return 1;
    return 0;
}

/* Is there a line break of the other kind? Nearly all texts have none with \r, and that is
 * seen much faster than by looking at each byte. */
static int has_other_break(const tti_editor *editor, const tti_pieces *text)
{
    char before = '\0';
    int64_t length;

    if (!editor->with_return)
        return has_return_break(text);
    for (int64_t at = 0; at < text->length; at += length) {
        const char *bytes = tti_pieces_at(text, at, &length);
        for (int64_t i = 0; i < length; i++) {
            if (bytes[i] == '\n' && before != '\r')
                return 1;
            before = bytes[i];
        }
    }
    return 0;
}

/* What is written goes to the text in large portions: there may be a hundred million lines. */
typedef struct {
    tti_pieces text;
    char bytes[4096];
    int length;
    int error;
} writer;

static void write_out(writer *to)
{
    if (to->error == 0)
        to->error = tti_pieces_append(&to->text, to->bytes, to->length);
    to->length = 0;
}

static void write_byte(writer *to, char byte)
{
    if (to->length == (int)sizeof to->bytes)
        write_out(to);
    to->bytes[to->length++] = byte;
}

/* In a damaged file, several \r can stand before a \n. If the line breaks shall have none, all
 * of them go, or one would be left and be a line break of the other kind again. */
int tti_editor_adapt(const tti_editor *editor, tti_pieces *text)
{
    writer to = {0};
    int64_t length;
    int64_t returns = 0; /* read, but not written yet */

    if (!has_other_break(editor, text))
        return 0;
    for (int64_t at = 0; at < text->length && to.error == 0; at += length) {
        const char *bytes = tti_pieces_at(text, at, &length);
        for (int64_t i = 0; i < length; i++) {
            if (bytes[i] == '\r') {
                returns++;
                continue;
            }
            if (bytes[i] == '\n')
                returns = !editor->with_return ? 0 : returns == 0 ? 1 : returns;
            for (; returns > 0; returns--)
                write_byte(&to, '\r');
            write_byte(&to, bytes[i]);
        }
    }
    for (; returns > 0; returns--)
        write_byte(&to, '\r');
    write_out(&to);
    if (to.error != 0) {
        tti_pieces_free(&to.text);
        return to.error;
    }
    tti_pieces_free(text);
    *text = to.text;
    return 0;
}

/* ---- Changes ---- */

/* Where a text has to be cut so that at most this many bytes stay. */
static int cut(const char *bytes, int length, int64_t most)
{
    if (length <= most)
        return length;
    while (most > 0 && (bytes[most] & 0xC0) == 0x80)
        most--;
    return (int)most;
}

/* A password is written anew each time, and the old one is wiped. */
static int replace_secret(tti_editor *editor, int64_t from, int64_t to, const tti_pieces *fresh)
{
    const char *old = tti_editor_text(editor);
    int64_t rest = editor->text.length - to;
    int64_t length = from + fresh->length + rest;
    tti_block *block = tti_block_new(length + 1);
    tti_pieces text = {0};

    if (block == NULL || tti_pieces_reserve(&text, 1) != 0) {
        tti_block_leave(block);
        return TT_ERROR_MEMORY;
    }
    memcpy(block->bytes, old, (size_t)from);
    tti_pieces_copy(fresh, 0, block->bytes + from, fresh->length);
    memcpy(block->bytes + from + fresh->length, old + to, (size_t)rest);
    block->bytes[length] = '\0';
    tti_pieces_add(&text, block, block->bytes, length);
    tti_block_leave(block);
    tti_pieces_forget(&editor->text);
    editor->text = text;
    return 0;
}

/* Puts these bytes where others were. */
static int put(tti_editor *editor, int64_t at, int64_t length, const tti_pieces *fresh)
{
    int error = editor->secret ? replace_secret(editor, at, at + length, fresh)
                               : tti_pieces_replace(&editor->text, at, at + length, fresh);

    if (error != 0)
        return error;
    editor->changes++;
    editor->changed_at = at;
    editor->changed_to = at + fresh->length;
    editor->changed_by = fresh->length - length;
    if (fresh->length > 0)
        look_at_breaks(editor, at, editor->changed_to);
    return 0;
}

/* Notes what will be lost. If there is no memory for it, the change cannot be undone,
 * and neither can those before it. */
static void note(tti_changes *list, tti_editor *editor, int64_t at, int64_t length,
                 int64_t added)
{
    tti_change change = {at, added, {0}};

    if (list->changes == NULL)
        list->changes = malloc(TTI_CHANGES_MOST * sizeof *list->changes);
    if (list->changes == NULL ||
        tti_pieces_part(&editor->text, at, at + length, &change.removed) != 0) {
        forget_changes(list);
        editor->saved = -1;
        return;
    }
    if (list->count == TTI_CHANGES_MOST) {
        if (list == &editor->done && editor->saved >= 0)
            editor->saved--;
        tti_pieces_free(&list->changes[0].removed);
        list->count--;
        memmove(list->changes, list->changes + 1, (size_t)list->count * sizeof change);
    }
    list->changes[list->count++] = change;
}

/* All changes of the user come through here. */
static int change(tti_editor *editor, int64_t from, int64_t to, const tti_pieces *fresh)
{
    int error;

    if (fresh->length == 0 && from == to)
        return 0;
    error = tti_pieces_reserve(&editor->text, fresh->count + 2);
    if (error != 0)
        return error;
    if (editor->secret) {
        error = put(editor, from, to - from, fresh);
        if (error != 0)
            return error;
    } else {
        tti_changes *done = &editor->done;
        if (editor->saved > done->count) /* it was among what is undone and gone now */
            editor->saved = -1;
        if (editor->is_typing && from == to && done->count > 0 &&
            done->changes[done->count - 1].at + done->changes[done->count - 1].added == from)
            done->changes[done->count - 1].added += fresh->length;
        else
            note(done, editor, from, to - from, fresh->length);
        forget_changes(&editor->undone);
        put(editor, from, to - from, fresh); /* there is room */
    }
    editor->cursor = editor->mark = tti_editor_whole(editor, from + fresh->length);
    editor->is_typing = 0;
    return 0;
}

void tti_editor_begin(tti_editor *editor)
{
    editor->is_typing = editor->knows_break = editor->with_return = editor->saved = 0;
    look_at_breaks(editor, 0, editor->text.length);
    forget_changes(&editor->done);
    forget_changes(&editor->undone);
}

int tti_editor_set(tti_editor *editor, const char *bytes, int64_t length)
{
    tti_pieces fresh = {0};
    int error;

    if (length > editor->most)
        length = cut(bytes, (int)length, editor->most);
    error = tti_pieces_append(&fresh, bytes, length);
    if (error == 0 && editor->secret)
        error = replace_secret(editor, 0, editor->text.length, &fresh);
    if (editor->secret) {
        tti_pieces_forget(&fresh);
    } else if (error == 0) {
        tti_pieces_free(&editor->text);
        editor->text = fresh;
    } else {
        tti_pieces_free(&fresh);
    }
    if (error != 0)
        return error;
    editor->cursor = editor->mark = editor->text.length;
    tti_editor_begin(editor);
    return 0;
}

int tti_editor_append(tti_editor *editor, const tti_pieces *fresh)
{
    int64_t length = editor->text.length;
    int was_at_end = editor->cursor == length && editor->mark == length;
    int error = put(editor, length, 0, fresh);

    if (error == 0 && was_at_end)
        editor->cursor = editor->mark = editor->text.length;
    return error;
}

int tti_editor_drop(tti_editor *editor, int64_t length)
{
    int error = put(editor, 0, length, &(tti_pieces){0});

    if (error != 0)
        return error;
    editor->cursor = editor->cursor > length ? editor->cursor - length : 0;
    editor->mark = editor->mark > length ? editor->mark - length : 0;
    return 0;
}

int tti_editor_type(tti_editor *editor, const char *bytes, int length)
{
    int error = tti_editor_paste(editor, bytes, length);

    /* A space ends a word, and with it what one undo takes back. */
    editor->is_typing = error == 0 && length > 0 && bytes[length - 1] != ' ' &&
                        bytes[length - 1] != '\n';
    return error;
}

/* What is typed goes on where the last letter was written, so that a word is one piece. */
int tti_editor_paste(tti_editor *editor, const char *bytes, int length)
{
    tti_pieces fresh = {0};
    int64_t kept = editor->text.length - (tti_editor_to(editor) - tti_editor_from(editor));
    int error;

    length = cut(bytes, length, editor->most - kept);
    fresh.spare = editor->text.spare;
    editor->text.spare = NULL;
    error = tti_pieces_append(&fresh, bytes, length);
    editor->text.spare = fresh.spare;
    fresh.spare = NULL;
    if (error == 0)
        error = tti_editor_insert(editor, &fresh);
    if (editor->secret) {
        /* The spare block is where the letters were written first. */
        tti_pieces_forget(&fresh);
        tti_block_leave(editor->text.spare);
        editor->text.spare = NULL;
    }
    tti_pieces_free(&fresh);
    return error;
}

int tti_editor_insert(tti_editor *editor, const tti_pieces *fresh)
{
    return change(editor, tti_editor_from(editor), tti_editor_to(editor), fresh);
}

/* Where a place is after these parts were replaced. One within a part goes to its end. What is
 * put in just there comes before it, except at the end of the selection. */
static int64_t place_after(const tti_editor *editor, int64_t place, const tt_range *ranges,
                           int count, int64_t length)
{
    int64_t moved = 0;

    for (int i = 0; i < count && ranges[i].from <= place; i++) {
        int64_t end = ranges[i].to > place ? place : ranges[i].to;
        if (ranges[i].from == place &&
            (ranges[i].to > place || place != tti_editor_from(editor)))
            break;
        moved += length - (end - ranges[i].from);
    }
    return place + moved;
}

/* Adds a part of one text to another. What is short is copied: a piece of its own would need
 * more memory. */
static int add_part(tti_pieces *all, const tti_pieces *text, int64_t from, int64_t to)
{
    enum { SHORT = 64 };
    int error = 0;

    while (from < to && error == 0) {
        int64_t length;
        const char *bytes = tti_pieces_at(text, from, &length);
        length = length < to - from ? length : to - from;
        error = length < SHORT ? tti_pieces_append(all, bytes, length)
                               : tti_pieces_part(text, from, from + length, all);
        from += length;
    }
    return error;
}

int tti_editor_replace(tti_editor *editor, const tt_range *ranges, int count,
                       const tti_pieces *fresh)
{
    tti_pieces all = {0};
    int64_t at = ranges[0].from;
    int64_t cursor = place_after(editor, editor->cursor, ranges, count, fresh->length);
    int64_t mark = place_after(editor, editor->mark, ranges, count, fresh->length);
    int error = 0;

    for (int i = 0; i < count && error == 0; i++) {
        error = add_part(&all, &editor->text, at, ranges[i].from);
        if (error == 0)
            error = add_part(&all, fresh, 0, fresh->length);
        at = ranges[i].to;
    }
    if (error == 0)
        error = change(editor, ranges[0].from, at, &all);
    if (error == 0) {
        tti_editor_move(editor, mark, 0);
        tti_editor_move(editor, cursor, 1);
    }
    tti_pieces_free(&all);
    return error;
}

/* This place, or the end of its line if only \r of the line break are between them. */
static int64_t before_break(const tti_pieces *text, int64_t place)
{
    int64_t end = place;
    char byte = '\r';

    while (tti_pieces_copy(text, end, &byte, 1) == 1 && byte == '\r')
        end++;
    if (byte != '\n')
        return place;
    while (place > 0 && tti_pieces_copy(text, place - 1, &byte, 1) == 1 && byte == '\r')
        place--;
    return place;
}

int tti_editor_set_breaks(tti_editor *editor, int with_return)
{
    int before = editor->with_return;
    int64_t places[] = {before_break(&editor->text, editor->mark),
                        before_break(&editor->text, editor->cursor), editor->text.length};
    tti_pieces text = {0};
    int error = 0;

    editor->with_return = with_return;
    if (!has_other_break(editor, &editor->text)) {
        editor->knows_break = 1;
        return 0;
    }
    /* A place is as far from the start as the text before it is long then. */
    for (int i = 0; i < 3 && error == 0; i++) {
        tti_pieces_free(&text);
        error = tti_pieces_part(&editor->text, 0, places[i], &text);
        if (error == 0)
            error = tti_editor_adapt(editor, &text);
        places[i] = text.length;
    }
    if (error == 0)
        error = change(editor, 0, editor->text.length, &text);
    tti_pieces_free(&text);
    if (error != 0) {
        editor->with_return = before;
        return error;
    }
    tti_editor_move(editor, places[0], 0);
    tti_editor_move(editor, places[1], 1);
    return 0;
}

int tti_editor_remove(tti_editor *editor, int64_t to)
{
    int64_t from = editor->cursor;

    if (editor->cursor != editor->mark) {
        from = tti_editor_from(editor);
        to = tti_editor_to(editor);
    }
    return change(editor, from < to ? from : to, from < to ? to : from, &(tti_pieces){0});
}

/* Takes the last change of one list back, and notes in the other how to do it again. */
static int take_back(tti_editor *editor, tti_changes *from, tti_changes *to)
{
    tti_change last;
    int has_breaks;
    int error;

    if (from->count == 0)
        return 0;
    last = from->changes[from->count - 1];
    error = tti_pieces_reserve(&editor->text, last.removed.count + 2);
    if (error != 0)
        return error;
    from->count--;
    note(to, editor, last.at, last.added, last.removed.length);
    /* It may have been the change of all breaks. */
    has_breaks = tti_pieces_find(&editor->text, last.at, last.at + last.added, '\n') >= 0 ||
                 tti_pieces_find(&last.removed, 0, last.removed.length, '\n') >= 0;
    put(editor, last.at, last.added, &last.removed);
    if (has_breaks) {
        editor->knows_break = 0;
        look_at_breaks(editor, 0, editor->text.length);
    }
    editor->cursor = editor->mark = tti_editor_whole(editor, last.at + last.removed.length);
    editor->is_typing = 0;
    tti_pieces_free(&last.removed);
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

void tti_editor_set_saved(tti_editor *editor)
{
    editor->saved = editor->done.count;
    editor->is_typing = 0; /* the next letter is a change of its own */
}

int tti_editor_is_changed(const tti_editor *editor)
{
    return editor->saved != editor->done.count;
}

/* ---- Cursor and selection ---- */

int64_t tti_editor_from(const tti_editor *editor)
{
    return editor->cursor < editor->mark ? editor->cursor : editor->mark;
}

int64_t tti_editor_to(const tti_editor *editor)
{
    return editor->cursor < editor->mark ? editor->mark : editor->cursor;
}

void tti_editor_move(tti_editor *editor, int64_t to, int select)
{
    editor->cursor = tti_editor_whole(editor, to);
    if (!select)
        editor->mark = editor->cursor;
    editor->is_typing = 0;
}
