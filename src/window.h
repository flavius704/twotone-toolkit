/* Windows: their pictures, what changed in them, and sending it. */
#ifndef TTI_WINDOW_H
#define TTI_WINDOW_H

#include "carrier.h"
#include "picture.h"

typedef struct {
    int kind;  /* TTI_NORMAL...; 0: this place is free */
    int item;  /* place in tti_items; of a menu, the menu */
    int owner; /* place in tti_windows, or -1 */
    int open;  /* the server knows it */
    int own_title;          /* we draw a title bar now */
    int has_no_title;       /* the server draws none: then we do, but not in fullscreen */
    int is_fullscreen;      /* as the server says */
    int wants_fullscreen;   /* from the beginning; only for a window that is not open yet */
    int ours;   /* the About box: nothing for the program to change or hear of */
    int number; /* grows with each window that is opened */

    tti_picture picture;
    int width, height;             /* logical units, as seen */
    int least_width, least_height; /* logical units */
    int first_width, first_height; /* when it was opened */
    int wanted_width, wanted_height, wanted_scale; /* the server's last word, pixels */

    tti_rect changed; /* to be drawn, logical units */
    tti_rect unsent;  /* drawn but not sent, pixels */
    int seen;         /* the server has asked for a picture */
    int blocked;      /* the server is not ready for the next one */

    int arrange;          /* items changed: work out the layout again */
    int focus;            /* the item that Tab goes on from, or -1 */
    int focus_shown;      /* only when the keyboard is used */
    int has_keyboard;     /* what the user types arrives here: only then a cursor is shown */
    int colours;          /* TT_COLOURS_... */
    int coloured;         /* how many items may have colours of their own */
    int has_bottom_line;  /* tt_set_help() or tt_set_status() was used */
    char *status;         /* what stands there without an explanation, or NULL */
    char *notice;         /* and at its right, on black */
    const char *explained; /* the text that was drawn there last */
    int hovered;          /* what the pointer is over, if there is that line; or -1 */
    int can_be_narrow;    /* tt_set_optional() or tt_set_symbol() was used */
    int is_narrow;        /* those items are not there now, and those texts neither */
    int placed_x, placed_y; /* of a menu: where it is in its owner, logical units */
} tti_window;

extern tti_window tti_windows[TTI_WINDOWS_MOST];

/* The place in tti_windows for the handle of a window of the program, or an error. */
int tti_window_find(int handle);

/* What tt_set_application() was told, or "". */
enum { TTI_APPLICATION_MOST = 100 };
extern char tti_application[TTI_APPLICATION_MOST + 1];

/* Returns a place in tti_windows, or TT_ERROR_FULL. */
int tti_window_add(int kind, int owner);
int tti_window_open(int window, tti_rect anchor);
/* Closes it and the windows it owns, and forgets their items and events. */
void tti_window_close(int window);

void tti_window_changed(int window, tti_rect rect);
void tti_window_changed_all(int window);
/* The line at the bottom has another text, or is there from now on. */
void tti_window_bottom_line(int window);
/* Something changed that decides about sizes. The layout is worked out in the
 * next update, once, however many items were added. */
void tti_window_arrange(int window);
/* Does it now, if it has to be done. */
void tti_window_settle(int window);

/* The part inside our own title bar and frame, if there are any. */
tti_rect tti_window_inside(const tti_window *window);

/* Draws and sends everything that changed. 0, or an error. */
int tti_windows_update(void);
/* The size in logical units, 0 and 0 as long as there is none. */
void tti_window_size(int window, int *width, int *height);
/* Would tti_windows_update() do something? */
int tti_windows_waiting(void);

#endif
