/* TwoTone Application Toolkit: the public interface.
 *
 * Only int, const char * and pointers to plain structures cross this border.
 * Windows and items are numbers greater than 0. Errors are negative numbers.
 */
#ifndef TWOTONE_H
#define TWOTONE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(__GNUC__)
#define TT_PUBLIC __attribute__((visibility("default")))
#else
#define TT_PUBLIC
#endif

#define TT_API_1 1

/* How many colours a window may use. That decides only which pictures it can show, and
 * whether its parts can have colours of their own: everything else looks the same in all
 * windows. A dialog has the colours of the window that it belongs to. TT_COLOURS_16 and
 * TT_COLOURS_256 are not built yet. */
enum {
    TT_COLOURS_FULL = 0,
    TT_COLOURS_2 = 2,
    TT_COLOURS_16 = 16,
    TT_COLOURS_256 = 256
};

enum {
    TT_EVENT_PRESS = 1,      /* item: a button or menu item was pressed */
    TT_EVENT_CLOSE = 2,      /* window: the user wants it closed. tt_close() does it */
    TT_EVENT_KEY = 3,        /* window, key, modifiers: a key that no item uses */
    TT_EVENT_WAKE = 4,       /* tt_wake() was called, once or several times */
    TT_EVENT_DESCRIPTOR = 5, /* fd: a watched descriptor has data. Read it */
    TT_EVENT_CHANGE = 6,     /* item: the user changed its value: read it with
                              * tt_value() or tt_text(). Several changes may arrive as
                              * one event. What the program does itself is not
                              * reported. Of pages, the value is the page that was
                              * opened. What tt_value() says may be newer */
    TT_EVENT_ACTIVATE = 7,   /* item: Enter was pressed in a field or on a row, and no
                              * button has that key; or a row was clicked twice */
    TT_EVENT_SORT = 8,       /* item: the user pressed the heading of a table.
                              * tt_sorted() says which column it is sorted by now */
    TT_EVENT_SIZE = 9,       /* item: a place for a picture has another size in pixels
                              * now. tt_picture_size() says which */
    TT_EVENT_ANSWER = 10,    /* item: the question that is answered, value: the answer,
                              * window: the one that the question belongs to */
    TT_EVENT_LOADED = 11,    /* item: a text area that tt_read_text() has filled, value: 0,
                              * or an error; then the area is empty */
    TT_EVENT_CURSOR = 12,    /* item: a text area. Something that tt_text_state() tells has
                              * changed: the cursor, the selection, what is possible now,
                              * whether it is saved. Once for everything that happened, also
                              * for what the program did itself */
    TT_EVENT_TAB_CLOSE = 13, /* item: a page. The user wants to close it, see tt_set_tabs() */
    TT_EVENT_TAB_NEW = 14,   /* item: pages. The user wants a new one */
    TT_EVENT_HANDED = 15,    /* item: for tt_handed(). value: how many files there are */
    TT_EVENT_PAPER = 16,     /* item: a print. The size of its pages is known, or is another one
                              * now: read it with tt_paper(), and call tt_set_pages() */
    TT_EVENT_PAGE = 17,      /* item: a print, value: a page. Draw it now, 1 is the first, and
                              * then call tt_page_done() */
    TT_EVENT_PRINTED = 18,   /* item: a print that is over. value: 1, or 0 if the user has
                              * cancelled it, or an error. tt_answer() has the words for it */
    TT_EVENT_FULLSCREEN = 19, /* window: it fills the whole screen now, value: 1, or no longer: 0.
                              * Also if the user has done it with the keys of the desktop */
    TT_EVENT_POINTER = 20,   /* item: a picture, see tt_set_pointer(). value: TT_POINTER_...,
                              * x, y: where, in pixels of the place, modifiers */
    TT_EVENT_WHEEL = 21,     /* the same, but value is how far the wheel was turned */
    TT_EVENT_WANTED = 22,    /* fd: another program wants the picture of tt_offer_picture().
                              * Write it there as a PNG file. The next tt_wait() closes this fd,
                              * so give it to a helper program, or keep a copy made with dup() */
    TT_EVENT_OFFER_OVER = 23 /* somebody has copied something else, here or in another program */
};

/* Keys are Unicode characters. Keys that are not characters have numbers above
 * the last character. */
enum {
    TT_KEY_BACKSPACE = 8,
    TT_KEY_TAB = 9,
    TT_KEY_ENTER = 13,
    TT_KEY_ESCAPE = 27,
    TT_KEY_DELETE = 127,
    TT_KEY_LEFT = 0x110001,
    TT_KEY_RIGHT,
    TT_KEY_UP,
    TT_KEY_DOWN,
    TT_KEY_HOME,
    TT_KEY_END,
    TT_KEY_PAGE_UP,
    TT_KEY_PAGE_DOWN,
    TT_KEY_INSERT,
    TT_KEY_MENU, /* opens a context menu, so a program hears of it only without one */
    TT_KEY_F1 = 0x110101 /* F2 is TT_KEY_F1 + 1, and so on to F12 */
};

enum { TT_SHIFT = 1, TT_CTRL = 2, TT_ALT = 4 };

typedef struct {
    int32_t type;        /* TT_EVENT_... */
    int32_t window;
    int32_t item;
    int32_t key;         /* Unicode character or TT_KEY_... */
    int32_t modifiers;   /* TT_SHIFT, TT_CTRL, TT_ALT, added together */
    int32_t x, y;        /* in logical units; on a picture, in pixels */
    int32_t fd;
    int32_t age;         /* see below */
    int32_t value;       /* see the events */
    int32_t reserved[6]; /* 0 */
} tt_event;              /* always 64 bytes */

/* The age says how many milliseconds ago the user did it, when tt_wait() returns
 * the event. It is -1 if that is not known: take that for old, not for new. Only
 * TT_EVENT_PRESS, TT_EVENT_CHANGE, TT_EVENT_ACTIVATE, TT_EVENT_SORT, TT_EVENT_KEY,
 * TT_EVENT_CLOSE, TT_EVENT_ANSWER, TT_EVENT_POINTER and TT_EVENT_WHEEL can have one.
 *
 * After a program was stuck, all the keys and clicks of that time arrive at once.
 * A program that moves a machine must not carry them out late. Throw away old
 * commands that start something, but never one that stops something, however old
 * it is. */

