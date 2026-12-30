/* Large texts without a window: every random change is compared with a simple text in one row
 * of memory, and the rows with those that a simple loop finds.
 * Usage: test_rows [ROUNDS] */
#include "area_rows.h"
#include "check.h"
#include "model.h"
#include "paint.h"

static int is_same(const tti_editor *editor, const model *text)
{
    static char part[1000];
    int64_t from = text->length > 0 ? below((int)text->length) : 0;
    int64_t length = tti_pieces_copy(&editor->text, from, part, sizeof part);

    return tti_pieces_equal(&editor->text, text->bytes, text->length) &&
           length == (text->length - from < 1000 ? text->length - from : 1000) &&
           memcmp(part, text->bytes + from, (size_t)length) == 0;
}

/* Every part begins after a line break, or in a line that is really long. */
static int are_parts_right(const tti_breaks *breaks, const tti_editor *editor, const model *text)
{
    int64_t at = 0;
    int64_t rows = 0;
    int unknown = 0;

    for (int i = 0; i < breaks->count; i++) {
        const tti_part *part = &breaks->parts[i];
        if (part->length > TTI_VIEW_MOST || (part->rows < 1 && !breaks->is_unbroken) ||
            (part->length < LONG_LINE && i + 1 < breaks->count))
            return 0;
        if (i > 0 && text->bytes[at - 1] != '\n' &&
            (memchr(text->bytes + at - LONG_LINE, '\n', LONG_LINE) != NULL ||
             tti_editor_whole(editor, at) != at))
            return 0;
        at += part->length;
        rows += part->rows;
        unknown += !part->is_known;
    }
    return at == text->length && rows + breaks->is_unbroken == breaks->rows &&
           unknown == breaks->unknown;
}

/* What is told about lines, against counting in the simple text. */
static int are_lines_right(tti_breaks *breaks, const tti_editor *editor, const model *text)
{
    int64_t line = 0;
    int64_t start = 0;
    int64_t returns = 0;
    int64_t invalid = 0;
    int64_t widest = 0;
    int64_t checked = below((int)text->length + 1);

    for (int i = 0; i < breaks->count; i++)
        if (!breaks->parts[i].is_known)
            tti_breaks_count(breaks, editor, i);
    for (int64_t at = 0; at <= text->length; at++) {
        int is_end = at == text->length || text->bytes[at] == '\n';
        if (at == checked) {
            int64_t found;
            int64_t letters = 0;
            for (int64_t i = start; i < at; i = tti_editor_after(editor, i))
                if (tti_editor_after(editor, i) <= at)
                    letters++;
            if (tti_breaks_line_at(breaks, editor, at, &found) != line || found != start ||
                tti_breaks_line_start(breaks, editor, line) != start)
                return 0;
            /* A letter with several signs that are no marks counts more than once. */
            if (tti_breaks_letters(breaks, editor, start, tti_editor_whole(editor, at)) < letters)
                return 0;
        }
        if (!is_end)
            continue;
        if (breaks->is_unbroken) {
            int has_return = at < text->length && at > start && text->bytes[at - 1] == '\r';
            int64_t length = at - start - has_return;
            int64_t width = tti_edited_width(breaks->font, text->bytes + start, (int)length, 0);
            widest = width > widest ? width : widest;
            if (below(1000) == 0 || length > 10000 || at == text->length) {
                tti_row row = tti_row_numbered(breaks, editor, line);
                int64_t place = tti_editor_whole(editor, start + below((int)length + 1));
                int64_t x = tti_edited_width(breaks->font, text->bytes + start,
                                             (int)(place - start), 0);
                if (row.part_at + row.start != start || row.length != length ||
                    row.number != line || tti_row_x(breaks, editor, &row, place) != x)
                    return 0;
                place = tti_row_place(breaks, editor, &row, &x);
                if (x != tti_edited_width(breaks->font, text->bytes + start,
                                          (int)(place - start), 0) ||
                    tti_row_next(breaks, editor, &row) != (at < text->length) ||
                    (at < text->length && row.part_at + row.start != at + 1))
                    return 0;
            }
        }
        if (at < text->length) {
            line++;
            returns += at > 0 && text->bytes[at - 1] == '\r';
            start = at + 1;
        }
    }
    for (const char *at = text->bytes; at < text->bytes + text->length;)
        invalid += *at == '\0' ? (at++, 0) : tti_next_within(&at, text->bytes + text->length) < 0;
    return tti_breaks_lines(breaks) == line + 1 && tti_breaks_returns(breaks) == returns &&
           tti_breaks_invalid(breaks) == invalid &&
           (!breaks->is_unbroken ||
            (breaks->rows == line + 1 && tti_breaks_widest(breaks) == widest));
}

