/* What each kind of item looks like in each of its states. */
#ifndef TTI_PAINT_H
#define TTI_PAINT_H

#include "picture.h"

enum {
    TTI_PRESSED = 1,  /* or selected */
    TTI_DISABLED = 2,
    TTI_FOCUSED = 4,
    TTI_STOP = 8,
    TTI_OPEN = 16, /* a tab */
    TTI_CHOSEN = 32, /* ticked; or the chosen row while the focus is elsewhere */
    TTI_WRONG = 64,
    TTI_READ_ONLY = 128,
    TTI_UPWARDS = 256,   /* the heading of a column: sorted by it, the least first */
    TTI_DOWNWARDS = 512,
    TTI_WITH_EYE = 1024, /* a password: a button at its end shows it */
    TTI_REVEALED = 2048, /* and it is shown now */
    TTI_WITH_LINE = 4096, /* above an entry of a drop-down list */
    TTI_DOCUMENT = 4096  /* a tab that the user can open and close */
};

void tti_paint_button(tti_picture *picture, tti_rect rect, const tti_font *font,
                      const char *text, int state);
/* The same with a TT_SYMBOL_..., in front of the text or after it. "" is the symbol alone. */
void tti_paint_symbol_button(tti_picture *picture, tti_rect rect, const tti_font *font,
                             const char *text, int symbol, int is_after, int state);
int tti_symbol_width(int symbol);
/* As many lines as the width of rect demands. */
void tti_paint_label(tti_picture *picture, tti_rect rect, const tti_font *font,
                     const char *text, int centred);
int tti_label_width(const tti_font *font, const char *text, int most);
int tti_label_height(const tti_font *font, const char *text, int width, int centred);
/* The line that separates, in the middle of rect. */
void tti_paint_line(tti_picture *picture, tti_rect rect);

/* What a window shows between its panels. */
void tti_paint_ground(tti_picture *picture, tti_rect rect);
/* rect is all of it, with the shadow. "" is a panel without a title bar. */
void tti_paint_panel(tti_picture *picture, tti_rect rect, const char *title);
/* rect ends where the page starts. Paint the open tab last, after the panel of
 * the page: it covers the line.
 * right is the free room behind the text: TTI_TAB_PADDING, or more for a cross.
 * The tab of a document fills rect, whether it is open or not. */
void tti_paint_tab(tti_picture *picture, tti_rect rect, const char *text, int right, int state);
/* In the middle of a tab's right end; a + behind the last tab; and an arrow at an end of the
 * row, which is only seen if there is more on that side. */
void tti_paint_cross(tti_picture *picture, tti_rect rect, int is_pressed);
void tti_paint_plus(tti_picture *picture, tti_rect rect, int is_pressed);
void tti_paint_tabs_arrow(tti_picture *picture, tti_rect rect, int is_left, int is_pressed,
                          int is_seen);

/* A scroll bar: which part of the content is seen. */
typedef struct {
    int64_t offset;
    int seen;
    int64_t all;
    int sideways; /* the bar lies: up and above are at the left */
} tti_scrolled;
enum { TTI_NOWHERE, TTI_ARROW_UP, TTI_ARROW_DOWN, TTI_ABOVE, TTI_BELOW, TTI_HANDLE };
/* pressed is one of the arrows, or TTI_NOWHERE. */
void tti_paint_scroll_bar(tti_picture *picture, tti_rect rect, tti_scrolled scrolled,
                          int pressed);
tti_rect tti_scroll_handle(tti_rect rect, tti_scrolled scrolled);
int tti_scroll_bar_at(tti_rect rect, tti_scrolled scrolled, int x, int y);
void tti_paint_display(tti_picture *picture, tti_rect rect, const char *text);

void tti_paint_check(tti_picture *picture, tti_rect rect, const char *text, int state);
void tti_paint_option(tti_picture *picture, tti_rect rect, const char *text, int state);
void tti_paint_dropdown(tti_picture *picture, tti_rect rect, const char *text, int state);
/* The heading of a column. side is TTI_AT_LEFT or TTI_AT_RIGHT. */
void tti_paint_heading(tti_picture *picture, tti_rect rect, const char *text, int side,
                       int state);
/* A title among the rows of a list. The line separates it from what is above. */
void tti_paint_section(tti_picture *picture, tti_rect rect, const char *text, int has_line);
/* One row of a list. */
void tti_paint_row(tti_picture *picture, tti_rect rect, const char *text, int state);
/* One entry of an open drop-down list, with another text at its right, or "". */
void tti_paint_choice(tti_picture *picture, tti_rect rect, const char *text, const char *note,
                      int state);