enum {
    TT_ERROR_NOT_STARTED = -1,   /* tt_init() was not called, or failed */
    TT_ERROR_VERSION = -2,       /* this library does not know that api_version */
    TT_ERROR_NO_SERVER = -3,     /* no X or Wayland server could be reached */
    TT_ERROR_SERVER_LOST = -4,   /* the connection to the server broke */
    TT_ERROR_MEMORY = -5,
    TT_ERROR_HANDLE = -6,        /* wrong or stale handle, or the wrong kind of item */
    TT_ERROR_VALUE = -7,         /* a number or text is not acceptable */
    TT_ERROR_NOT_SUPPORTED = -8, /* part of the interface, but not built yet */
    TT_ERROR_SYSTEM = -9,        /* the operating system refused something */
    TT_ERROR_STARTED = -10,      /* tt_init() was called twice */
    TT_ERROR_FULL = -11,         /* too many windows, items, entries, fonts or descriptors */
    TT_ERROR_COLOURS = -12       /* colours, or a picture in colours, for a window with two, or a
                                  * window in colours on a display that has too few */
};

/* One thread makes all calls, except tt_wake(). */
/* On X, the first text field asks the system how keys become letters. While it does, the
 * character set of the process (LC_CTYPE) is that of the user, and then the old one. */
TT_PUBLIC int tt_init(int api_version); /* TT_API_1 */
/* No other thread may call tt_wake() any more. */
TT_PUBLIC void tt_quit(void);
TT_PUBLIC const char *tt_error_text(int error);

/* Tells the desktop which program this is. Every program should do it before its
 * first tt_show(). The desktop looks for ID.desktop, and finds the name and the
 * icon there. 1 to 100 letters, digits, '-', '_' and '.', and not '-' or '.'
 * first. It counts for windows that are shown afterwards. Without it, the title
 * of the window is used, and the desktop will hardly find an icon. */
TT_PUBLIC int tt_set_application(const char *id);

/* The icon of the program: a picture like TT_PICTURE_BITS, 1 to 128 pixels wide and high.
 * 32 x 32 is a good size. It is shown in the two colours that the user has chosen, and where
 * there is room for more, enlarged two or three times, never smoothed. It is copied, and
 * counts for windows that are shown afterwards. Without it, or with NULL, it is the snail of
 * TwoTone.
 *
 * Only for X. Under Wayland a program cannot give an icon to its window: there it comes from
 * the file ID.desktop, see tt_set_application(). So a program for both needs that file, too. */
TT_PUBLIC int tt_set_icon(int width, int height, int stride, const void *bits);

/* A new window is not visible until tt_show(). The title is UTF-8. */
TT_PUBLIC int tt_window(const char *title, int colours);
TT_PUBLIC int tt_show(int window);
/* Brings a window that is open to the front, as far as the desktop allows it: it may refuse, so
 * that nobody is disturbed while typing in another program. */
TT_PUBLIC int tt_present(int window);
/* Lets a window fill the whole screen, without a title bar, or gives the screen back. Also before
 * tt_show(). Only for windows of tt_window(). The desktop decides: TT_EVENT_FULLSCREEN says when
 * it is done. TT_ERROR_NOT_SUPPORTED: this desktop cannot do it, such as twm.
 *
 * If one place for a picture is all there is to be seen then, it has no frame and no margin.
 * Where the picture ends it has the darker one of the user's two colours, usually black. Hide the
 * rest with tt_set_shown(). Menus and the line of tt_set_help() and tt_set_status() cannot be
 * hidden. */
TT_PUBLIC int tt_set_fullscreen(int window, int on);
/* 1: it does so now. 0: it does not, or not yet. */
TT_PUBLIC int tt_fullscreen(int window);
/* Closes the window and forgets all its items and waiting events. The dialogs that
 * belong to it are closed, too. */
TT_PUBLIC int tt_close(int window);

/* A window that belongs to another one and stays in front of it. While it is
 * open, the user cannot use the other one; the program goes on as always. Items,
 * tt_show() and tt_close() work as in any window. The Escape key and the close
 * box send TT_EVENT_CLOSE. The other window has to be shown first. */
TT_PUBLIC int tt_dialog(int window, const char *title);
/* The same, but the user can go on using the other window meanwhile: for searching, a palette
 * and so on. A dialog of the other window stops both of them. */
TT_PUBLIC int tt_tool_window(int window, const char *title);

/* Items stand below each other in a window. In a grid they fill it row by row;
 * all its cells have the same size. Items can lie in each other, 8 deep. Nothing
 * has a fixed position: the longest text decides how large the cells are, and a
 * larger window gives its grids and panels more room.
 *
 * Each of these returns the handle of the new item. The text is UTF-8, at most
 * 10000 bytes, and is copied. A parent is a window, a dialog, a grid, a panel, a
 * scrolled area or a page. */
TT_PUBLIC int tt_grid(int parent, int columns); /* 1 to 64 columns */
TT_PUBLIC int tt_button(int parent, const char *text);
/* A symbol on a button, beside its text or instead of it. While the window is too narrow for
 * everything, all its buttons with a symbol show only that. */
enum { TT_SYMBOL_NONE, TT_SYMBOL_PREVIOUS, TT_SYMBOL_NEXT, TT_SYMBOL_FULLSCREEN };
enum { TT_SYMBOL_BEFORE, TT_SYMBOL_AFTER, TT_SYMBOL_ALONE }; /* where it is */
TT_PUBLIC int tt_set_symbol(int button, int symbol, int place);
/* Text to read. If there is not enough room for one line, it takes several. */
TT_PUBLIC int tt_label(int parent, const char *text);
/* A line that separates what is above from what is below. */
TT_PUBLIC int tt_line(int parent);
/* A frame with a title, or without one if it is "". Items in it stand below each
 * other. A window with nothing but panels shows dots between them. */
TT_PUBLIC int tt_panel(int parent, const char *title);
/* A panel that may be lower than what is in it. Then it has a scroll bar. It scrolls only
 * up and down: its width has to be enough. */
TT_PUBLIC int tt_scroll(int parent, const char *title);
/* Several pages with tabs, of which one is open. The parent of a page is what
 * tt_pages() returned. tt_value() says which one is open; 0 is the first. */
TT_PUBLIC int tt_pages(int parent);
TT_PUBLIC int tt_page(int pages, const char *title);
/* The page with this number, as tt_value() counts them. */
TT_PUBLIC int tt_page_at(int pages, int number);
/* Removes a page and everything on it. The handles of all that are not valid any more. If it
 * was the open one, the next one opens, or else the one before. There is no event. */
