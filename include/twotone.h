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

/* How many colours a window may use. Stage 1 builds only TT_COLOURS_2; the
 * others return TT_ERROR_NOT_SUPPORTED. */
enum {
    TT_COLOURS_2 = 2,
    TT_COLOURS_16 = 16,
    TT_COLOURS_256 = 256,
    TT_COLOURS_FULL = 16777216
};

enum {
    TT_EVENT_PRESS = 1,      /* item: a button or menu item was pressed */
    TT_EVENT_CLOSE = 2,      /* window: the user wants it closed. tt_close() does it */
    TT_EVENT_KEY = 3,        /* window, key, modifiers: a key that no item uses */
    TT_EVENT_WAKE = 4,       /* tt_wake() was called, once or several times */
    TT_EVENT_DESCRIPTOR = 5  /* fd: a watched descriptor has data. Read it */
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
    TT_KEY_F1 = 0x110101 /* F2 is TT_KEY_F1 + 1, and so on to F12 */
};

enum { TT_SHIFT = 1, TT_CTRL = 2, TT_ALT = 4 };

typedef struct {
    int32_t type;        /* TT_EVENT_... */
    int32_t window;
    int32_t item;
    int32_t key;         /* Unicode character or TT_KEY_... */
    int32_t modifiers;   /* TT_SHIFT, TT_CTRL, TT_ALT, added together */
    int32_t x, y;        /* in logical units */
    int32_t fd;
    int32_t reserved[8]; /* 0 */
} tt_event;              /* always 64 bytes */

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
    TT_ERROR_FULL = -11          /* too many windows, items or descriptors */
};

/* One thread makes all calls, except tt_wake(). */
TT_PUBLIC int tt_init(int api_version); /* TT_API_1 */
/* No other thread may call tt_wake() any more. */
TT_PUBLIC void tt_quit(void);
TT_PUBLIC const char *tt_error_text(int error);

/* A new window is not visible until tt_show(). The title is UTF-8. */
TT_PUBLIC int tt_window(const char *title, int colours);
TT_PUBLIC int tt_show(int window);
/* Closes the window and forgets all its items and waiting events. */
TT_PUBLIC int tt_close(int window);

/* Draws what changed, then waits for an event.
 * Returns 1 with an event, 0 when the time is over, or an error.
 * -1 waits for ever, 0 does not wait. */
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
