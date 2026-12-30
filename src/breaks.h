/* Where the rows of a text area begin.
 *
 * A list of all rows would need more memory than many texts. So the text is divided into
 * parts of about 64 KB, and each one only knows how many rows it has. A part always begins
 * with a row: nearly always after a line break. In a line that is longer than 32 KB, a part
 * can begin in the middle of it, and the row before that ends early. That is why a change
 * never reaches further than its own part, and why the end of any text can be shown without
 * looking at the rest.
 *
 * A part that nobody has looked at yet has a number of rows that is only guessed.
 *
 * Without word wrap a row is a line, however long, and goes through as many parts as it
 * needs. Then all rows are known at once, but not how wide they are. */
#ifndef TTI_BREAKS_H
#define TTI_BREAKS_H

#include "editor.h"
#include "font.h"

typedef struct {
    int length;  /* bytes, never more than TTI_VIEW_MOST */
    int feeds;   /* line breaks */
    int returns; /* those with \r */
    int rows;    /* that begin in it. Without word wrap: its line breaks */
    int is_known; /* what is above for word wrap, and what is below without */
    int first, last, widest; /* how wide the text before the first and after the last break
                              * is, and the widest line between them. All of it is first if
                              * there is none */
    int is_read;
    int letters; /* only of use if the part has no line break */
    int invalid; /* bytes that are not UTF-8 */
} tti_part;

typedef struct {
    tti_part *parts; /* at least one, after the first tti_breaks_set() */
    int count, room;
    int unknown;     /* parts */
    int next;        /* none before this one is unknown */
    int64_t rows;    /* all of them */
    const tti_font *font;
    int width;       /* that the rows were broken for */
    int is_unbroken; /* without word wrap */
    int is_log;      /* nobody asks how many lines and letters it has, so they are not counted */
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
    int start;         /* in the part */
    int64_t length;    /* bytes, without the line break */
    int64_t next;      /* where the next row begins, from the start of this part. -1: in the
                        * next part, or without word wrap, nowhere */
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
/* Only for a log: before the editor takes away so many bytes at the start, which end with a line break. All
 * rows behind them stay as they are. Returns how many rows go. */
int64_t tti_breaks_drop(tti_breaks *breaks, const tti_editor *editor, int64_t length);
/* Now for this width. With word wrap, nothing is known then. */
void tti_breaks_fit(tti_breaks *breaks, int width);
/* Now with this font, and with word wrap or without. */
void tti_breaks_look(tti_breaks *breaks, const tti_font *font, int is_unbroken);
/* Guesses the rows of the parts that are not known, from those that are. */
void tti_breaks_guess(tti_breaks *breaks);
/* Looks through this part. Returns how many more there are than was thought. */
int tti_breaks_count(tti_breaks *breaks, const tti_editor *editor, int part);

int64_t tti_breaks_before(const tti_breaks *breaks, int part); /* rows */
int tti_breaks_part_at(const tti_breaks *breaks, int64_t at);
int tti_breaks_part_of(const tti_breaks *breaks, int64_t row);

/* The row with this place, or with this number. Its part has to be known. */
tti_row tti_row_at(tti_breaks *breaks, const tti_editor *editor, int64_t at);
tti_row tti_row_numbered(tti_breaks *breaks, const tti_editor *editor, int64_t number);
/* The row after it, if there is one. */
int tti_row_next(const tti_breaks *breaks, const tti_editor *editor, tti_row *row);

/* How far from the start of its row this place is, and the place that is nearest to x. If
 * the result says so, x is where that place really is. */
int64_t tti_row_x(tti_breaks *breaks, const tti_editor *editor, const tti_row *row, int64_t at);
int64_t tti_row_place(tti_breaks *breaks, const tti_editor *editor, const tti_row *row,
                      int64_t *x);
/* The widest line, as far as they are known. Only without word wrap. */
int64_t tti_breaks_widest(const tti_breaks *breaks);

/* Lines, which end only where the text has a line break. The first one is 0. */
int64_t tti_breaks_lines(const tti_breaks *breaks);
int64_t tti_breaks_line_at(const tti_breaks *breaks, const tti_editor *editor, int64_t at,
                           int64_t *start);
int64_t tti_breaks_line_start(const tti_breaks *breaks, const tti_editor *editor, int64_t line);
/* The letters between two places of a line. -1 if they have not been counted yet. */
int64_t tti_breaks_letters(const tti_breaks *breaks, const tti_editor *editor, int64_t from,
                           int64_t to);
int64_t tti_breaks_invalid(const tti_breaks *breaks); /* -1: not known yet */
int64_t tti_breaks_returns(const tti_breaks *breaks);

#endif