TT_PUBLIC int tt_remove_page(int page);
/* Tabs for documents, which come and go while the program runs. TT_TABS_CLOSE: each one has a
 * cross. A click there, or with the middle button on the tab, only sends TT_EVENT_TAB_CLOSE,
 * and the program decides. TT_TABS_NEW: a + behind the last one, for TT_EVENT_TAB_NEW.
 * TT_TABS_HIDE_ONE: with a single page there is no row. With any of them long titles are
 * shortened, and arrows appear when there are too many tabs. If such pages are all that a window
 * holds, they fill it, and so does a text area, list, table, log or picture that is all that a
 * page holds. 0: ordinary tabs again. */
enum { TT_TABS_CLOSE = 1, TT_TABS_NEW = 2, TT_TABS_HIDE_ONE = 4 };
TT_PUBLIC int tt_set_tabs(int pages, int flags);
/* A box with a text beside it, that can be ticked: value 1 or 0. */
TT_PUBLIC int tt_check(int parent, const char *text);
/* Several options, of which the user can choose one. They stand in 1 to 64 columns.
 * tt_add() adds them. The value is the number of the chosen one, or -1 for none. */
TT_PUBLIC int tt_options(int parent, int columns);
/* The same, but only the chosen one is seen until the user opens the list. There, the text
 * in column 1 stands at the right of the entry: see tt_set_cell(). */
TT_PUBLIC int tt_dropdown(int parent);
/* A handle that the user moves between two values. tt_set_range() says which. Beside
 * the handle, a click moves it by a tenth: it does not jump there. */
TT_PUBLIC int tt_slider(int parent);
/* How much is done. If the end is not known, set the value to -1 each time when some
 * more is done: then a block moves a little. */
TT_PUBLIC int tt_progress(int parent);
/* A number in large letters, at the right. Only the program changes it. */
TT_PUBLIC int tt_display(int parent, const char *text);

/* Rows of text, of which the user can choose one, or several after tt_set_multiple().
 * tt_add() adds them. Both have a scroll bar when they need one, and take the room that
 * is left over. They keep a copy of all texts. What is too long for its place ends with
 * dots. For the size of the window at the beginning, their texts count; after that they
 * never make a window larger. If a table, a log or a picture is all that a panel holds,
 * it fills the panel and has no frame of its own. */
TT_PUBLIC int tt_list(int parent);
TT_PUBLIC int tt_table(int parent, int columns); /* 1 to 64 columns */
/* Lines of text that the program adds at the end with tt_add(). When there are more than
 * this many (1 to 100000), or more than 1,000,000 bytes, the oldest ones go. It moves on
 * with each new line, unless the user has scrolled back to read. The user can select and
 * copy. */
TT_PUBLIC int tt_log(int parent, int lines);
/* A place for a picture. It is empty until tt_set_picture(). It needs no room by itself:
 * use tt_set_size() or tt_weight(). You can add one item to it, for instance a grid with
 * buttons. That lies on the picture, at the bottom in the middle, and is as large as it needs
 * to be. A second one is TT_ERROR_FULL. */
TT_PUBLIC int tt_picture(int parent);
/* The menu bar of a window appears with its first menu. In a menu, tt_line() makes a
 * separator, and tt_check() an item that can be ticked. */
TT_PUBLIC int tt_menu(int window, const char *title);
TT_PUBLIC int tt_menu_item(int menu, const char *text);
/* A row that opens another menu beside it. Its handle is used like that of a menu. A menu can
 * hold submenus three levels deep; TT_ERROR_FULL after that. */
TT_PUBLIC int tt_submenu(int menu, const char *text);
/* A menu for one item, or for a whole window. It opens where the user presses the right
 * button, or holds a finger for a moment and then lifts it, and with the Menu key or
 * Shift and F10. In a list or a table, the row there is chosen first; where there is none
 * that can be chosen, the chosen one stays. What lies in the item belongs to it, unless it
 * has a menu of its own. One for each item. */
TT_PUBLIC int tt_context_menu(int item);

/* Explains an item, or a whole window, in one line at the bottom of the window. That line
 * is there as soon as something in the window has such a text. It shows the text of what
 * the user is at, and if that has none, of what it lies in. Also for menu items. At most
 * 1000 bytes. */
TT_PUBLIC int tt_set_help(int item, const char *text);
/* What the program has to say all the time, in the same line: "Line 1, column 1". The notice
 * stands at the right on black, for what the user must not miss, or is "". The line is
 * there after the first call, also if both are "". While there is an explanation, it covers
 * the text, but not the notice. At most 1000 bytes each. */
TT_PUBLIC int tt_set_status(int window, const char *text, const char *notice);

/* The item covers several cells of its grid. */
TT_PUBLIC int tt_span(int item, int columns, int rows);
/* Which share of the space that is left over goes to the column and the row of
 * this item: 0 to 100 each. With the first weight in a grid, also with 0, its
 * columns and rows stop having all the same size: each is as large as its own
 * items demand, and what is left over is shared by weight. In a window or a panel
 * only the rows count. An item over several cells gives its weight to the last. */
TT_PUBLIC int tt_weight(int item, int columns, int rows);
/* In a grid: the item goes away while the window is too narrow for everything, and comes
 * back when there is room. When a window opens, there is. A grid with such an item has
 * columns and rows of their own sizes, as with tt_weight(). */
TT_PUBLIC int tt_set_optional(int item, int optional);
/* 0 hides an item with all that is in it, and 1 shows it again. While it is hidden, it takes
 * no room, and neither the pointer nor a key reaches it. The others do not change their
 * places in the grid. In one where all cells have the same size, the cell stays empty. Not for
 * windows, pages and menus. */
TT_PUBLIC int tt_set_shown(int item, int shown);
/* The least size, in logical units, if it should be larger than the item needs. Of
 * a window it is the size it opens with, so it has no effect after tt_show(), and the
 * user can make the window smaller. Use it for scrolled areas. These take about 140 for the
 * height by themselves, and can also be lower, down to half of that. A button knows its size
 * better. 0: as needed. */
TT_PUBLIC int tt_set_size(int item, int width, int height);
/* How large a window is now, for tt_set_size() at the next start. 0 and 0 as long
 * as it has no size. In fullscreen it is that of the screen: do not remember that one. */
