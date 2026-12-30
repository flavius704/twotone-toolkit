/* Editing text, without a window. Every random change is compared with a second,
 * slow and simple editor. */
#include "check.h"
#include "editor.h"
#include "font.h"
#include "twotone.h"

#include <stdlib.h>
#include <string.h>

static tti_editor editor;

/* All of it, also when it has several lines. */
static const char *whole(void)
{
    return tti_pieces_string(&editor.text, 0, (int)editor.text.length);
}

static void start(int one_line, int most, const char *is_there)
{
    tti_editor_free(&editor);
    editor.one_line = one_line;
    editor.most = most;
    CHECK(tti_editor_set(&editor, is_there, (int64_t)strlen(is_there)) == 0);
}

static int is(const char *text, int cursor)
{
    if (strcmp(whole(), text) == 0 && editor.cursor == cursor &&
        editor.text.length == (int)strlen(text))
        return 1;
    fprintf(stderr, "is \"%s\", %d\n", whole(), (int)editor.cursor);
    return 0;
}

static void type(const char *text)
{
    for (const char *at = text; *at != '\0';) {
        const char *next = at;
        tti_next_character(&next);
        CHECK(tti_editor_type(&editor, at, (int)(next - at)) == 0);
        at = next;
    }
}

static void check_letters(void)
{
    /* s with a separate caron, then a letter of two bytes, then a joined picture. */
    const char *text = "as\xCC\x8C\xC5\xA1 \xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x94\xA7z";
    static const int places[] = {0, 1, 4, 6, 7, 18, 19};

    start(1, 100, text);
    for (int i = 0; i < 6; i++) {
        CHECK(tti_editor_after(&editor, places[i]) == places[i + 1]);
        CHECK(tti_editor_before(&editor, places[i + 1]) == places[i]);
    }
    CHECK(tti_editor_after(&editor, 19) == 19 && tti_editor_before(&editor, 0) == 0);
    tti_editor_move(&editor, 3, 0);
    CHECK(editor.cursor == 1); /* not into a letter */
    tti_editor_move(&editor, 12, 1);
    CHECK(editor.cursor == 7 && editor.mark == 1);
    tti_editor_move(&editor, 4, 0);
    CHECK(tti_editor_remove(&editor, tti_editor_before(&editor, 4)) == 0);
    CHECK(editor.cursor == 1 && strncmp(whole(), "a\xC5\xA1 ", 4) == 0);
}

static void check_words(void)
{
    start(1, 100, "Gylis, mm  19,5 \xC5\xA1onas");
    CHECK(tti_editor_word_after(&editor, 0) == 5);
    CHECK(tti_editor_word_after(&editor, 5) == 7);
    CHECK(tti_editor_word_after(&editor, 7) == 11);
    CHECK(tti_editor_word_after(&editor, 16) == 22 && tti_editor_word_after(&editor, 22) == 22);
    CHECK(tti_editor_word_before(&editor, 22) == 16);
    CHECK(tti_editor_word_before(&editor, 16) == 14);
    CHECK(tti_editor_word_before(&editor, 11) == 7 && tti_editor_word_before(&editor, 0) == 0);
    tti_editor_select_word(&editor, 18);
    CHECK(editor.mark == 16 && editor.cursor == 22);
    tti_editor_select_word(&editor, 22);
    CHECK(editor.mark == 16 && editor.cursor == 22);
    tti_editor_select_word(&editor, 0);
    CHECK(editor.mark == 0 && editor.cursor == 5);
    start(1, 100, "");
    tti_editor_select_word(&editor, 0);
    CHECK(editor.mark == 0 && editor.cursor == 0);
    CHECK(tti_editor_word_after(&editor, 0) == 0);
}

static void check_undo(void)
{
    start(1, 100, "abc");
    CHECK(tti_editor_undo(&editor) == 0 && is("abc", 3)); /* the program set that */
    type(" d\xC4\x97l one");
    CHECK(tti_editor_undo(&editor) == 0 && is("abc d\xC4\x97l ", 9));
    CHECK(tti_editor_undo(&editor) == 0 && is("abc ", 4));
    CHECK(tti_editor_redo(&editor) == 0 && is("abc d\xC4\x97l ", 9));
    tti_editor_move(&editor, 0, 0);
    tti_editor_move(&editor, 3, 1);
    CHECK(tti_editor_paste(&editor, "X", 1) == 0 && is("X d\xC4\x97l ", 1));
    CHECK(tti_editor_redo(&editor) == 0 && is("X d\xC4\x97l ", 1)); /* another way now */
    CHECK(tti_editor_undo(&editor) == 0 && is("abc d\xC4\x97l ", 3));
    CHECK(tti_editor_remove(&editor, 0) == 0 && is(" d\xC4\x97l ", 0));
    CHECK(tti_editor_undo(&editor) == 0 && tti_editor_undo(&editor) == 0);
    CHECK(tti_editor_undo(&editor) == 0 && is("abc", 3));
    /* Two typed at different places are two changes. */
    type("1");
    tti_editor_move(&editor, 0, 0);
    type("2");
    CHECK(tti_editor_undo(&editor) == 0 && is("abc1", 0));
}

