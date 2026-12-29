/* A text that the user edits: what is in it, the cursor, the selection and undo.
 * Knows nothing of windows and fonts.
 *
 * The text is always valid UTF-8 without control characters, except line feeds and
 * tabs where several lines are allowed. Places in it are counted in bytes, and never
 * lie inside of a letter as the user sees it. */
#ifndef TTI_EDITOR_H
#define TTI_EDITOR_H

/* How to take back a change: these bytes were at this place instead of the new ones. */
typedef struct {
    int at, added;
    char *removed;
    int length;
} tti_change;

enum { TTI_CHANGES_MOST = 100 };

typedef struct {
    tti_change *changes; /* TTI_CHANGES_MOST of them, or NULL before the first */
    int count;
} tti_changes;

typedef struct {
    char *bytes; /* NULL while empty; otherwise it ends with a zero */
    int length, room;
    int most;     /* bytes */
    int one_line;
    int secret;   /* a password: overwritten when forgotten, and nothing is undone */
    int cursor;
    int mark;     /* the other end of the selection */
    tti_changes done, undone;
    int is_typing; /* the next letter belongs to the last change */

    int changes;    /* how many there were, for noticing one */
    /* The last one: from here to there everything is new, and what follows moved. */
    int changed_at, changed_to, changed_by;
} tti_editor;

const char *tti_editor_text(const tti_editor *editor); /* never NULL */
void tti_editor_free(tti_editor *editor);
/* Nobody shall find these bytes in the memory any more. */
void tti_editor_wipe(char *bytes, int length);

/* Makes foreign bytes acceptable. Broken UTF-8 becomes '?'. Returns the new length,
 * which is never more than before. The bytes may contain zeros. */
int tti_editor_clean(const tti_editor *editor, char *bytes, int length);

/* The program sets the text. The cursor goes to its end, and nothing can be undone.
 * All these return 0 or an error, and after an error nothing has changed. If there is
 * no room for all, the text is cut after a whole letter. */
int tti_editor_set(tti_editor *editor, const char *bytes, int length);
/* For a text that only the program writes: adds these bytes at the end, or takes that many
 * away from the beginning. The cursor and the selection stay at their letters. A cursor
 * at the end stays at the end. */
int tti_editor_append(tti_editor *editor, const char *bytes, int length);
void tti_editor_drop(tti_editor *editor, int length);
/* What the user types or pastes takes the place of the selection. */
int tti_editor_type(tti_editor *editor, const char *bytes, int length);
int tti_editor_paste(tti_editor *editor, const char *bytes, int length);
/* Removes the selection, or everything between the cursor and this place. */
int tti_editor_remove(tti_editor *editor, int to);
int tti_editor_undo(tti_editor *editor);
int tti_editor_redo(tti_editor *editor);

int tti_editor_from(const tti_editor *editor); /* the selection */
int tti_editor_to(const tti_editor *editor);
/* With select, the other end of the selection stays where it is. */
void tti_editor_move(tti_editor *editor, int to, int select);

/* One letter, as the user sees it, or one word further. */
int tti_editor_after(const tti_editor *editor, int at);
int tti_editor_before(const tti_editor *editor, int at);
int tti_editor_word_after(const tti_editor *editor, int at);
int tti_editor_word_before(const tti_editor *editor, int at);
/* The word around this place. */
void tti_editor_select_word(tti_editor *editor, int at);

#endif