TT_PUBLIC int tt_window_size(int window, int *width, int *height);
/* Of a window, this is the title. A number takes only tt_set_value(). */
TT_PUBLIC int tt_set_text(int item, const char *text);

/* Options, drop-down lists, lists and tables: adds an entry. Returns its number; the
 * first one is 0. There can be 1,000,000. Of a table, this is the text in the first
 * column. A log has no numbers: there it returns 0. */
TT_PUBLIC int tt_add(int item, const char *text);
/* After this there are no entries, and none is chosen. */
TT_PUBLIC int tt_clear(int item);
/* Takes one entry away. Those after it get a number that is one less. If it was the chosen
 * one, none is, but the keyboard stays at that place. */
TT_PUBLIC int tt_remove(int item, int entry);
TT_PUBLIC int tt_count(int item); /* also how many pages there are */
/* An entry that is not enabled can be seen, but not chosen by the user. */
TT_PUBLIC int tt_set_entry_enabled(int item, int entry, int enabled);
/* Lists only: this entry is a title for those below it. The user cannot choose it. */
TT_PUBLIC int tt_set_entry_heading(int item, int entry, int heading);
/* Drop-down lists only: a line above this entry, where another group of them begins. */
TT_PUBLIC int tt_set_entry_line(int item, int entry, int line);
/* Options only: a field, a number, a drop-down list or a button stands behind this option, and
 * no longer in a cell of its own, as in "( ) At [22:30]". It has to be in the same grid as the
 * options. There can be one of them for all options together. */
TT_PUBLIC int tt_set_entry_item(int options, int entry, int item);
/* A number of your own for an entry, such as the one in your database. It stays with the
 * entry when others are removed. It is 0 until you set it. */
TT_PUBLIC int tt_set_tag(int item, int entry, int tag);
TT_PUBLIC int tt_tag(int item, int entry, int *tag);
/* The texts of an entry. All but tables have only column 0, and drop-down lists 0 and 1.
 * tt_cell() copies the text in the same way as tt_text(). */
TT_PUBLIC int tt_set_cell(int item, int entry, int column, const char *text);
TT_PUBLIC int tt_cell(int item, int entry, int column, char *buffer, int size);

/* Tables: the heading of a column. If no column has one, there is no line for them. flags
 * are added together. Without one of the last three, the user cannot sort by it. With the
 * keyboard: from the first row Up to the headings, Left and Right, and Space or Enter. A
 * column that has become wider for a long text stays so until tt_clear(). */
enum {
    TT_COLUMN_RIGHT = 1,       /* the texts stand at the right, as numbers should */
    TT_COLUMN_SORT_TEXT = 2,   /* pressing the heading sorts by text */
    TT_COLUMN_SORT_NUMBER = 4, /* or by the numbers that the texts begin with */
    TT_COLUMN_SORT_OWN = 8     /* or the program does it, after TT_EVENT_SORT */
};
TT_PUBLIC int tt_set_column(int table, int column, const char *heading, int flags);
/* Sorting changes only the places. An entry keeps its number, so that the number can be
 * its place in your own data. The table stays sorted when entries are added or changed.
 * Texts are sorted as the user's language has it (LC_COLLATE in the environment). Your
 * program need not call setlocale() for that, and the toolkit does not do it either. Where
 * the system does not know the language, letters with accents stand with their plain ones.
 * Column -1 puts them back as they were added. tt_sorted() returns the column. */
TT_PUBLIC int tt_sort(int table, int column, int descending);
TT_PUBLIC int tt_sorted(int table, int *descending);
/* Lists, and tables that are not sorted by text or number: shows the entries in the order
 * of these numbers. There have to be as many as there are entries, each one once. */
TT_PUBLIC int tt_set_order(int item, const int *entries, int count);
/* Which of two names of files comes first, for your own sorting: less than 0 if it is a, more
 * than 0 if it is b, and 0 only if both are the same. As the user's language has it, but with
 * the numbers in them by their value: photo2 comes before photo10. The file window has the same
 * order. UTF-8; NULL is an empty name. */
TT_PUBLIC int tt_compare_names(const char *a, const char *b);

/* Lists and tables: with the arrow keys the user only looks around. A row is chosen with
 * Enter, Space or a click. For lists where choosing already does something. If several
 * rows can be chosen, Enter chooses only the one, Space one more, and Shift works as in
 * other lists. */
TT_PUBLIC int tt_set_careful(int item, int careful);
/* Lists and tables: the user can choose several rows, with Ctrl and Shift as usual.
 * tt_value() is then one of them, and tt_set_value() chooses only that one. */
TT_PUBLIC int tt_set_multiple(int item, int multiple);
TT_PUBLIC int tt_set_selected(int item, int entry, int selected);
TT_PUBLIC int tt_selected(int item, int entry); /* 1, 0, or an error */

/* Shows a picture in this place, in the middle. Nothing is converted and nothing is
 * scaled: what is too large is cut off. So ask tt_picture_size() first how many real
 * pixels the place has, and make the picture of that size. TT_EVENT_SIZE comes when the
 * place has got its first size, after tt_show(), and with each other one. A hidden place has
 * the size that it had last, so a picture can also be changed then.
 *
 * stride is how many bytes there are from one row of the picture to the next. The
 * pixels are copied. NULL takes the picture away; the other numbers are 0 then. */
enum {
    TT_PICTURE_BITS = 1, /* a bit for each pixel, 1 is ink: black, or what the user has
                          * chosen for it. The highest bit of a byte is at the left, as in
                          * the files that are called PBM */
    TT_PICTURE_RGB = 2,  /* 32 bits, a uint32_t, for each pixel: 0xRRGGBB. The highest 8
                          * mean nothing and should be 0. Only in a window with
                          * TT_COLOURS_FULL */
    TT_PICTURE_PHOTO = 3 /* like TT_PICTURE_BITS, but 1 is the darker one of both colours. A
                          * photograph would be a negative in white on black otherwise. A
                          * drawing or a letter should not be one of these */
};
TT_PUBLIC int tt_set_picture(int item, int format, int width, int height, int stride,
                             const void *pixels);
