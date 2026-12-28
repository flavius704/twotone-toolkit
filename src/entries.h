/* The texts of a drop-down list, of options and so on. They lie one after the
 * other in one piece of memory: a list can have thousands. */
#ifndef TTI_ENTRIES_H
#define TTI_ENTRIES_H

typedef struct {
    int start; /* in the bytes */
    int disabled;
} tti_entry;

typedef struct tti_entries {
    tti_entry *table;
    int count, room;
    char *bytes;
    int used, size;
    int widest; /* in the normal font, logical units */
} tti_entries;

enum { TTI_ENTRIES_MOST = 1000000 };

/* The number of the new entry, or an error. The first one is 0. */
int tti_entries_add(tti_entries *entries, const char *text);
const char *tti_entries_text(const tti_entries *entries, int number);
void tti_entries_clear(tti_entries *entries);
void tti_entries_free(tti_entries *entries); /* NULL is allowed */

#endif
