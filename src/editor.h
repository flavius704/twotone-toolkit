/* A text that the user edits: what is in it, the cursor, the selection and undo.
 * Knows nothing of windows and fonts.
 *
 * In one line, the text is always valid UTF-8 without control characters. A text area
 * keeps all bytes as they are. Places are counted in bytes, and never lie inside of a
 * letter as the user sees it, nor between the two bytes of a line break. */
#ifndef TTI_EDITOR_H
#define TTI_EDITOR_H

#include "pieces.h"
#include "twotone.h"

/* How to take back a change: these bytes were at this place instead of the new ones. */
typedef struct {
    int64_t at, added;
    tti_pieces removed;
} tti_change;

enum { TTI_CHANGES_MOST = 100 };

typedef struct {
    tti_change *changes; /* TTI_CHANGES_MOST of them, or NULL before the first */
    int count;
} tti_changes;

typedef struct {
    tti_pieces text;
    int64_t most; /* bytes */
    int one_line;
    int secret;   /* a password: overwritten when forgotten, and nothing is undone */
    int with_return; /* a line break is \r\n */
    int knows_break; /* there was one */
    int64_t cursor;
    int64_t mark; /* the other end of the selection */
    tti_changes done, undone;
    int is_typing; /* the next letter belongs to the last change */
    int saved;     /* with so many changes done, the text is as it was saved; -1: never again */

    int changes;    /* how many there were, for noticing one */
    /* The last one: from here to there everything is new, and what follows moved. */
    int64_t changed_at, changed_to, changed_by;
} tti_editor;

/* Of one line: all of it, with a zero at the end. Good until the next call. */
const char *tti_editor_text(const tti_editor *editor);
void tti_editor_free(tti_editor *editor);
/* Nobody shall find these bytes in the memory any more. */
void tti_editor_wipe(char *bytes, int length);

/* Makes foreign bytes acceptable for one line, or for a log. Broken UTF-8 becomes '?'.
 * Returns the new length, which is never more than before. The bytes may contain zeros. */
int tti_editor_clean(const tti_editor *editor, char *bytes, int length);
/* For a text area, only its line breaks become like those that are there. */
int tti_editor_adapt(const tti_editor *editor, tti_pieces *text);
const char *tti_editor_break(const tti_editor *editor);

/* The program sets the text. The cursor goes to its end, and nothing can be undone.
 * All these return 0 or an error, and after an error nothing has changed. If there is
 * no room for all, the text is cut after a whole letter. */
int tti_editor_set(tti_editor *editor, const char *bytes, int64_t length);
/* For a text that only the program writes: adds these bytes at the end, or takes that many
 * away from the beginning. The cursor and the selection stay at their letters. A cursor
 * at the end stays at the end. */
int tti_editor_append(tti_editor *editor, const tti_pieces *fresh);
int tti_editor_drop(tti_editor *editor, int64_t length);
/* What the user types or pastes takes the place of the selection. */
int tti_editor_type(tti_editor *editor, const char *bytes, int length);
int tti_editor_paste(tti_editor *editor, const char *bytes, int length);
int tti_editor_insert(tti_editor *editor, const tti_pieces *fresh); /* without a limit */
/* Removes the selection, or everything between the cursor and this place. */
int tti_editor_remove(tti_editor *editor, int64_t to);
/* Puts the same bytes in place of all these parts of the text, as one change. They are in
 * their order and do not overlap. The cursor and the selection stay at their letters. */
int tti_editor_replace(tti_editor *editor, const tt_range *ranges, int count,
                       const tti_pieces *fresh);
/* All line breaks become \r\n or \n, as one change, and the next ones, too. */
int tti_editor_set_breaks(tti_editor *editor, int with_return);
int tti_editor_undo(tti_editor *editor);
int tti_editor_redo(tti_editor *editor);

/* What is there now is saved. */
void tti_editor_set_saved(tti_editor *editor);
int tti_editor_is_changed(const tti_editor *editor); /* since then */
/* What is there now is a new text: it is saved, and nothing can be undone. */
void tti_editor_begin(tti_editor *editor);

int64_t tti_editor_from(const tti_editor *editor); /* the selection */
int64_t tti_editor_to(const tti_editor *editor);
/* With select, the other end of the selection stays where it is. */
void tti_editor_move(tti_editor *editor, int64_t to, int select);

/* The nearest place before this one that is not inside of a letter. */
int64_t tti_editor_whole(const tti_editor *editor, int64_t at);
/* One letter, as the user sees it, or one word further. */
int64_t tti_editor_after(const tti_editor *editor, int64_t at);
int64_t tti_editor_before(const tti_editor *editor, int64_t at);
int64_t tti_editor_word_after(const tti_editor *editor, int64_t at);
int64_t tti_editor_word_before(const tti_editor *editor, int64_t at);
/* The word around this place. */
void tti_editor_select_word(tti_editor *editor, int64_t at);

#endif