TT_PUBLIC int tt_picture_size(int item, int *width, int *height);
/* Puts a picture on the clipboard, for other programs: see tt_copy_text(). It need not be one
 * that is shown, and the colours of the windows do not matter. Others get it as a PNG file, in
 * which the 1 of TT_PICTURE_BITS and TT_PICTURE_PHOTO is black. In colours, it needs 3 bytes of
 * memory for each pixel until something else is copied. */
TT_PUBLIC int tt_copy_picture(int format, int width, int height, int stride, const void *pixels);
/* The same for a large picture, which need not be in the memory: only says that there is one.
 * Each time another program wants it, TT_EVENT_WANTED comes, and only then it is made.
 * TT_EVENT_OFFER_OVER says that nobody will ask any more. After an error nothing is offered,
 * and that event does not come. */
TT_PUBLIC int tt_offer_picture(void);

/* The program hears of the pointer on this picture from now on, or no longer. x and y are pixels
 * of the place, from its upper left corner, and can be outside of it while the button is down.
 * Moves that wait one after the other become one, and so do turns of the wheel, added up.
 *
 * Moves and the wheel are also told over an item that lies on the picture, unless the wheel scrolls
 * that item. Nothing is told while a menu or a dialog is open. The right button opens the context
 * menu as everywhere, and so does a long press that stays in its place. */
enum {
    TT_POINTER_MOVE = 1,   /* it has moved, and no press is going on */
    TT_POINTER_PRESS = 2,  /* the left button, or a finger, went down */
    TT_POINTER_DRAG = 3,   /* it has moved since, and is still down */
    TT_POINTER_RELEASE = 4 /* the end of every press, also if something has come between, such as
                            * a menu. Not if the picture is removed, its window closed, or after
                            * tt_set_pointer(picture, 0) */
};
enum { TT_WHEEL_NOTCH = 60 }; /* one step of a wheel, down. Up is -60, and two fingers send less */
TT_PUBLIC int tt_set_pointer(int picture, int on);

/* Sliders and numbers: the least and the greatest value, and what one key press adds.
 * Progress bars: the least is 0, and the step has no meaning. Without this call, it is
 * 0 to 100 in steps of 1. A value outside is moved to the nearest one inside. */
TT_PUBLIC int tt_set_range(int item, int least, int most, int step);
/* The value of pages (the open one), checkboxes, options, drop-down lists, lists, tables
 * (the chosen entry, or -1), sliders, numbers and progress bars. TT_ERROR_VALUE if the
 * item cannot have it. When the user changes it, TT_EVENT_CHANGE comes. A program that
 * does not agree sets it back. Setting the value that is there already changes nothing,
 * not even a number that the user is typing. */
TT_PUBLIC int tt_set_value(int item, int value);
TT_PUBLIC int tt_value(int item, int *value);

/* Text that the user writes. A field has one line and holds 10,000 bytes, an area has
 * many, and holds as much as there is memory. What is too long for a field is cut when
 * the user pastes it; that is not meant to stay. An area always has a scroll bar, and takes
 * room like a scrolled area. In this version it always breaks lines at words.
 * text can be "".
 *
 * An area keeps every byte. Control characters and bytes that are not UTF-8 are shown as a
 * box. A line ends with a line feed, or with a carriage return and a line feed; what the
 * user types and pastes gets the kind that most lines have.
 *
 * While one of them has the keyboard, letters go into it and not to the buttons that
 * have them as keys. Function keys, Escape, and keys with TT_CTRL or TT_ALT still reach
 * buttons, except those for editing: Ctrl with A, C, V, X, Y and Z, and with the keys
 * that move the cursor. Enter does, too, except in an area. */
TT_PUBLIC int tt_field(int parent, const char *text);
TT_PUBLIC int tt_area(int parent, const char *text);
/* Fills an area with a file, from where the descriptor stands to its end. It returns at
 * once, and the program goes on; what is there already is shown, but the user cannot
 * change it yet. You can close the descriptor. TT_EVENT_LOADED comes when all is there, or
 * when it failed: TT_ERROR_MEMORY, or TT_ERROR_SYSTEM if the file cannot be read, for
 * instance because it is a folder. Before that event, do not save what is in the area: it
 * is not all of the file. tt_set_text() and another tt_read_text() stop the reading, and
 * then no event comes for it. */
TT_PUBLIC int tt_read_text(int area, int fd);

/* Places in a text area are counted in bytes from the start, and lines and columns from 1.
 * A line ends with a line break, not where the area breaks it on the screen. */

/* What a user can do with a text. */
enum {
    TT_EDIT_UNDO = 1,
    TT_EDIT_REDO = 2,
    TT_EDIT_CUT = 4,
    TT_EDIT_COPY = 8,
    TT_EDIT_PASTE = 16,
    TT_EDIT_DELETE = 32, /* the selection */
    TT_EDIT_SELECT_ALL = 64
};
/* How a line ends. */
enum { TT_LINES_LF = 1, TT_LINES_CRLF = 2 };

typedef struct {
    int64_t length;       /* bytes */
    int64_t cursor;
    int64_t from, to;     /* the selection. Both are the cursor if nothing is selected */
    int64_t line, column; /* of the cursor. A column is a letter, a tab, too */
    int64_t lines;
    int64_t invalid;      /* bytes that are not UTF-8; they are shown as boxes */
    int32_t possible;     /* TT_EDIT_UNDO and so on, added together */
    int32_t changed;      /* 1 if the text is not what tt_set_saved() knows */
    int32_t line_ending;  /* what Enter writes: TT_LINES_LF or TT_LINES_CRLF */
    int32_t mixed;        /* 1 if some lines end in the other way */
    int32_t loading;      /* 1 until TT_EVENT_LOADED */
    int32_t reserved[7];  /* 0 */
} tt_text_info;
/* While a large text is still being looked through in the background, column and invalid can
 * be -1: not known yet. TT_EVENT_CURSOR comes when they are. */
TT_PUBLIC int tt_text_state(int area, tt_text_info *info);
/* Copies so many bytes from this place on, and returns how many there were, or an error. For
 * saving and searching in large texts, one part after the other. No 0 is added, and the end
 * can be in the middle of a letter. */
TT_PUBLIC int tt_text_part(int area, int64_t from, void *buffer, int size);
/* Selects what is between the two places, and puts the cursor at the second one; from can be
 * the larger one. With the same place twice, it only moves the cursor. The area scrolls
 * until the cursor can be seen. */
