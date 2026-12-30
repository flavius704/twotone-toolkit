/* Where the rows of a text area begin.
 *
 * A list of all rows would need more memory than many texts. So the text is divided into
 * parts of about 64 KB, and each one only knows how many rows it has. A part always begins
 * with a row: nearly always after a line break. In a line that is longer than 32 KB, a part
 * can begin in the middle of it, and the row before that ends early. That is why a change
 * never reaches further than its own part, and why the end of any text can be shown without
 * looking at the rest.
 *
 * A part that nobody has looked at yet has a number of rows that is only guessed. */
#ifndef TTI_BREAKS_H
#define TTI_BREAKS_H

#include "editor.h"

typedef struct {
    int length; /* bytes, never more than TTI_VIEW_MOST */
    int rows;
    int is_known;
} tti_part;

typedef struct {
    tti_part *parts; /* at least one, after the first tti_breaks_set() */
    int count, room;
    int unknown;     /* parts */
    int next;        /* none before this one is unknown */
    int64_t rows;    /* all of them */
    int width;       /* that the rows were broken for */
    /* A row that begins after a line break or with its part. The next search often comes from
     * near it, and so does the next change. */
    struct {
        int part;
        int64_t part_at;
        int start, row; /* in the part */
    } near;
} tti_breaks;

typedef struct {
    int part;
    int64_t part_at;   /* where its part begins */
    int start, length; /* in the part, and bytes without the line break */
    int next;          /* where the next row begins in this part, or -1 */
    int64_t number;
} tti_row;

void tti_breaks_free(tti_breaks *breaks);
/* The text is another one. 0, or an error; then the old parts stay. */
int tti_breaks_set(tti_breaks *breaks, const tti_editor *editor);
/* Room for a change that adds so many bytes. 0, or an error. */
int tti_breaks_reserve(tti_breaks *breaks, int64_t added);
/* After the last change of the editor. There has to be room for it. Returns how many parts
 * are new now, and which is the first of them. */
int tti_breaks_change(tti_breaks *breaks, const tti_editor *editor, int *first_new);
/* Before the editor takes away so many bytes at the start, which end with a line break. All
 * rows behind them stay as they are. Returns how many rows go. */
int64_t tti_breaks_drop(tti_breaks *breaks, const tti_editor *editor, int64_t length);
/* Now for this width. Nothing is known then. */
void tti_breaks_fit(tti_breaks *breaks, int width);
/* Guesses the rows of the parts that are not known, from those that are. */
void tti_breaks_guess(tti_breaks *breaks);
/* Counts the rows of this part. Returns how many more there are than was thought. */
int tti_breaks_count(tti_breaks *breaks, const tti_editor *editor, int part);

int64_t tti_breaks_before(const tti_breaks *breaks, int part); /* rows */
int tti_breaks_part_at(const tti_breaks *breaks, int64_t at);
int tti_breaks_part_of(const tti_breaks *breaks, int64_t row);

/* The row with this place, or with this number. Its part has to be known. */
tti_row tti_row_at(tti_breaks *breaks, const tti_editor *editor, int64_t at);
tti_row tti_row_numbered(tti_breaks *breaks, const tti_editor *editor, int64_t number);
/* The row after it, if there is one. */
int tti_row_next(const tti_breaks *breaks, const tti_editor *editor, tti_row *row);

#endif