/* The same rows, found from the beginning of each part in the simple text. */
static int are_rows_right(tti_breaks *breaks, const tti_editor *editor, const model *text)
{
    tti_row row;
    int64_t number = 0;
    int64_t at = 0;

    for (int i = 0; i < breaks->count; i++)
        if (!breaks->parts[i].is_known)
            tti_breaks_count(breaks, editor, i);
    if (breaks->unknown != 0 || breaks->next != breaks->count ||
        !are_lines_right(breaks, editor, text))
        return 0;
    if (breaks->is_unbroken)
        return 1;
    row = tti_row_numbered(breaks, editor, 0);
    for (int i = 0; i < breaks->count; i++) {
        int length = breaks->parts[i].length;
        int next = 0;
        while (next >= 0) {
            int start = next;
            int used = tti_edited_row(breaks->font, text->bytes + at, length, start,
                                      breaks->width, &next);
            if (next == length && i + 1 < breaks->count)
                next = -1;
            if (row.part != i || row.start != start || row.length != used ||
                row.number != number || row.part_at != at)
                return 0;
            number++;
            if (!tti_row_next(breaks, editor, &row) &&
                !(next < 0 && i + 1 == breaks->count))
                return 0;
        }
        at += length;
    }
    if (number != breaks->rows)
        return 0;
    /* In any order, the same rows are found: by their number and by a place in them. */
    for (int i = 0; i < 20; i++) {
        tti_row other;
        row = tti_row_numbered(breaks, editor, below((int)breaks->rows));
        at = row.part_at + row.start + (row.length > 0 ? below((int)row.length) : 0);
        tti_row_numbered(breaks, editor, below((int)breaks->rows));
        other = tti_row_at(breaks, editor, at);
        if (other.number != row.number || other.start != row.start || other.part != row.part ||
            other.length != row.length || other.next != row.next)
            return 0;
    }
    return 1;
}

/* Many parts at once, by bytes. Returns the new text. */
static model replaced(const model *text, const tt_range *ranges, int count, const model *fresh)
{
    model result = {malloc((size_t)(text->length + count * fresh->length + 1)), 0};
    int64_t at = 0;

    if (result.bytes == NULL)
        abort();
    for (int i = 0; i <= count; i++) {
        int64_t end = i < count ? ranges[i].from : text->length;
        memcpy(result.bytes + result.length, text->bytes + at, (size_t)(end - at));
        result.length += end - at;
        if (i == count)
            break;
        memcpy(result.bytes + result.length, fresh->bytes, (size_t)fresh->length);
        result.length += fresh->length;
        at = ranges[i].to;
    }
    return result;
}

static model replace_many(tti_editor *editor, tti_breaks *breaks, const model *text)
{
    enum { MOST = 3000 };
    static tt_range ranges[MOST];
    int count = 1 + below(below(2) ? 5 : MOST);
    model fresh = random_text(below(20), 10);
    tti_pieces pieces = in_pieces(&fresh);
    model result;
    int64_t at = 0;

    for (int i = 0; i < count; i++) {
        int64_t left = text->length - at;
        ranges[i].from = at + below((int)(left / (count - i)) + 1);
        ranges[i].to = ranges[i].from + below(8);
        if (ranges[i].to > text->length)
            ranges[i].to = text->length;
        at = ranges[i].to;
    }
    result = replaced(text, ranges, count, &fresh);
    CHECK(tti_breaks_reserve(breaks, result.length) == 0);
    CHECK(tti_editor_replace(editor, ranges, count, &pieces) == 0);
    CHECK(editor->cursor <= result.length && editor->mark <= result.length);
    tti_pieces_free(&pieces);
    free(fresh.bytes);
    return result;
}

/* All line breaks of one kind. */
static model same_breaks(tti_editor *editor, tti_breaks *breaks, const model *text)
{
    int with_return = below(2);
    model result = {malloc((size_t)(2 * text->length + 1)), 0};

    if (result.bytes == NULL)
        abort();
    for (int64_t i = 0; i < text->length; i++) {
        int is_break = text->bytes[i] == '\n';
        /* One belongs to the break. More of them are only left in front of another one. */
        for (int64_t k = i; is_break && k > 0 && text->bytes[k - 1] == '\r'; k--) {
            result.length--;
            if (with_return)
                break;
        }
        if (is_break && with_return)
            result.bytes[result.length++] = '\r';
        result.bytes[result.length++] = text->bytes[i];
    }
    CHECK(tti_breaks_reserve(breaks, result.length) == 0);
    CHECK(tti_editor_set_breaks(editor, with_return) == 0 && editor->with_return == with_return);
    return result;
}