TT_PUBLIC int tt_select(int area, int64_t from, int64_t to);
/* Puts the cursor at the start of this line. After the last one, it goes to that. */
TT_PUBLIC int tt_go_to_line(int area, int64_t line);
/* Puts text in place of each of these parts. The user can undo all of it in one step. The
 * parts have to be in their order, and must not overlap: otherwise it is TT_ERROR_VALUE, and
 * nothing has changed. An empty part only puts the text in. The cursor and the selection
 * stay at their letters. */
typedef struct {
    int64_t from, to;
} tt_range;
TT_PUBLIC int tt_replace(int area, const tt_range *ranges, int count, const char *text);
/* Does the same as the user's keys, for a menu of the program: one of TT_EDIT_UNDO and so on.
 * For fields and numbers, too. If it is not possible now, nothing happens. A paste comes
 * later, with TT_EVENT_CHANGE. A number that does not have the keyboard takes the change at
 * once; if it is no number then, the old one comes back. */
TT_PUBLIC int tt_edit(int item, int command);
/* Puts a text of the program on the clipboard, as if the user had copied it: UTF-8, of any
 * length, but not empty. Do it only when the user asks for it, with a key or a click. Otherwise
 * the desktop may refuse it: that is TT_ERROR_SYSTEM on X, but Wayland does not say so. It is
 * there for others as long as the program runs, or until somebody else copies something. */
TT_PUBLIC int tt_copy_text(const char *text);
/* The text that is there now is saved. After tt_set_text() and tt_read_text() it is, too.
 * If the user goes back to it with Undo, it counts as unchanged again. */
TT_PUBLIC int tt_set_saved(int area);
/* Without it, a line is one row, and the area can be scrolled to the side. At first it is on:
 * long lines are broken at words. */
TT_PUBLIC int tt_set_wrap(int area, int wrap);
/* TT_LINES_LF or TT_LINES_CRLF: all lines end so now, as one step for Undo, and all that
 * follow. */
TT_PUBLIC int tt_set_line_ending(int area, int ending);
/* The height of a row in logical units, 8 to 200. 0: what suits the font. */
TT_PUBLIC int tt_set_line_height(int area, int height);
/* A field that shows only dots. Nothing in it can be copied. When the text changes, the
 * old one is overwritten in the memory. With the eye at its end, or with Ctrl and E, the
 * user can look at it. The dots come back when the user goes elsewhere. */
TT_PUBLIC int tt_password(int parent);
/* A number with a button on each side for one step down and up. places (0 to 9) is how
 * many digits stand after the comma. All values are whole numbers of the last place:
 * with 1 place, 195 is shown as 19,5, or as 19.5, as the user's language has it. For
 * the limits, see tt_set_range(). What the user types counts when it is finished: with
 * Enter, or when the user goes elsewhere. So the program never gets a 1 on the way to
 * 195, and never a value outside of the limits. Escape brings the old number back.
 * Ctrl with the arrows up and down does what the buttons do, and so does the wheel while the
 * number has the keyboard. */
TT_PUBLIC int tt_number(int parent, int places);
/* Numbers only: this stands behind the number, inside the frame, such as "%". The user does
 * not have to type it. "" is none. */
TT_PUBLIC int tt_set_unit(int item, const char *unit);
/* Numbers only: 0 takes the two buttons away. The keys and the wheel
 * still work. */
TT_PUBLIC int tt_set_number_buttons(int item, int shown);
/* Copies the text of a field, an area, or of anything else that has one. Returns how
 * many bytes it has, without the 0 at its end. If size is not greater than that, only
 * as many whole letters are copied as fit. With size 0, buffer can be NULL. TT_ERROR_FULL
 * for more than 2 GB. An area read from a file can have zeros in its text. Of a number,
 * it is what stands there now, also while the user is still typing it. */
TT_PUBLIC int tt_text(int item, char *buffer, int size);
/* The user can select and copy, but not change it. For fields, numbers and areas. */
TT_PUBLIC int tt_set_read_only(int item, int read_only);
/* Fields only: shows that the text is not acceptable. The program decides that. */
TT_PUBLIC int tt_set_valid(int item, int valid);
/* Fields only: this is shown while the field is empty. */
TT_PUBLIC int tt_set_hint(int item, const char *hint);

/* For everything that the user can press or change, and for pages. */
TT_PUBLIC int tt_set_enabled(int item, int enabled);
/* The keyboard goes to this item, for instance to the first field of a dialog before it
 * is shown. TT_ERROR_VALUE if it cannot have it: a label, a disabled button, or
 * something on a page that is not open. */
TT_PUBLIC int tt_set_focus(int item);
/* For buttons, checkboxes and menu items: this key presses the item. An item can have up
 * to 4 keys; a menu shows the first. Upper and lower case of a Latin letter are the same
 * key. Shift only counts for letters together with TT_CTRL or TT_ALT, and for keys that
 * are not characters. Key 0 takes all keys away.
 *
 * A key does nothing to an item that the user cannot reach: disabled, on a page that is
 * not open, or behind a dialog. Then the program gets TT_EVENT_KEY instead. So a stop
 * button with a key belongs outside of all pages. In a dialog, Enter presses the button
 * that has the frame, and only otherwise the one that has Enter as its key. */
TT_PUBLIC int tt_set_key(int item, int key, int modifiers);
/* Everything has two colours, ink and paper. They are black on white, or what the user has
 * chosen for all programs: a program cannot ask for others.
 *
 * But in a window with TT_COLOURS_FULL, a single part can have its own two, for the text and
 * for what is behind it, such as a red button that stops something. Each is 0xRRGGBB. The
 * frame around it stays as it is. A button that is pressed, or a row that is chosen, has
 * both the other way round; a stop button has them so at rest that background is what is
 * seen most. A disabled part gives its colours up as long as it is disabled.
 *
 * In a progress bar, background is the colour of what is done, and the rest stays paper. The
 * paper can be light or dark, so take a colour that is seen on both. If it is the same as the
 * paper, the bar is drawn with ink.
 *
 * TT_COLOUR_OF_USER twice takes them away again. TT_ERROR_COLOURS in a window with two
 * colours, and TT_ERROR_VALUE for the same colour twice.
 *
 * For buttons, labels, displays, fields, text areas, logs, lists, tables, drop-down lists and
 * progress bars. Never let a colour alone say something: not everybody can see it. */
