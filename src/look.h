/* The look: every number that decides what TT/AT looks like, in one place.
 *
 * All values are in logical units, which are pixels at 1x. They come from the
 * CSS in docs/style-reference.html, except where a comment says otherwise. */
#ifndef TTI_LOOK_H
#define TTI_LOOK_H

enum {
    /* Colours are numbers, so that more of them fit in later. */
    TTI_PAPER = 0,
    TTI_INK = 1,

    TTI_BORDER = 2,
    TTI_BUTTON_SHADOW = 2,
    TTI_WINDOW_SHADOW = 3, /* only menus: the server draws the edge of windows */

    /* Dotted lines are squares of 2 x 2 with a gap of 2 between them. */
    TTI_DOT = 2,
    TTI_DOT_STEP = 4,

    TTI_FOCUS_DISTANCE = 3, /* from the edge of an item to its focus line */
    /* How far an item paints outside its rectangle: the focus line. */
    TTI_REACH = TTI_FOCUS_DISTANCE + TTI_DOT,

    TTI_BUTTON_HEIGHT = 44,
    TTI_BUTTON_PADDING = 12,
    TTI_BUTTON_WIDTH_LEAST = 60, /* the smallest buttons in the reference */

    /* The reference has no such item: our own numbers. */
    TTI_DISPLAY_HEIGHT = 54,
    TTI_DISPLAY_PADDING = 12,
    TTI_DISPLAY_LETTERS = 14, /* the least room: -0.00000000001 */

    TTI_GAP = 12,     /* between items */
    TTI_MARGIN = 14,  /* between items and the edge of the window */

    TTI_TITLE_HEIGHT = 26, /* and a line of TTI_BORDER below */
    TTI_TITLE_PADDING = 14,
    TTI_CHECKER = 2, /* the size of the squares in the title bar */

    TTI_MENU_BAR_HEIGHT = 32, /* and a line of TTI_BORDER below: 34 together */
    TTI_MENU_BAR_START = 4,
    TTI_MENU_PADDING = 12,
    /* 40 is the least height for a finger. */
    TTI_MENU_ENTRY_HEIGHT = 40,
    TTI_MENU_SHORTCUT_GAP = 32,

    TTI_CORNER_ROWS = 5,
    TTI_INNER_CORNER_ROWS = 3
};

/* Round corners: how many pixels are missing at each side of the first rows.
 * A radius of 5 outside; inside the border 3 remain. */
#define TTI_CORNER {3, 1, 1, 0, 0}
#define TTI_INNER_CORNER {1, 0, 0}

#endif
