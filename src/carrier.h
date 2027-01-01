/* What the rest of the library knows about a display server.
 *
 * A carrier opens windows, delivers events and carries changed rectangles.
 * Nothing else. All X code is in carrier_x.c, all Wayland code in
 * carrier_wayland.c. A window is named by its place in tti_windows. */
#ifndef TTI_CARRIER_H
#define TTI_CARRIER_H

#include "colours.h"
#include "picture.h"

#include <stdint.h>

enum { TTI_WINDOWS_MOST = 64 };

/* Kinds of windows. */
/* A tool is a dialog that does not stop its owner. */
enum { TTI_NORMAL = 1, TTI_DIALOG = 2, TTI_MENU = 3, TTI_TOOL = 4 };

typedef struct {
    int kind;
    int owner; /* of a dialog or menu, otherwise -1 */
    const char *title;
    const char *application; /* names the program for the desktop */
    int width, height; /* logical units, like everything here */
    int least_width, least_height;
    int one_size; /* the user cannot change it */
    /* Only for a menu: the title it hangs from, in its owner. */
    tti_rect anchor;
    int is_beside; /* a submenu: beside the anchor, and not below it */
} tti_opening;

typedef struct {
    const char *name;
    int (*connect)(void); /* 0, or an error */
    void (*disconnect)(void);
    int (*descriptor)(void);

    /* 0, or an error. The carrier reports the size with tti_window_resized(),
     * which may be another one than was asked for. */
    int (*open)(int window, const tti_opening *opening);
    void (*close)(int window);
    void (*set_title)(int window, const char *title);
    /* The least size. A window that is smaller grows, if the server lets it. */
    void (*set_least)(int window, int width, int height);

    /* Can this display show more than a few colours? */
    int (*has_colours)(void);
    /* Carries a rectangle of pixels to the server. Where tti_window_coloured() has
     * something, that is sent instead, so that nothing flashes. Returns 1, or 0 if the
     * server is not ready: then the carrier calls tti_window_ready() later. */
    int (*send)(int window, const tti_picture *picture, tti_rect pixels);

    /* Sends everything that waits, then handles every event that is there.
     * Never waits for an event. 0, or an error. 1: a part of a large text has moved, and there
     * is more to do. Then others get their turn before it is called again. */
    int (*receive)(void);

    /* A text field has got the keyboard in this window, or lost it. */
    void (*text_input)(int window, int on);
    /* Tells the server that tti_clipboard_content() is there for everybody. */
    int (*own)(int which);
    /* Asks for the clipboard. The answer comes through tti_clipboard_part(). */
    int (*ask)(int which, int window);
    /* Milliseconds after which receive() has to be called although nothing came, or -1.
     * NULL: never needed. */
    int (*patience)(void);

    /* Which display this is, so that two starts of a program can find out if it is the same. */
    const char *(*display_name)(void);
    /* What the desktop gave this start of the program as a proof that the user wanted it. It
     * is for one use, so it is gone afterwards. "" if there is nothing. */
    void (*start_token)(char *buffer, size_t size);
    /* Brings a window to the front. token: from start_token() of another start; NULL if the
     * program wants it by itself. The desktop may refuse. */
    void (*present)(int window, const char *token);

    /* Can a window fill the whole screen here? Then it is asked for, or given back. What comes
     * of it is told with tti_window_fullscreen(). */
    int (*has_fullscreen)(void);
    void (*set_fullscreen)(int window, int on);

    /* The user drags our own title bar, or an edge (TTI_LEFT + TTI_TOP...). */
    void (*drag)(int window, int edges);
} tti_carrier;

/* A part of a window with other colours than those of the scheme, as far as it can be seen. */
typedef struct {
    tti_rect rect;          /* in the window, pixels */
    const uint32_t *pixels; /* of a picture: 0xRRGGBB, the upper left one of rect; or NULL */
    int stride;             /* pixels from one row to the next */
    tti_pair pair;          /* without pixels: the picture of the window, in these colours */
} tti_coloured;
/* The next one in this part of the window. Start with after = -1. What is returned is the
 * next after, and means nothing else, or -1 if there is no other one. They never lie on top
 * of each other. */
int tti_window_coloured(int window, int after, tti_rect part, tti_coloured *coloured);

/* What one step of a wheel is. */
enum { TTI_WHEEL_STEP = 60 };

enum { TTI_LEFT = 1, TTI_RIGHT = 2, TTI_TOP = 4, TTI_BOTTOM = 8 };

#ifdef TWOTONE_X
extern const tti_carrier tti_carrier_x;
#endif
#ifdef TWOTONE_WAYLAND
extern const tti_carrier tti_carrier_wayland;
#endif

/* Connects to a server and returns its carrier, or NULL and an error. */
const tti_carrier *tti_choose_carrier(int *error);

/* TT_SCALE, or 0 if it is not set or makes no sense. */
int tti_forced_scale(void);

/* A key from an X keysym number, or 0. xkbcommon uses the same numbers. */
int tti_key_from_keysym(uint32_t keysym);

/* The carrier reports what happened by calling these. Positions and sizes are
 * in pixels here. */

void tti_window_resized(int window, int width, int height, int scale);
void tti_window_exposed(int window, tti_rect pixels); /* the server lost this part */
void tti_window_ready(int window);
void tti_window_placed(int window, int x, int y); /* a menu, in its owner */
/* The server draws no title bar for this window. */
void tti_window_own_title(int window, int on);
/* It fills the whole screen from now on, or no longer, whoever wanted that. */
void tti_window_fullscreen(int window, int on);
void tti_window_close_wanted(int window);
void tti_window_focused(int window); /* it has got the keyboard */
void tti_window_dismissed(int window); /* a menu was closed by the server */
/* Itself, or its dialog: some servers let the owner cover it. That gets the keys then. */
int tti_window_with_keyboard(int window);

enum { TTI_MOVE = 1, TTI_PRESS = 2, TTI_RELEASE = 3, TTI_LEAVE = 4 };
/* The time is the server's clock in milliseconds, or 0 if it says none. */
void tti_pointer(int window, int what, int x, int y, uint32_t time);
/* Does it hold something down in this window? */
int tti_pointer_holds(int window);
/* It does not belong to this window any more, and the button came up, or will, without our hearing
 * of it: nothing may go on being dragged. */
void tti_pointer_lost(int window);
/* Which of Shift, Ctrl and Alt are down from now on, for the clicks that come. */
void tti_modifiers(int modifiers);
/* The wheel, or two fingers. down is a distance in logical units. */
void tti_wheel(int window, int x, int y, int down, uint32_t time);
void tti_wheel_across(int window, int x, int y, int right, uint32_t time);

/* The left Alt key alone, which opens the menus. Not for programs. */
enum { TTI_KEY_ALT = 0x110201 };

/* The middle and the right button of a mouse, when they go down. */
void tti_middle(int window, int x, int y, uint32_t time);
void tti_right(int window, int x, int y, uint32_t time);

enum { TTI_KEY_UP, TTI_KEY_DOWN, TTI_KEY_AGAIN /* it is still held down */ };
/* code is the number of the key on the keyboard. text is what the key types in a text,
 * in UTF-8, or "". It can be a whole word if an input method is at work.
 * Returns 1 if the key does something again and again while it is held. */
int tti_key(int window, int what, int code, int key, int modifiers, const char *text,
            uint32_t time);
void tti_keyboard_left(int window);

#endif