enum { TT_COLOUR_OF_USER = -1 };
TT_PUBLIC int tt_set_colours(int item, int background, int text);
/* For buttons only. A stop button is filled with ink at rest, so that it is found at once.
 * A click on it and its key, if that is Escape or a function key, count the first time, also
 * while a menu is open or a number is being typed: with other buttons, that only closes the
 * menu or takes the number back. All other keys may be needed by what has the keyboard, for
 * instance letters, Space and Enter in a field.
 * It is not an emergency stop: that is a switch on the machine, which cuts the
 * power and works without any software. Do not call a button that. */
TT_PUBLIC int tt_set_stop(int item, int stop);
/* For buttons, labels and text areas. The size is the height of a line. "" is the bundled font, in
 * size 16 or 32. Any other name is a font of the system, such as "sans" or
 * "Liberation Sans:bold", in size 8 to 200. If the system does not have it, the
 * nearest one is taken: `fc-match NAME:scalable=true:color=false` shows which. A
 * letter that the font does not have is shown as a box.
 *
 * "exact:FAMILY:STYLE", such as "exact:DejaVu Sans Mono:Bold", is this font and no other. That
 * is what tt_ask_font() gives you. If the system does not have it any more, or cannot use it,
 * the bundled font is taken in the size that is nearest, and the result is 1. The errors:
 * TT_ERROR_NOT_SUPPORTED: this system or this build of the library has no system
 * fonts. TT_ERROR_SYSTEM: the font cannot be used, for instance because it has
 * only coloured pictures. TT_ERROR_FULL: 64 fonts are in use already. */
TT_PUBLIC int tt_set_font(int item, const char *name, int size);

/* Shows a box with these texts above the window, until the user closes it. The
 * program hears nothing of that. The window has to be shown already. */
TT_PUBLIC int tt_about(int window, const char *product, const char *version,
                       const char *notice);

/* These ask the user something and return at once, with the handle of the question. It
 * stands in front of the window as a dialog does; the program goes on. The answer comes
 * as TT_EVENT_ANSWER, once. The question closes by itself at the next tt_wait(), so read
 * tt_answer() before that. tt_close() takes a question back: then no answer comes. Keys
 * that nobody uses still arrive as TT_EVENT_KEY, with the question as the window.
 *
 * tt_ask() shows a text and one to three buttons, from left to right; those that are not
 * needed are NULL. The value is 1, 2 or 3 for the button, or 0 if the user closed the
 * question or pressed Escape. The last button has the keyboard: put there what does no
 * harm, or what is most likely meant. Write on it what it does: "Save", not "Yes". At most
 * 1000 bytes on each. */
TT_PUBLIC int tt_ask(int window, const char *title, const char *text, const char *first,
                     const char *second, const char *third);
/* Asks for one line. text is what stands there at first. The value is 1 or 0, and
 * tt_answer() has the line. */
TT_PUBLIC int tt_ask_line(int window, const char *title, const char *text);
/* Asks for a file. The value is 1 or 0, and tt_answer() has the whole path. The bytes of
 * a path are those of the system: they need not be UTF-8.
 *
 * start is where to begin. If it ends with '/', it is a folder, and otherwise the last
 * part is the name of a file. NULL, or only a name: the folder of the last answer, or the
 * user's own. filters has one line for each entry of a list, such as
 * "G-code (*.nc *.gcode)\nAll files (*)"; the first counts at first. NULL: all files.
 *
 * TT_FILE_SAVE asks before a file is replaced. But another program can make one of that
 * name a moment later. In each of them, the user can make new folders. */
enum { TT_FILE_OPEN = 1, TT_FILE_SAVE = 2, TT_FILE_FOLDER = 3 };
TT_PUBLIC int tt_ask_file(int window, int what, const char *title, const char *start,
                          const char *filters);
/* Lets the user choose a font: with a sample. name and size
 * are what is used now, as for tt_set_font(). The answer is TT_EVENT_ANSWER: its value is the
 * size, or 0 if the user has cancelled, and tt_answer() gives the name. Both go into
 * tt_set_font() as they are, also after your program has saved them and runs again. "" and 16 or
 * 32 is the bundled font. Where there are no system fonts, only that one is offered.
 *
 * TT_FONT_SAME_WIDTH: at first, only fonts are shown whose letters all have the same width. The
 * user can change that. */
enum { TT_FONT_SAME_WIDTH = 1 };
TT_PUBLIC int tt_ask_font(int window, const char *title, const char *name, int size, int flags);
/* Copies the answer in the same way as tt_text(). */
TT_PUBLIC int tt_answer(int question, char *buffer, int size);
/* Another folder in the list of places, after those of the user. Until tt_quit(). */
TT_PUBLIC int tt_add_place(const char *folder);

/* Moves a file, a folder or a link to the trash of the desktop: that of the user, or the one on
 * the same disk. File managers show it there. Nothing is ever deleted or replaced. After an
 * error, it is still where it was. TT_ERROR_SYSTEM: errno says why, for instance because the
 * folder cannot be written to, or because this disk can have no trash. TT_ERROR_VALUE: it is in
 * the trash already.
 *
 * entry gets what tt_take_back() needs, or it is NULL. With a size of 4096, every usual path
 * fits. TT_ERROR_FULL: it does not fit, and the file was not moved. After an error it is "". */
TT_PUBLIC int tt_trash(const char *path, char *entry, int size);
/* Brings it back to where it was. TT_ERROR_SYSTEM: errno says why, and it stays in the trash.
 * EEXIST: something else has that name now. ENOENT: the folder is gone, or it is no longer in
 * the trash. EACCES: the folder cannot be written to. EACCES or ENOTDIR: others
 * could have changed what is in this trash. */
TT_PUBLIC int tt_take_back(const char *entry);

/* For a program of which one copy is enough, for each user and each display. Call this after
 * tt_init(), with a name for the program (letters, digits, '-', '_', '.'; at most 64) and the
 * files that it was started with; there may be none.
 *
 * 1: another copy has them now. Call tt_quit() and end. 0: go on, and open them yourself. From
 * then on, this copy gets TT_EVENT_HANDED when the program is started again. It is also 0 if
 * the other copy does not answer within a second. Then there are two.
 *
 * With wait, a 1 only comes when the other copy has called tt_handed_done(), or has ended. */
TT_PUBLIC int tt_hand_over(const char *program, const char *const *files, int count, int wait);
/* After TT_EVENT_HANDED: copies the path of a file, 0 is the first, and returns how many bytes
 * it has, without the 0 at its end. They are whole paths, that begin with '/'. If size is not
 * greater than that, the buffer is empty. tt_present() then brings your window to the front. */