/* A number between two others. */
typedef struct {
    int least, most, value;
} tti_measure;
void tti_paint_slider(tti_picture *picture, tti_rect rect, tti_measure measure, int state);
tti_rect tti_slider_handle(tti_rect rect, tti_measure measure);
/* The value at this place, as if the middle of the handle were there. */
int tti_slider_value(tti_rect rect, tti_measure measure, int x);
/* step says where the block is if value is -1: then the end is not known. */
void tti_paint_progress(tti_picture *picture, tti_rect rect, tti_measure measure, int step);
/* The part of it that is filled. */
tti_rect tti_progress_done(tti_rect rect, tti_measure measure, int step);

/* One line of a text that can be edited. Places are bytes from its beginning. */
typedef struct {
    const tti_font *font;
    const char *text;
    int length;
    int from, to;  /* the selection */
    int cursor;    /* or -1 */
    int secret;    /* shows dots instead of letters */
} tti_edited;
/* The text begins at x; only what is in rect is drawn. */
void tti_paint_edited(tti_picture *picture, tti_rect rect, int x, const tti_edited *line);
int tti_edited_width(const tti_font *font, const char *text, int length, int secret);
/* The place between two letters that is nearest to x. */
int tti_edited_place(const tti_font *font, const char *text, int length, int secret, int x);
/* One row of an area, which begins at start: how many bytes it has without its line break,
 * and where the next one begins, or -1 if these bytes end first. A space may stick out:
 * nobody sees it. A word that is too long for a row is broken. Before a window has a size,
 * there is no room, and only line breaks count. */
int tti_edited_row(const tti_font *font, const char *text, int length, int start, int room,
                   int *next);

/* What the title of a panel takes, with the edges beside it. */
int tti_title_width(const char *title);

/* A small drawing: '#' is a logical pixel. The rows end with a 0. */
void tti_paint_drawing(tti_picture *picture, int x, int y, const char *const *rows, int count,
                       int colour);

enum { TTI_CUT_LEFT = 1, TTI_CUT_RIGHT = 2 }; /* the text goes on there */
/* The frame of a field, and the marks. TTI_WRONG shows that the text is not valid. */
void tti_paint_field(tti_picture *picture, tti_rect rect, int cut, int state);
/* Where its text is. */
tti_rect tti_field_room(tti_rect rect, int cut, int state);
void tti_paint_small_button(tti_picture *picture, tti_rect rect, const char *text, int state);

/* The frame that shows where the keyboard is, around everything but buttons. */
void tti_paint_ring(tti_picture *picture, tti_rect rect);
/* The same inside of something that has no room around it. */
void tti_paint_inner_ring(tti_picture *picture, tti_rect rect);
/* Paper with a frame, dotted if it is disabled, none if it is read only, and the ring. */
void tti_paint_box(tti_picture *picture, tti_rect rect, int state);
/* Whole letters in the middle of the height. If they do not all fit, three dots say
 * so: "100" cut to "10" would be another number. */
enum { TTI_AT_LEFT, TTI_IN_MIDDLE, TTI_AT_RIGHT };
void tti_paint_text(tti_picture *picture, tti_rect rect, const tti_font *font, const char *text,
                    int side, int colour);
/* A row with an arrow to the side. */
void tti_paint_submenu(tti_picture *picture, tti_rect rect, const char *text, int indent,
                       int state);
void tti_paint_arrow(tti_picture *picture, tti_rect box, int down, int colour);

/* The bar with its line below. rect.height is the bar without the line. */
void tti_paint_title_bar(tti_picture *picture, tti_rect rect, const char *title,
                         int close_state);
tti_rect tti_title_close_box(tti_rect bar);
void tti_paint_menu_bar(tti_picture *picture, tti_rect rect);
void tti_paint_menu_title(tti_picture *picture, tti_rect rect, const char *text, int state);

/* A menu that is open: rect is the whole of it, with the shadow. */
void tti_paint_menu(tti_picture *picture, tti_rect rect);
void tti_paint_menu_entry(tti_picture *picture, tti_rect rect, const char *text,
                          const char *shortcut, int indent, int state);
/* The dots between two entries. */
void tti_paint_menu_line(tti_picture *picture, tti_rect rect);
/* A black square with a letter, beside a question. */
void tti_paint_sign(tti_picture *picture, tti_rect rect, const char *sign);
/* The line at the bottom of a window that explains something. */
void tti_paint_help(tti_picture *picture, tti_rect rect, const char *text, const char *notice);

#endif
