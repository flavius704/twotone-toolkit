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
    TTI_SYMBOL_GAP = 10, /* between the symbol and the text of a button */
    TTI_SYMBOL_HEIGHT = 12,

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
    TTI_MENU_LETTERS_MOST = 80, /* so wide at most, in letters, with the shortcuts */
    TTI_MENU_SHORTCUT_GAP = 32,
    TTI_MENU_ARROW_ROOM = 24, /* at the right end of a row with a submenu */
    TTI_MENU_LEVELS_MOST = 4, /* a menu and three submenus, each in the one before */
    TTI_TICK_HEIGHT = 12,
    TTI_TICK_ROOM = 26, /* before the texts of a menu in which something can be ticked */

    TTI_HELP_HEIGHT = 32, /* the line at the bottom of a window, and TTI_BORDER above */

    TTI_GROUND = 6, /* the size of the squares with one dot between panels */

    /* A tab is as high as a finger needs. The open one sticks out above. */
    TTI_TAB_HEIGHT = 44, /* of the open one, without the line of the page */
    TTI_TAB_LOWER = 4,
    TTI_TAB_AIR = 6, /* above tabs of documents, inside of the height */
    TTI_TAB_DOCUMENT_LOWER = 2,
    TTI_TAB_START = 12,
    TTI_TAB_PADDING = 16,
    TTI_TAB_CROSS_WIDTH = 34, /* at the right end of a tab */
    TTI_TAB_NEW_WIDTH = 40,
    TTI_TAB_ARROW_WIDTH = 32,
    TTI_TAB_LETTERS_MOST = 24, /* of a title that the user made */

    TTI_SCROLL_WIDTH = 28, /* with the line at its left */
    TTI_SCROLL_ARROW = 24, /* the height of its place, without the line */
    TTI_SCROLL_DOTS = 4,
    TTI_SCROLL_HANDLE_LEAST = 24, /* ours */

    /* Checkboxes and options. The rows are closer than what a finger needs, but
     * the space between them counts, too. */
    TTI_CHECK_HEIGHT = 32,
    TTI_CHECK_BOX = 22,
    TTI_CHECK_GAP = 10,

    /* Everything that can be filled in or opened. */
    TTI_FIELD_HEIGHT = 40,
    TTI_FIELD_PADDING = 10,
    TTI_FIELD_END = 36,       /* the black square of a drop-down list */
    TTI_RING_GAP = 3,         /* between a field and its focus frame */
    TTI_DROPDOWN_WIDTH_LEAST = 100, /* ours */
    TTI_ROW_HEIGHT = 36,      /* of a list */
    TTI_ROWS_MOST = 10,       /* ours: a longer drop-down list has a scroll bar */

    TTI_FIELD_WIDTH = 160,    /* ours: the least */
    TTI_NUMBER_WIDTH = 100,   /* ours: the least, without the buttons */
    TTI_SMALL_BUTTON = 40,    /* beside a number, square */
    TTI_SMALL_GAP = 8,
    TTI_CARET = 2,            /* the text cursor */
    TTI_SELECTION_HEIGHT = 20, /* also of the text cursor */
    TTI_CUT_WIDTH = 13,       /* the black mark where text goes on */
    TTI_CUT_GAP = 9,
    TTI_SECRET_DOT = 8,       /* for each letter of a password, */
    TTI_SECRET_STEP = 12,     /* and how far the next one is */
    TTI_EYE_WIDTH = 21,
    TTI_EYE_HEIGHT = 11,
    TTI_AREA_ABOVE = 8,       /* above the first line of a text area */
    TTI_DOCUMENT_AIR = 4,     /* added on each side if it fills its page */
    TTI_AREA_LINE = 24,
    TTI_AREA_LINES_LEAST = 3, /* ours */
    TTI_TAB_LETTERS = 4,      /* ours: how wide a tab is */

    /* Lists, tables and logs. */
    TTI_TABLE_ROW = 34,
    TTI_TABLE_HEADING = 36,   /* with the line below */
    TTI_CELL_PADDING = 10,
    TTI_UNDERLINE = 3,        /* below the letters of a heading */
    TTI_ARROW_WIDTH = 12,     /* the triangle of the column that is sorted */
    TTI_ARROW_GAP = 6,
    TTI_ROWS_LEAST = 3,       /* ours */
    TTI_ROWS_AT_FIRST = 8,    /* ours: a window does not open with more */
    TTI_LIST_WIDTH = 160,     /* ours, and the next five: when the window opens, */
    TTI_LIST_WIDTH_MOST = 384,
    TTI_LIST_WIDTH_LEAST = 80, /* and how narrow the user can make it */
    TTI_TABLE_WIDTH_MOST = 640,
    TTI_COLUMN_LEAST = 40,
    TTI_COLUMN_LEAST_MOST = 100,
    TTI_LOG_LINE = 22,
    TTI_LOG_PADDING = 14,
    TTI_LOG_WIDTH = 320,      /* ours */
    TTI_LOG_LINES = 6,        /* ours: when the window opens */
    TTI_PICTURE_WIDTH = 64,   /* ours: the least */
    TTI_PICTURE_HEIGHT = 48,
    TTI_OVER_ABOVE = TTI_GAP + TTI_MARGIN, /* from what lies on a picture to its lower edge */

    TTI_SLIDER_HANDLE = 20,   /* its width */
    TTI_SLIDER_HANDLE_HEIGHT = 32,
    TTI_SLIDER_WIDTH = 160,   /* ours: the least */
    TTI_PROGRESS_HEIGHT = 24,
    TTI_PROGRESS_BLOCK = 90,  /* if the end is not known */

    TTI_LABEL_PADDING = 2, /* above and below the text */
    TTI_ABOUT_PADDING = 4,
    TTI_LABEL_LINE_GAP = 4, /* between the lines, but not in the About box */
    TTI_LABEL_WIDTH_MOST = 384, /* longer lines are broken when a window opens */
    TTI_LABEL_WIDTH_LEAST = 160, /* ours: how narrow the user can make them */

    TTI_SCROLL_LEAST = 140, /* ours: about three rows of buttons */
    TTI_SCROLL_STEP = 60,   /* ours: three lines */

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