static void check_changes(int64_t length, int line, int is_unbroken)
{
    tti_editor editor = {0};
    tti_breaks breaks = {0};
    model history[STEPS + 1];
    model fresh = random_text(length, line);
    tti_pieces pieces = in_pieces(&fresh);
    int done = 0;
    int first;
    int saved = below(STEPS + 1);

    breaks.font = is_unbroken && below(2) ? tti_font_doubled() : &tti_font_normal;
    breaks.is_unbroken = is_unbroken;
    editor.most = INT64_MAX;
    CHECK(tti_editor_append(&editor, &pieces) == 0 && is_same(&editor, &fresh));
    tti_pieces_free(&pieces);
    history[0] = fresh;
    CHECK(tti_breaks_set(&breaks, &editor) == 0);
    tti_breaks_fit(&breaks, 100 + below(900));
    CHECK(are_parts_right(&breaks, &editor, &fresh) && are_rows_right(&breaks, &editor, &fresh));
    while (done < STEPS) {
        static const int sizes[] = {1, 3, 200, 40000, 300000};
        model text = copy_of(&history[done]);
        int64_t from, to;
        int before = editor.changes;
        tti_editor_move(&editor, below((int)text.length + 1), 0);
        if (below(3) == 0)
            tti_editor_move(&editor, below((int)text.length + 1), 1);
        else if (below(2) == 0)
            tti_editor_move(&editor, editor.cursor + below(100), 1);
        from = tti_editor_from(&editor);
        to = tti_editor_to(&editor);
        if (saved == done)
            tti_editor_set_saved(&editor);
        if (below(4) == 0) {
            model old = text;
            text = below(4) == 0 ? same_breaks(&editor, &breaks, &old)
                                 : replace_many(&editor, &breaks, &old);
            free(old.bytes);
        } else {
            fresh = random_text(below(sizes[below(5)]), line);
            if (below(3) == 0)
                fresh.length = 0;
            pieces = in_pieces(&fresh);
            CHECK(tti_breaks_reserve(&breaks, fresh.length) == 0);
            CHECK(tti_editor_insert(&editor, &pieces) == 0);
            tti_pieces_free(&pieces);
            replace(&text, from, to, &fresh);
            free(fresh.bytes);
        }
        CHECK(is_same(&editor, &text));
        if (editor.changes == before) { /* nothing to do */
            free(text.bytes);
            continue;
        }
        tti_breaks_change(&breaks, &editor, &first);
        CHECK(are_parts_right(&breaks, &editor, &text));
        CHECK(below(4) != 0 || are_rows_right(&breaks, &editor, &text));
        history[++done] = text;
    }
    if (saved == STEPS)
        tti_editor_set_saved(&editor);
    for (int round = 0; round < 2; round++) {
        for (int i = STEPS - 1; i >= 0; i--) {
            CHECK(tti_breaks_reserve(&breaks, 2 * history[i].length + 1000000) == 0);
            CHECK(tti_editor_undo(&editor) == 0 && is_same(&editor, &history[i]));
            CHECK(tti_editor_is_changed(&editor) == (i != saved));
            tti_breaks_change(&breaks, &editor, &first);
            CHECK(are_parts_right(&breaks, &editor, &history[i]));
        }
        for (int i = 1; i <= STEPS; i++) {
            CHECK(tti_breaks_reserve(&breaks, 2 * history[i].length + 1000000) == 0);
            CHECK(tti_editor_redo(&editor) == 0 && is_same(&editor, &history[i]));
            CHECK(tti_editor_is_changed(&editor) == (i != saved));
            tti_breaks_change(&breaks, &editor, &first);
            CHECK(are_parts_right(&breaks, &editor, &history[i]));
        }
    }
    CHECK(are_rows_right(&breaks, &editor, &history[STEPS]));
    for (int i = 0; i <= STEPS; i++)
        free(history[i].bytes);
    tti_editor_free(&editor);
    tti_breaks_free(&breaks);
}

