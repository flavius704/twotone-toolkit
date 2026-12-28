/* The look: every number that decides what TT/AT looks like, in one place.
 *
 * All values are in logical units, which are pixels at 1x. They come from the
 * design drawing, except where a comment says otherwise. */
#ifndef TTI_LOOK_H
#define TTI_LOOK_H

enum {
    /* Colours are numbers, so that more of them fit in later. */
    TTI_PAPER = 0,
    TTI_INK = 1,

    TTI_BORDER = 2,
    TTI_BUTTON_SHADOW = 2,
    TTI_WINDOW_SHADOW = 3, /* only menus: the server draws the edge of windows */

    /* A dotted border means "disabled" and nothing else. It is made of squares
     * of 2 x 2 with a gap of 2 between them. */
    TTI_DOT = 2,
    TTI_DOT_STEP = 4,

    /* Keyboard focus is a solid frame around the item and its shadow. */
    TTI_FOCUS_GAP = 2,
    TTI_FOCUS_LINE = 2,
    /* How far an item paints outside its rectangle: to the focus frame. */
    TTI_REACH = TTI_BUTTON_SHADOW + TTI_FOCUS_GAP + TTI_FOCUS_LINE,

    /* The white line inside the edge of a black button at rest. */
    TTI_STOP_LINE = 1,

    TTI_BUTTON_HEIGHT = 44,
    TTI_BUTTON_PADDING = 12,
    TTI_BUTTON_PADDING_ABOVE = 6, /* ours, for letters higher than the usual 32 */
    TTI_BUTTON_WIDTH_LEAST = 60, /* like the arrow buttons in the reference */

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
    TTI_MENU_BAR_START = 4, /* ours: the reference starts at 12, with an icon */
    TTI_MENU_PADDING = 12,
    /* 40 is the least height for a finger. */
    TTI_MENU_ENTRY_HEIGHT = 40,
    TTI_MENU_SHORTCUT_GAP = 32,

    TTI_LABEL_PADDING = 4, /* above and below the text */
    TTI_LABEL_WIDTH_MOST = 384, /* longer lines in the About box are broken */

    /* A window without items. */
    TTI_EMPTY_WIDTH = 240,
    TTI_EMPTY_HEIGHT = 120,

    /* Where a window with our own frame can be dragged larger. */
    TTI_GRIP = 5,
    TTI_GRIP_CORNER = 16,

    TTI_CORNER_ROWS = 5,
    TTI_INNER_CORNER_ROWS = 3,
    TTI_CORE_CORNER_ROWS = 2,
    TTI_FOCUS_CORNER_ROWS = 6,
    TTI_FOCUS_INNER_CORNER_ROWS = 4
};

/* Round corners: how many pixels are missing at each side of the first rows.
 * A radius of 5 outside; inside the border 3 remain. */
#define TTI_CORNER {3, 1, 1, 0, 0}
#define TTI_INNER_CORNER {1, 0, 0}
#define TTI_CORE_CORNER {1, 0} /* inside the white line of a black button */
/* The focus frame runs along the button: radius 9 outside and 7 inside. */
#define TTI_FOCUS_CORNER {6, 4, 3, 2, 1, 1}
#define TTI_FOCUS_INNER_CORNER {4, 3, 2, 1}

#endif
