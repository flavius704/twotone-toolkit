/* The texts of a drop-down list, of options, of a list or a table. They lie one after the
 * other in one piece of memory: there can be thousands. An entry of a table has several
 * texts, one for each column.
 *
 * An entry keeps its number when the user sorts the table. Only its place changes. */
#ifndef TTI_ENTRIES_H
#define TTI_ENTRIES_H

#include <stdint.h>

typedef struct {
    int tag; /* means something to the program only */
    unsigned char disabled, selected;
    unsigned char heading; /* of a list: only a title for those below. Always disabled */
} tti_entry;

typedef struct {
    char *heading;    /* NULL: none */
    int flags;        /* TT_COLUMN_... */
    int widest;       /* of the texts, in the normal font, logical units */
    int start, width; /* where it is now, from the left */
} tti_column;

typedef struct tti_entries {
    tti_entry *table;
    int count, room;
    int columns;
    tti_column *headings; /* one for each column */
    int *starts;          /* of each text in the bytes, or -1 if it is empty */
    char *bytes;
    int used, size;
    int lost; /* that many of the used bytes belong to no text any more */

    int *order;  /* the entry at each place, and */
    int *places; /* the place of each entry; NULL: as they were added */
    int sorted, descending; /* the column, or -1 */
    int is_stale; /* to be sorted before anybody looks */

    /* Of lists and tables: */
    int careful;  /* the arrow keys choose nothing: see tt_set_careful() */
    int multiple; /* several can be chosen: see selected. Otherwise it is the value */
    int anchor;   /* where Shift counts from, or -1 */
    int wanted;   /* scroll to this one as soon as it is known where it is, or -1 */
    int at_heading; /* the column whose heading the keys mean now, or -1: the rows */
} tti_entries;

enum { TTI_ENTRIES_MOST = 1000000 };

tti_entries *tti_entries_new(int columns); /* NULL if there is no memory */
void tti_entries_free(tti_entries *entries); /* NULL is allowed */
/* The number of the new entry, or an error. The first one is 0. */
int tti_entries_add(tti_entries *entries, const char *text);
/* 0, or an error; after one, nothing has changed. */
int tti_entries_set(tti_entries *entries, int number, int column, const char *text);
const char *tti_entries_text(const tti_entries *entries, int number, int column);
/* Those after it get a number that is one less. */
void tti_entries_remove(tti_entries *entries, int number);
void tti_entries_clear(tti_entries *entries);

/* ---- The order that is shown ---- */

int tti_entries_at(const tti_entries *entries, int place);
int tti_entries_place(const tti_entries *entries, int number);
/* The program's own order. 0, or an error if not each entry is there once. */
int tti_entries_arrange(tti_entries *entries, const int *numbers);
/* Sorted by this column from now on; -1: as they were added. If the program sorts by it,
 * the order stays as it is until tti_entries_arrange(). */
void tti_entries_sort(tti_entries *entries, int column, int descending);
/* Sorts if it has to be done. */
void tti_entries_settle(tti_entries *entries);

/* Like strcmp(). Letters with accents stand with their plain ones, and capitals with the
 * small ones; only if all is the same otherwise, that counts, too. */
int tti_compare_texts(const char *a, const char *b);
/* A small letter without its accent. */
int32_t tti_plain_letter(int32_t letter);
/* The numbers at the beginning, with comma or point. What is no number comes last. */
int tti_compare_numbers(const char *a, const char *b);

#endif