/* Forwards and backwards through all kinds of bytes, one meets the same letters. */
static void check_letters(void)
{
    model text = random_text(20000, 20);
    tti_pieces pieces = in_pieces(&text);
    tti_editor editor = {0};
    int64_t *places = malloc(20001 * sizeof *places);
    int count = 0;

    CHECK(places != NULL && tti_editor_append(&editor, &pieces) == 0);
    for (int64_t at = 0; at < text.length; at = tti_editor_after(&editor, at)) {
        places[count++] = at;
        CHECK(!(at > 0 && text.bytes[at] == '\n' && text.bytes[at - 1] == '\r'));
    }
    for (int64_t at = text.length; at > 0 && count > 0;) {
        int64_t before = at;
        at = tti_editor_before(&editor, at);
        CHECK(at == places[--count]);
        for (int64_t inside = at; inside < before; inside++)
            CHECK(tti_editor_whole(&editor, inside) == at);
    }
    CHECK(count == 0);
    free(places);
    free(text.bytes);
    tti_pieces_free(&pieces);
    tti_editor_free(&editor);
}

/* A paste gets the line breaks of the text, and nothing else changes. */
static void check_breaks(void)
{
    static const char *const cases[][3] = {
        {"a\n", "x\r\ny\rz\r\r\n\n", "x\ny\rz\n\n"},
        {"a\r\n", "x\r\ny\rz\r\r\n\n\r", "x\r\ny\rz\r\r\n\r\n\r"},
        {"none", "\r\n\r\n", "\n\n"},
        {"\n\r\n", "\r\n", "\n"},
        {"a\r\nb\n", "\n", "\r\n"},
        {"a\r\n", "no break\r", "no break\r"}};

    for (int i = 0; i < 6; i++) {
        for (int cut = 0; cut <= (int)strlen(cases[i][1]); cut++) {
            tti_editor editor = {0};
            tti_pieces text = {0};
            editor.most = INT64_MAX;
            CHECK(tti_editor_set(&editor, cases[i][0], (int64_t)strlen(cases[i][0])) == 0);
            /* In two blocks, cut anywhere. */
            CHECK(tti_pieces_append(&text, cases[i][1], cut) == 0);
            tti_block_leave(text.spare);
            text.spare = NULL;
            CHECK(tti_pieces_append(&text, cases[i][1] + cut,
                                    (int64_t)strlen(cases[i][1]) - cut) == 0);
            CHECK(tti_editor_adapt(&editor, &text) == 0);
            CHECK(tti_pieces_equal(&text, cases[i][2], (int64_t)strlen(cases[i][2])));
            tti_pieces_free(&text);
            tti_editor_free(&editor);
        }
    }
}

/* A row that is found by going on from the one before is the same as one that is counted,
 * also if a letter with many accents lies where only the start of a long row is looked at. */
static void check_long_letters(void)
{
    char text[2000] = "x\n";
    tti_editor editor = {0};
    tti_breaks breaks = {0};
    tti_row row;

    memset(text + 2, 'a', 100);
    text[102] = ' ';
    memset(text + 103, 'b', 100);
    for (int i = 203; i < 1300; i += 2)
        memcpy(text + i, "\xCC\x81", 2);
    editor.most = INT64_MAX;
    for (int i = 0; i < 2; i++) { /* and one byte further */
        CHECK(tti_editor_set(&editor, text, (int64_t)strlen(text)) == 0);
        CHECK(tti_breaks_set(&breaks, &editor) == 0);
        tti_breaks_look(&breaks, &tti_font_normal, 0);
        tti_breaks_fit(&breaks, (201 + i) * 8); /* it just fits */
        tti_breaks_count(&breaks, &editor, 0);
        CHECK(breaks.rows == 2);
        row = tti_row_numbered(&breaks, &editor, 0);
        CHECK(tti_row_next(&breaks, &editor, &row) && !tti_row_next(&breaks, &editor, &row));
        memmove(text + 3, text + 2, strlen(text + 2) + 1);
    }
    tti_editor_free(&editor);
    tti_breaks_free(&breaks);
}

int main(int count, char **arguments)
{
    int rounds = count > 1 ? atoi(arguments[1]) : 1;

    check_letters();
    check_long_letters();
    check_breaks();
    for (int i = 0; i < 2 * rounds; i++) {
        int is_unbroken = i % 2;
        check_changes(300000, 10, is_unbroken);         /* short lines */
        check_changes(600000, 20000, is_unbroken);      /* some that are very long */
        check_changes(400000, 2000000000, is_unbroken); /* none at all */
        check_changes(100, 5, is_unbroken);
        check_changes(200000, 1, is_unbroken);          /* only line breaks */
    }
    return CHECK_RESULT();
}
