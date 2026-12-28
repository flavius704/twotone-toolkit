/* Windows and everything in them live in one table. A handle names a place in
 * the table and how often that place was used, so an old handle is noticed. */
#ifndef TTI_ITEM_H
#define TTI_ITEM_H

enum { TTI_WINDOW = 1 };

typedef struct {
    int kind;       /* 0: this place is free */
    int generation;
    int window;     /* place in tti_windows */
    char *text;     /* never NULL while the place is in use */
} tti_item;

/* The table moves when it grows: do not keep a pointer while adding items. */
extern tti_item *tti_items;
extern int tti_item_count;

/* Returns a place in the table, or an error. */
int tti_item_add(int kind, int window, const char *text);
/* Forgets every item of a window. */
void tti_items_forget(int window);
void tti_items_forget_all(void);

int tti_item_handle(int item);
/* The place for a handle, or TT_ERROR_HANDLE. */
int tti_item_find(int handle);

enum { TTI_TEXT_MOST = 10000, TTI_TITLE_MOST = 1000 }; /* bytes */
int tti_text_acceptable(const char *text, int most);
char *tti_text_copy(const char *text);

#endif