TT_PUBLIC int tt_handed(int item, int number, char *buffer, int size);
/* These files are not needed any more: whoever waits can go on. Always call this. */
TT_PUBLIC int tt_handed_done(int item);

/* Lets the user print something. It returns at once, with a handle for this print, and the
 * program goes on. name is what is printed, such as the name of a file. TT_PRINT_SELECTION:
 * something is selected, so the user can choose to print only that. The rest are three events:
 *
 * 1. TT_EVENT_PAPER: tt_paper() says how much room there is on a page. Work out how many pages
 *    that makes, and tell it with tt_set_pages(). It can come again, when the user takes another
 *    paper. TT_ERROR_NOT_SUPPORTED: this library was built without printing, see
 *    twotone_options.h.
 * 2. TT_EVENT_PAGE: draw the page with this number, and call tt_page_done(). The same page can be
 *    asked for several times, in any order: to look at it, and to print it.
 * 3. TT_EVENT_PRINTED: it is over. tt_answer() says where it went, or what has failed. The handle
 *    is valid until the next tt_wait(). tt_close() takes a print back: then no event comes. */
enum { TT_PRINT_SELECTION = 1 };
TT_PUBLIC int tt_print(int window, const char *name, int flags);
typedef struct {
    int32_t width, height;           /* of the room on a page, in the usual units, see below */
    int32_t real_width, real_height; /* in thousandths of a millimetre */
    int32_t selection;               /* 1: the user wants only what is selected */
    int32_t reserved[11];            /* 0 */
} tt_paper_info;
TT_PUBLIC int tt_paper(int print, tt_paper_info *info);
/* How many pages there are, and which one the user sees at the moment, or 0. -1 pages: not known
 * yet. Then pages are asked for until you say how many there are. If one is asked for that does
 * not exist, call this first, and then tt_page_done() without having drawn anything. */
TT_PUBLIC int tt_set_pages(int print, int count, int current);
TT_PUBLIC int tt_page_done(int print);

/* Drawing. The first parameter is what to draw on: a print, between TT_EVENT_PAGE and
 * tt_page_done(). At other times, it is TT_ERROR_VALUE.
 *
 * 0, 0 is the upper left corner, and y goes down. What is outside of the area is not seen. The
 * usual units are those of a window, so that a text of size 16 is about as large on paper as it
 * is there: 96 of them are an inch.
 *
 * The area, the font and the colour hold until you change them. Each page begins with what you
 * have set while no page was being drawn, for instance after TT_EVENT_PAPER. */

/* From here on, the area is so many of your own units wide and high, for instance 200000 and
 * 100000 for a drawing in thousandths of a millimetre. Nothing gets distorted: if the area has
 * another shape, some of it stays free at the right or at the bottom. All numbers are in these
 * units then, also the size of a font. With real_width and real_height, everything has its true
 * size. 0, 0: the usual units again. */
TT_PUBLIC int tt_draw_area(int on, int width, int height);
/* As for tt_set_font(), but the bundled font has every size, too, and so has any other: 1 to
 * 1000000. Without this call it is the bundled one in size 16. 1: that exact font is not there,
 * and the bundled one is used. */
TT_PUBLIC int tt_draw_font(int on, const char *name, int size);
/* 0xRRGGBB, for all that follows. It is black at first. TT_ERROR_COLOURS for others than black
 * and white, if the window has only two colours. */
TT_PUBLIC int tt_draw_colour(int on, int colour);
/* One line of text. x, y is the upper left corner of the line, not of the letters, and the next
 * one stands a size further down. length is how many bytes of the text are taken, but never more
 * than up to the 0 at its end; -1: all of it. At most 1000000 are possible. A tab goes to the next
 * place that is a multiple of 8 spaces from x. Line breaks are not for this function: like
 * everything that is no letter, they are shown as a box. */
TT_PUBLIC int tt_draw_text(int on, int x, int y, const char *text, int length);
/* How wide it will be. You can also ask while no page is being drawn. */
TT_PUBLIC int tt_draw_width(int on, const char *text, int length);
/* How many bytes of the text fit into this width: up to a space, if there is one, and at least
 * one letter. Draw them, go on behind them, and a long line is broken into rows. */
TT_PUBLIC int tt_draw_fitting(int on, const char *text, int length, int width);
/* The width is that of the line, whose ends are round. 0: as thin as it can still be seen. */
TT_PUBLIC int tt_draw_line(int on, int x1, int y1, int x2, int y2, int width);
/* line is the width of its line, which lies inside. 0: as thin as it can still be seen.
 * TT_DRAW_FILLED: no line, the whole box has the colour. */
enum { TT_DRAW_FILLED = -1 };
TT_PUBLIC int tt_draw_box(int on, int x, int y, int width, int height, int line);
/* A picture of any size, which is made to fit into this box. The rest is as for
 * tt_set_picture(). In a picture with two colours, only the ink is drawn. */
TT_PUBLIC int tt_draw_picture(int on, int x, int y, int width, int height, int format,
                              int pixels_wide, int pixels_high, int stride, const void *pixels);

/* Draws what changed, then waits for an event.
 * Returns 1 with an event, 0 when the time is over, or an error.
 * -1 waits for ever, 0 does not wait. On Wayland, while a large text is on its way to or from
 * another program, each call may work on that for about 10 milliseconds. */
TT_PUBLIC int tt_wait(tt_event *event, int timeout_ms);
/* Makes tt_wait() return TT_EVENT_WAKE. May be called from any thread and from
 * a signal handler. Several calls may arrive as one event. */
TT_PUBLIC int tt_wake(void);
/* Reports TT_EVENT_DESCRIPTOR while this descriptor has data. If it was closed
 * without tt_unwatch(), that is reported once and it is forgotten. */
TT_PUBLIC int tt_watch(int fd);
TT_PUBLIC int tt_unwatch(int fd);

/* For programs with their own event loop: writes at most `most` descriptors
 * and returns how many there are. Wait until one can be read, then call
 * tt_wait() with a timeout of 0 until it returns 0, and only then sleep again.
 * Read docs/event-loops.md first. */
TT_PUBLIC int tt_descriptors(int *descriptors, int most);

#ifdef __cplusplus
}
#endif

#endif
