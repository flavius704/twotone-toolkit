/* Windows and everything in them live in one table. A handle names a place in
 * the table and how often that place was used, so an old handle is noticed. */
#ifndef TTI_ITEM_H
#define TTI_ITEM_H

#include "colours.h"
#include "entries.h"
#include "font.h"
#include "picture.h"

enum {
    TTI_WINDOW = 1,
    TTI_GRID,
    TTI_BUTTON,
    TTI_DISPLAY,
    TTI_LABEL,
    TTI_SIGN, /* "!" in a black square: only in our own questions */
    TTI_LINE,
    TTI_CHECK,
    TTI_OPTIONS,
    TTI_DROPDOWN,
    TTI_SLIDER,
    TTI_PROGRESS,
    TTI_FIELD,
    TTI_NUMBER,
    TTI_AREA,
    TTI_LOG,
    TTI_LIST,
    TTI_TABLE,
    TTI_PICTURE,
    TTI_PANEL,
    TTI_SCROLL, /* a panel that can be smaller than what is in it */
    TTI_PAGES,
    TTI_PAGE,
    TTI_MENU_TITLE,
    TTI_CONTEXT, /* a menu that belongs to an item, and is seen only while it is open */
    TTI_SUBMENU, /* a row of a menu, and itself a menu */
    TTI_MENU_ENTRY,
    TTI_MENU_LINE
};

enum { TTI_KEYS_MOST = 4, TTI_COLUMNS_MOST = 64, TTI_DEPTH_MOST = 8 };

typedef struct {
    int kind;       /* 0: this place is free */
    int generation;
    int window;     /* place in tti_windows */
    char *text;     /* never NULL while the place is in use; of a field, the hint */

    /* Places in the table, or -1. Children keep the order they were made in. */
    int parent, first, last, next;

    int columns, rows;           /* of a grid; it counts the rows itself */
    int span_columns, span_rows; /* in a grid */
    int column, row;
    int weighted, weight_columns, weight_rows; /* tt_weight() */
    int own_sizes;                             /* of a grid: an item in it is weighted */
    int wish_width, wish_height;               /* tt_set_size() */
    int need_width, need_height;
    tti_rect rect; /* in its window; of a menu entry, in the open menu */
    tti_rect view; /* the part of the window where it can be seen */

    int value;              /* see tt_set_value() */
    int least, most, step;  /* of a slider, a progress bar or a number */
    int cursor;             /* of options and rows: where the keyboard is */
    int block;              /* of a progress bar without an end: how often it moved */
    tti_entries *entries;   /* of options, a drop-down list, a list or a table, or NULL */
    struct tti_image *image; /* of a place for a picture, or NULL */
    struct tti_field *field; /* of everything with a text cursor, or NULL */
    int has_bar;               /* of a scrolled area or an open list, and these: */
    int has_bar_below;         /* of a text area without word wrap */
    int64_t offset, content;   /* in logical units, from the top */
    int seen;
    int open_width;            /* of an open list: its window can be narrower than the field */

    const tti_font *font;
    int disabled, stop, centred;
    int symbol, symbol_place; /* of a button: tt_set_symbol() */
    int is_plain;   /* a number without the two buttons */
    int beside, beside_entry; /* of options: a handle, what stands behind one of them */
    int stands_behind;        /* and of that item: the options, a handle; or 0 */
    int ticks;      /* a menu entry that can be ticked: then it has a value, 0 or 1 */
    int has_colours;  /* tt_set_colours(), and these: */
    tti_pair colours; /* of the text and of what is behind it */
    int belongs_to; /* of a context menu: the item that the user points at */
    int edits;      /* it is of the menu that fields have by themselves; see edit_menu.c */
    int tabs;       /* of pages: tt_set_tabs(); then offset is how far the row has moved, and: */
    int tab_shown;  /* the page that was brought into view last, a handle */
    int tabs_width; /* the room there was at that time */
    int optional;   /* it goes away when the window is too narrow */
    int hidden;     /* tt_set_shown(): the program has put it away */
    int has_pointer; /* of a picture: tt_set_pointer() */
    char *help;     /* for the line at the bottom of the window, or NULL */
    struct {
        int key, modifiers;
    } keys[TTI_KEYS_MOST]; /* unused ones are 0 */
} tti_item;

/* The table moves when it grows: do not keep a pointer while adding items. */
extern tti_item *tti_items;
extern int tti_item_count;

/* Returns a place in the table, or an error. parent is -1 for a window. */
int tti_item_add(int kind, int window, int parent, const char *text, int columns);
/* The next item of the same window, parents before their children; -1 at the
 * end. Start with the item of the window. */
int tti_item_after(int item);
/* The same, but leaves out what lies on closed pages. */
int tti_item_after_open(int item);
/* A menu, which has no place among the other items of its window. */
int tti_item_is_menu(int kind);
/* A menu or something in it. */
int tti_item_is_of_menu(int kind);
int tti_item_is_row_of_menu(int kind); /* entries, submenus and lines */
/* Can the program put items into this kind? */
int tti_item_holds_items(int kind);
/* Forgets an item, everything in it, and the menus that belong to any of it. */
void tti_item_remove(int item);
/* A page by its number, or -1. */
int tti_item_page(int pages, int number);
/* Forgets every item of a window. */
void tti_items_forget(int window);
void tti_items_forget_all(void);

int tti_item_handle(int item);
/* The place for a handle, or TT_ERROR_HANDLE. */
int tti_item_find(int handle);

enum { TTI_TEXT_MOST = 10000, TTI_TITLE_MOST = 1000 }; /* bytes */
int tti_text_acceptable(const char *text, int most);
char *tti_text_copy(const char *text); /* NULL if there is no memory */
/* Puts a copy there instead of the old text. 0, or an error; then the old one stays. */
int tti_text_replace(char **place, const char *text);
/* Servers want valid UTF-8 in titles: anything else becomes '?'. */
void tti_text_repair(char *text);

#endif