static void check_limits(void)
{
    start(1, 5, "abcdefg");
    CHECK(is("abcde", 5));
    type("x");
    CHECK(is("abcde", 5));
    tti_editor_move(&editor, 3, 0);
    CHECK(tti_editor_remove(&editor, 5) == 0);
    CHECK(tti_editor_paste(&editor, "\xC5\xA1\xC5\xA1", 4) == 0); /* only one has room */
    CHECK(is("abc\xC5\xA1", 5));
}

static int clean(const char *bytes, int length, const char *expected)
{
    char copy[64];

    memcpy(copy, bytes, (size_t)length);
    length = tti_editor_clean(&editor, copy, length);
    return length == (int)strlen(expected) && memcmp(copy, expected, (size_t)length) == 0;
}

static void check_foreign(void)
{
    start(0, 100, "");
    CHECK(clean("a\0b\x01\x7F\x1B[", 7, "ab["));
    CHECK(clean("a\r\nb\rc\nd\te", 10, "a\nb\nc\nd\te"));
    CHECK(clean("\xEF\xBB\xBFz\xC5\xA1", 6, "z\xC5\xA1")); /* the mark at the beginning */
    CHECK(clean("\xFF\xC5", 2, "??"));                     /* cut in the middle */
    CHECK(clean("\xC0\x80\xED\xA0\x80", 5, "?????"));      /* never valid */
    CHECK(clean("\xEF\xBF\xBD", 3, "\xEF\xBF\xBD"));       /* this one is */
    CHECK(clean("\xC2\x85x", 3, "x"));
    editor.one_line = 1;
    CHECK(clean("a\r\nb\tc\n", 7, "a b c "));
}

static void check_password(void)
{
    tti_block *old;

    start(1, 100, "");
    editor.secret = 1;
    type("secret");
    CHECK(tti_editor_undo(&editor) == 0 && is("secret", 6) && editor.done.changes == NULL);
    CHECK(editor.text.count == 1 && editor.text.spare == NULL);
    old = editor.text.pieces[0].block;
    old->users++; /* so that we can look at it afterwards */
    CHECK(tti_editor_set(&editor, "", 0) == 0);
    for (int i = 0; i < old->size; i++)
        CHECK(old->bytes[i] == 0);
    CHECK(old->users == 1);
    tti_block_leave(old);
}

static unsigned random_state = 5;
static int below(int most)
{
    random_state = random_state * 1103515245u + 12345u;
    return (int)(random_state >> 8) % most;
}

/* A whole text for every step that can be undone. */
enum { STEPS = 60, TEXT = 400 };

static void check_random(void)
{
    static char history[STEPS + 1][TEXT + 1];
    static const char *const pieces[] = {"a", "\xC5\xA1", "s\xCC\x8C", " ", "\n", "Plok\xC5\xA1t\xC4\x97",
                                         "\xF0\x9F\x94\xA7"};

    for (int round = 0; round < 300; round++) {
        int count = 0;
        start(0, TEXT, "Prad\xC5\xBEia");
        strcpy(history[0], whole());
        while (count < STEPS) {
            int64_t from, to;
            char expected[2 * TEXT + 1];
            const char *piece = pieces[below(7)];
            tti_editor_move(&editor, below((int)editor.text.length + 1), 0);
            tti_editor_move(&editor, below((int)editor.text.length + 1), below(2));
            from = tti_editor_from(&editor);
            to = tti_editor_to(&editor);
            if (editor.text.length - (to - from) + (int)strlen(piece) > TEXT)
                continue;
            memcpy(expected, whole(), (size_t)from);
            if (below(3) == 0 && from != to) {
                strcpy(expected + from, whole() + to);
                CHECK(tti_editor_remove(&editor, 0) == 0);
            } else {
                strcpy(expected + from, piece);
                strcat(expected, whole() + to);
                CHECK(tti_editor_paste(&editor, piece, (int)strlen(piece)) == 0);
            }
            CHECK(strcmp(expected, whole()) == 0);
            strcpy(history[++count], expected);
        }
        for (int i = STEPS - 1; i >= 0; i--)
            CHECK(tti_editor_undo(&editor) == 0 &&
                  strcmp(whole(), history[i]) == 0);
        for (int i = 1; i <= STEPS; i++)
            CHECK(tti_editor_redo(&editor) == 0 &&
                  strcmp(whole(), history[i]) == 0);
    }
}

int main(void)
{
    check_letters();
    check_words();
    check_undo();
    check_limits();
    check_foreign();
    check_password();
    check_random();
    /* More changes than are remembered. */
    start(1, 1000, "");
    for (int i = 0; i < 150; i++)
        CHECK(tti_editor_paste(&editor, "x", 1) == 0);
    for (int i = 0; i < 150; i++)
        CHECK(tti_editor_undo(&editor) == 0);
    CHECK(editor.text.length == 50);
    tti_editor_free(&editor);
    return CHECK_RESULT();
}
