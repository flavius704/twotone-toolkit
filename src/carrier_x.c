/* The X carrier. The only file that knows X.
 *
 * It keeps to the conventions of the ICCCM and of the EWMH, so that window
 * managers treat our windows like any others. */
#include "carrier.h"
#include "clipboard.h"
#include "editor.h"
#include "event.h"
#include "icon.h"
#include "twotone.h"

#include <X11/XKBlib.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xlibint.h> /* for the lock of a connection */
#include <X11/Xutil.h>
#include <locale.h>
#include <poll.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    Window id; /* 0: not open */
    int kind, one_size;
    int owner;         /* of a menu: the window that it belongs to */
    int width, height; /* pixels, as last reported by the server */
    XIC typing;        /* turns keys into text here, or NULL */
    int has_text;      /* a text field has the keyboard */
} x_window;

enum {
    WM_PROTOCOLS, WM_DELETE_WINDOW, NET_WM_PING, NET_WM_PID, NET_WM_NAME,
    UTF8_STRING, NET_WM_WINDOW_TYPE, NET_WM_WINDOW_TYPE_NORMAL, NET_WM_WINDOW_TYPE_DIALOG,
    NET_WM_WINDOW_TYPE_DROPDOWN_MENU, NET_WM_STATE, NET_WM_STATE_MODAL,
    NET_WM_STATE_FULLSCREEN, NET_WM_ICON, CLIPBOARD, TARGETS, TIMESTAMP, INCR, ANSWER,
    NET_SUPPORTED, NET_ACTIVE_WINDOW, IMAGE_PNG, ATOMS
};

static char *atom_names[ATOMS] = {
    "WM_PROTOCOLS", "WM_DELETE_WINDOW", "_NET_WM_PING", "_NET_WM_PID",
    "_NET_WM_NAME", "UTF8_STRING", "_NET_WM_WINDOW_TYPE", "_NET_WM_WINDOW_TYPE_NORMAL",
    "_NET_WM_WINDOW_TYPE_DIALOG", "_NET_WM_WINDOW_TYPE_DROPDOWN_MENU", "_NET_WM_STATE",
    "_NET_WM_STATE_MODAL", "_NET_WM_STATE_FULLSCREEN", "_NET_WM_ICON", "CLIPBOARD", "TARGETS",
    "TIMESTAMP", "INCR", "TWOTONE_ANSWER", "_NET_SUPPORTED", "_NET_ACTIVE_WINDOW",
    "image/png",
};

static Display *display;
static GC pen;
static unsigned long ink, paper; /* the scheme, in the numbers of the display */
static int scale;
static int lost;
static Atom atoms[ATOMS];
static x_window windows[TTI_WINDOWS_MOST];
static unsigned char keys_down[256 / 8];
/* 0 without a window manager: then the letters go where the pointer is. */
static int focus_is_given;
static int focus_is_new; /* it came from another window, not from a grab */
static int presented = -1; /* this window waits for the time to come to the front with */
/* Until we read an event that came after our last menu had gone, all we read is older. */
static int menu_lingers;
static unsigned long menu_gone; /* the request with which it went */
/* The server gives the pointer to the window in which the button goes down, until it is up again.
 * Not while a menu has it: the press that closes the menu leaves it with nobody. */
static int press_has_pointer;
static Time last_time; /* of the last key or click: the clipboard belongs to the newest */
static XIM input_method;
static int input_method_tried;
static int input_method_is_xlib; /* and not a program such as ibus */
static int input_method_gone; /* while a text field was in use, perhaps */
static int asking_method;     /* and this is how to leave the question: */
static sigjmp_buf way_out;
static Window owner;  /* never seen; other programs ask it for what we copied */
static Window asker;  /* the same for our question to them, and only for this one */
static int in_parts;  /* the answer comes piece by piece */
static Time owned_since[TTI_CLIPBOARDS];
static XErrorHandler other_error_handler;
static XIOErrorHandler other_io_handler;

/* An error for one request, for instance about a window that is already gone.
 * By default Xlib would end the program. */
static int on_error(Display *where, XErrorEvent *error)
{
    if (where != display && other_error_handler != NULL)
        return other_error_handler(where, error);
    return 0;
}

static int on_io_error(Display *where)
{
    if (where != display && other_io_handler != NULL)
        return other_io_handler(where);
    lost = 1;
    return 0;
}

#ifdef TWOTONE_X_EXIT_HANDLER
/* The system where the library runs may have an older Xlib than the one where it was built.
 * Then this is NULL there, instead of a library that cannot be loaded. */
#pragma weak XSetIOErrorExitHandler

/* Without this Xlib calls exit() when the server goes away.
 *
 * Xlib has opened its lock before it calls this, and opens it again afterwards (libX11, issue
 * 253). Most systems let that pass, but OpenBSD ends the program. A version that is repaired
 * would close it in between. So from here on Xlib has no lock at all: only one thread uses this
 * connection. It gets it back to be closed. Both parts of it: Xlib locks with one and unlocks
 * with the other.
 *
 * Before 1.8.14 it also kept what it could not send any more. When that filled its buffer, some
 * calls never returned. */
static struct _XLockPtrs *lock_functions;
static struct _XLockInfo *lock;

static void on_lost(Display *where, void *data)
{
    (void)data;
    lost = 1;
    if (where->lock_fns != NULL) {
        lock_functions = where->lock_fns;
        lock = where->lock;
    }
    where->lock_fns = NULL;
    where->lock = NULL;
    where->bufptr = where->buffer;
    if (asking_method)
        siglongjmp(way_out, 1);
}

static void give_lock_back(void)
{
    if (lock_functions != NULL) {
        display->lock_fns = lock_functions;
        display->lock = lock;
    }
    lock_functions = NULL;
}
#else
static void give_lock_back(void) {}
#endif

/* Every call that may ask an input method goes through here. Xlib waits for its answer with
 * XIfEvent(), which never returns when the server is lost (libX11, issue 240). So on_lost()
 * leaves the call and comes back here. The question must not call the rest of the library,
 * which would be left in the middle of something. */
static int ask_method(int (*question)(int window, XEvent *event), int window, XEvent *event)
{
    int answer;

    if (sigsetjmp(way_out, 0) != 0) {
        asking_method = 0;
        return 0;
    }
    asking_method = 1;
    answer = question(window, event);
    asking_method = 0;
    return answer;
}

/* The resource Xft.dpi is where desktops write the resolution of the screen. */
static int find_scale(void)
{
    const char *line = XResourceManagerString(display);
    int forced = tti_forced_scale();
    int dpi = 0;

    if (forced != 0)
        return forced;
    while (line != NULL) {
        if (strncmp(line, "Xft.dpi:", 8) == 0) {
            const char *digit = line + 8;
            while (*digit == ' ' || *digit == '\t')
                digit++;
            for (dpi = 0; *digit >= '0' && *digit <= '9' && dpi < 10000; digit++)
                dpi = dpi * 10 + (*digit - '0');
        }
        line = strchr(line, '\n');
        if (line != NULL)
            line++;
    }
    return dpi < 144 ? 1 : dpi < 240 ? 2 : 3;
}

static int close_input_method(int window, XEvent *event)
{
    (void)window, (void)event;
    XCloseIM(input_method);
    return 1;
}

/* A text that is too long for one request goes to the other program in parts. It takes each
 * one away when it has read it, and that is the sign for the next. */
/* The buttons of a wheel that goes to the side, for which Xlib has no names. */
enum { WHEEL_LEFT = 6, WHEEL_RIGHT = 7 };

enum { SENDS_MOST = 8, PART = 128 * 1024, AT_ONCE = 1024 * 1024 };
static struct {
    Window to; /* None: not in use */
    Atom property;
    Atom type;
    tti_pieces content;
    int64_t done;
    int64_t moved; /* when it last went on, milliseconds */
    /* What is only promised comes through a pipe from our program, or from a helper of it. */
    int has_pipe, pipe;
    int is_waiting; /* the other program has taken the last part, and the next one is not there */
} sends[SENDS_MOST];
static char part[PART];
/* A part of a large text went or came. */
static int part_moved;

static void forget_send(int send)
{
    if (sends[send].has_pipe) {
        tti_unwatch(sends[send].pipe);
        close(sends[send].pipe);
    }
    tti_pieces_free(&sends[send].content);
    memset(&sends[send], 0, sizeof sends[send]);
}

static void x_disconnect(void)
{
    /* It would wait for an answer of the server. */
    if (!lost && input_method != NULL)
        ask_method(close_input_method, -1, NULL);
    /* A loss that nobody has noticed yet is noticed here, and not when the lock is back. */
    if (!lost)
        XSync(display, False);
    for (int i = 0; i < SENDS_MOST; i++)
        forget_send(i);
    give_lock_back();
    XFreeGC(display, pen);
    XCloseDisplay(display);
    XSetErrorHandler(other_error_handler);
    XSetIOErrorHandler(other_io_handler);
    display = NULL;
}

/* 15 or 16 bits per pixel are enough: the pictures only lose their lowest bits. */
static int x_has_colours(void)
{
    const Visual *visual = DefaultVisual(display, DefaultScreen(display));

    return DefaultDepth(display, DefaultScreen(display)) > 8 &&
           (visual->class == TrueColor || visual->class == DirectColor);
}

/* A colour of 8 bits, moved to where the display wants it. */
static unsigned long moved_to(unsigned long mask, unsigned colour)
{
    int highest = 0;

    if (mask == 0)
        return 0;
    while (mask >> highest > 1)
        highest++;
    return (highest >= 7 ? (unsigned long)colour << (highest - 7) : colour >> (7 - highest)) &
           mask;
}

/* The usual displays take our pixels as they are. For all others each one is put in the
 * order that the display wants. */

static unsigned long number_of(uint32_t colour)
{
    const Visual *visual = DefaultVisual(display, DefaultScreen(display));

    return moved_to(visual->red_mask, colour >> 16 & 0xFF) |
           moved_to(visual->green_mask, colour >> 8 & 0xFF) |
           moved_to(visual->blue_mask, colour & 0xFF);
}

/* An old display has a table of few colours, and the server finds the nearest one. */
static unsigned long number_in_table(uint32_t colour)
{
    XColor wanted = {0};

    wanted.red = (unsigned short)((colour >> 16 & 0xFF) * 0x101);
    wanted.green = (unsigned short)((colour >> 8 & 0xFF) * 0x101);
    wanted.blue = (unsigned short)((colour & 0xFF) * 0x101);
    if (XAllocColor(display, DefaultColormap(display, DefaultScreen(display)), &wanted))
        return wanted.pixel;
    return ink; /* then both are the same, and that is noticed */
}

/* Where the display cannot tell both colours apart, it is black on white after all. The
 * scheme says so then, too: a photograph has to know which one is light. */
static void find_scheme(void)
{
    int screen = DefaultScreen(display);
    int is_plain = tti_scheme.ink == 0 && tti_scheme.paper == 0xFFFFFF;

    ink = paper = BlackPixel(display, screen);
    if (!is_plain) {
        ink = x_has_colours() ? number_of(tti_scheme.ink) : number_in_table(tti_scheme.ink);
        paper = x_has_colours() ? number_of(tti_scheme.paper) : number_in_table(tti_scheme.paper);
    }
    if (ink == paper) {
        tti_scheme = (tti_pair){0x000000, 0xFFFFFF};
        ink = BlackPixel(display, screen);
        paper = WhitePixel(display, screen);
    }
}

static int x_connect(void)
{
    int screen;

    display = XOpenDisplay(NULL);
    if (display == NULL)
        return TT_ERROR_NO_SERVER;
    lost = 0;
    memset(windows, 0, sizeof windows);
    memset(keys_down, 0, sizeof keys_down);
    focus_is_given = 0;
    focus_is_new = 0;
    last_time = CurrentTime;
    menu_lingers = 0; /* this connection counts its requests anew */
    input_method = NULL;
    input_method_tried = 0;
    owner = asker = None;
    presented = -1;
    other_error_handler = XSetErrorHandler(on_error);
    other_io_handler = XSetIOErrorHandler(on_io_error);
#ifdef TWOTONE_X_EXIT_HANDLER
    lock_functions = NULL; /* if the last server was lost while its connection was closed */
    if (XSetIOErrorExitHandler != NULL)
        XSetIOErrorExitHandler(display, on_lost, NULL);
#endif
    XInternAtoms(display, atom_names, ATOMS, False, atoms);
    screen = DefaultScreen(display);
    pen = XCreateGC(display, RootWindow(display, screen), 0, NULL);
    find_scheme();
    XSetForeground(display, pen, ink);
    XSetBackground(display, pen, paper);
    XSetGraphicsExposures(display, pen, False);
    /* A key that is held then sends presses only, and we can tell them from
     * real ones. */
    XkbSetDetectableAutoRepeat(display, True, NULL);
    scale = find_scale();
    if (lost) {
        x_disconnect();
        return TT_ERROR_SERVER_LOST;
    }
    return 0;
}

static int x_descriptor(void) { return ConnectionNumber(display); }

static int find_window(Window id)
{
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (windows[i].id != 0 && windows[i].id == id)
            return i;
    return -1;
}

static void set_atom(Window id, int property, int value)
{
    XChangeProperty(display, id, atoms[property], XA_ATOM, 32, PropModeReplace,
                    (unsigned char *)&atoms[value], 1);
}

static void x_set_title(int window, const char *title)
{
    Window id = windows[window].id;

    if (lost)
        return;
    XChangeProperty(display, id, atoms[NET_WM_NAME], atoms[UTF8_STRING], 8, PropModeReplace,
                    (const unsigned char *)title, (int)strlen(title));
    /* For window managers that do not know the property above. */
    Xutf8SetWMProperties(display, id, title, title, NULL, 0, NULL, NULL, NULL);
}

static void x_set_least(int window, int width, int height)
{
    x_window *w = &windows[window];
    XSizeHints hints = {0};

    if (lost || w->kind == TTI_MENU)
        return;
    /* The base is 0. Not saying so means that it is the least size, and IceWM, which remembers
     * how much larger than the base a window is, enlarges it when the least size grows. */
    hints.flags = PMinSize | PBaseSize | (w->kind == TTI_NORMAL ? 0 : PPosition);
    hints.min_width = width * scale;
    hints.min_height = height * scale;
    if (w->one_size) {
        hints.flags |= PMaxSize;
        hints.max_width = hints.min_width;
        hints.max_height = hints.min_height;
    }
    XSetWMNormalHints(display, w->id, &hints);
    if (w->width < hints.min_width || w->height < hints.min_height)
        XResizeWindow(display, w->id,
                      (unsigned)(w->width < hints.min_width ? hints.min_width : w->width),
                      (unsigned)(w->height < hints.min_height ? hints.min_height : w->height));
}

/* Several sizes in one: each is its width, its height, and its pixels as 0xAARRGGBB. Xlib
 * wants a long for each number, whatever the size of a long is. */
static unsigned long icon_number(const tti_icon *icon, int step, int at)
{
    int width = icon->width * step;
    int x;
    int y;

    if (at < 2)
        return (unsigned long)(at == 0 ? width : icon->height * step);
    x = (at - 2) % width / step;
    y = (at - 2) / width / step;
    return 0xFF000000 | (icon->bits[y * icon->stride + x / 8] >> (7 - x % 8) & 1
                             ? tti_scheme.ink : tti_scheme.paper);
}

/* In pieces that fit into the smallest buffer of Xlib: if the server is lost while it sends
 * more than that, some versions never return. And all sizes at once would need memory that the
 * program keeps for ever, just for this. */
static void set_icon(Window id)
{
    enum { PIECE = 500 }; /* numbers of 4 bytes; the smallest buffer has 2048 */
    const tti_icon *icon = tti_icon_now();
    int longer = icon->width > icon->height ? icon->width : icon->height;
    int mode = PropModeReplace;
    unsigned long piece[PIECE];

    for (int step = 1; step <= TTI_ICON_STEPS && longer * step <= TTI_ICON_MOST; step++) {
        int count = 2 + icon->width * step * icon->height * step;
        for (int at = 0; at < count && !lost; at += PIECE) {
            int length = count - at < PIECE ? count - at : PIECE;
            for (int i = 0; i < length; i++)
                piece[i] = icon_number(icon, step, at + i);
            XChangeProperty(display, id, atoms[NET_WM_ICON], XA_CARDINAL, 32, mode,
                            (unsigned char *)piece, length);
            XFlush(display);
            mode = PropModeAppend;
        }
    }
}

static void describe(int window, const tti_opening *opening)
{
    Window id = windows[window].id;
    Atom protocols[2] = {atoms[WM_DELETE_WINDOW], atoms[NET_WM_PING]};
    XWMHints hints = {0};
    XClassHint class;
    long process = (long)getpid();

    x_set_title(window, opening->title);
    hints.flags = InputHint | StateHint;
    hints.input = True;
    hints.initial_state = NormalState;
    class.res_name = class.res_class = (char *)opening->application;
    /* This one also sets WM_CLIENT_MACHINE, which _NET_WM_PID needs. */
    XSetWMProperties(display, id, NULL, NULL, NULL, 0, NULL, &hints, &class);
    XSetWMProtocols(display, id, protocols, 2);
    XChangeProperty(display, id, atoms[NET_WM_PID], XA_CARDINAL, 32, PropModeReplace,
                    (unsigned char *)&process, 1);
    set_icon(id);
    if (opening->kind != TTI_NORMAL) {
        XSetTransientForHint(display, id, windows[opening->owner].id);
        set_atom(id, NET_WM_WINDOW_TYPE, NET_WM_WINDOW_TYPE_DIALOG);
        if (opening->kind == TTI_DIALOG)
            set_atom(id, NET_WM_STATE, NET_WM_STATE_MODAL);
    } else {
        set_atom(id, NET_WM_WINDOW_TYPE, NET_WM_WINDOW_TYPE_NORMAL);
    }
}

/* A menu: below its title. A submenu: beside its row. A dialog: over the middle of its window. A
 * tool: in its upper right corner. For both that is only a wish, but without it old window
 * managers put them into a corner of the screen. All of it on the screen. */
static void place(int window, const tti_opening *opening, int width, int height, int *x, int *y)
{
    const x_window *owner = &windows[opening->owner];
    enum { TOOL_EDGE = 24 };
    int owner_x = 0;
    int owner_y = 0;
    int screen = DefaultScreen(display);
    tti_rect anchor = opening->anchor;
    Window child;

    XTranslateCoordinates(display, owner->id, RootWindow(display, screen), 0, 0, &owner_x,
                          &owner_y, &child);
    if (opening->is_beside) {
        *x = owner_x + (anchor.x + anchor.width) * scale;
        *y = owner_y + anchor.y * scale;
        if (*x + width > DisplayWidth(display, screen) && owner_x + anchor.x * scale >= width)
            *x = owner_x + anchor.x * scale - width;
    } else if (opening->kind == TTI_MENU) {
        *x = owner_x + anchor.x * scale;
        *y = owner_y + (anchor.y + anchor.height) * scale;
        if (*y + height > DisplayHeight(display, screen))
            *y -= height + anchor.height * scale;
    } else if (opening->kind == TTI_TOOL) { /* it should not cover what is in the middle */
        *x = owner_x + owner->width - width - TOOL_EDGE * scale;
        *y = owner_y + TOOL_EDGE * scale;
    } else {
        *x = owner_x + (owner->width - width) / 2;
        /* One pixel lower: if it asks for exactly the place that Sway chooses anyway, Sway
         * moves the frame there, but not what is in it. */
        *y = owner_y + (owner->height - height) / 2 + 1;
    }
    if (*x + width > DisplayWidth(display, screen))
        *x = DisplayWidth(display, screen) - width;
    if (*y + height > DisplayHeight(display, screen))
        *y = DisplayHeight(display, screen) - height;
    if (*x < 0)
        *x = 0;
    if (*y < 0)
        *y = 0;
    if (opening->kind == TTI_MENU)
        tti_window_placed(window, *x - owner_x, *y - owner_y);
}

/* While a menu is open, it gets all clicks, so that one outside of our windows closes it.
 * The keyboard is not taken: keys come to the window that owns the menu, if it has the focus.
 * So no fault here can keep them from other programs. */
static int grab_pointer(Window id)
{
    unsigned events = ButtonPressMask | ButtonReleaseMask | PointerMotionMask;

    return XGrabPointer(display, id, True, events, GrabModeAsync, GrabModeAsync, None, None,
                        CurrentTime) == GrabSuccess;
}

static int stop_typing(int window, XEvent *event)
{
    (void)event;
    XDestroyIC(windows[window].typing);
    return 1;
}

static void x_close(int window)
{
    if (!lost && windows[window].typing != NULL)
        ask_method(stop_typing, window, NULL);
    if (!lost) {
        if (windows[window].kind == TTI_MENU) {
            menu_lingers = 1;
            menu_gone = NextRequest(display);
        }
        XDestroyWindow(display, windows[window].id); /* a grab ends with it */
    }
    memset(&windows[window], 0, sizeof windows[window]);
    if (presented == window)
        presented = -1;
}

static int no_more_than(int length, int most, int least)
{
    most = most > least ? most : least;
    return length > most ? most : length;
}

static int x_open(int window, const tti_opening *opening)
{
    x_window *w = &windows[window];
    XSetWindowAttributes attributes = {0};
    int x = 0;
    int y = 0;

    if (lost)
        return TT_ERROR_SERVER_LOST;
    w->kind = opening->kind;
    w->one_size = opening->one_size;
    w->owner = opening->owner;
    w->width = opening->width * scale;
    w->height = opening->height * scale;
    /* What does not fit ends with dots. */
    if (opening->kind == TTI_MENU)
        w->width = no_more_than(w->width, DisplayWidth(display, DefaultScreen(display)), 1);
    if (w->width > TTI_PICTURE_SIDE_MOST || w->height > TTI_PICTURE_SIDE_MOST)
        return TT_ERROR_VALUE;
    /* Its lower end, with the buttons, would be out of reach. */
    if (opening->kind != TTI_MENU && !opening->one_size) {
        w->width = no_more_than(w->width, DisplayWidth(display, DefaultScreen(display)),
                                opening->least_width * scale);
        w->height = no_more_than(w->height, DisplayHeight(display, DefaultScreen(display)),
                                 opening->least_height * scale);
    }
    /* No background: the server would paint it before our picture arrives. */
    attributes.background_pixmap = None;
    attributes.bit_gravity = NorthWestGravity;
    attributes.override_redirect = opening->kind == TTI_MENU;
    attributes.save_under = opening->kind == TTI_MENU;
    attributes.event_mask = ExposureMask | StructureNotifyMask | KeyPressMask | KeyReleaseMask |
                            ButtonPressMask | ButtonReleaseMask | PointerMotionMask |
                            EnterWindowMask | LeaveWindowMask | FocusChangeMask | KeymapStateMask |
                            PropertyChangeMask;
    if (opening->kind != TTI_NORMAL)
        place(window, opening, w->width, w->height, &x, &y);
    w->id = XCreateWindow(display, DefaultRootWindow(display), x, y, (unsigned)w->width,
                          (unsigned)w->height, 0, CopyFromParent, InputOutput, CopyFromParent,
                          CWBackPixmap | CWBitGravity | CWOverrideRedirect | CWSaveUnder |
                              CWEventMask,
                          &attributes);
    if (opening->kind == TTI_MENU) {
        set_atom(w->id, NET_WM_WINDOW_TYPE, NET_WM_WINDOW_TYPE_DROPDOWN_MENU);
        /* The pointer may be where the menu comes. If it is not held before, the window manager
         * hears that it has left our window, and twm takes the keyboard away then. Only a window
         * that is seen can hold it, so the menu itself cannot yet. */
        if (!opening->is_beside)
            grab_pointer(windows[opening->owner].id);
        XMapRaised(display, w->id);
        /* The first menu holds the pointer for its submenus, too. */
        if (!opening->is_beside && !grab_pointer(w->id)) {
            XUngrabPointer(display, CurrentTime);
            x_close(window);
            return lost ? TT_ERROR_SERVER_LOST : TT_ERROR_SYSTEM;
        }
    } else {
        describe(window, opening);
        x_set_least(window, opening->least_width, opening->least_height);
        XMapWindow(display, w->id);
    }
    tti_window_resized(window, w->width, w->height, scale);
    return lost ? TT_ERROR_SERVER_LOST : 0;
}

static int send_colours(int window, const tti_coloured *coloured)
{
    static const int one = 1;
    int screen = DefaultScreen(display);
    const Visual *visual = DefaultVisual(display, screen);
    int width = coloured->rect.width;
    int height = coloured->rect.height;
    XImage *image = XCreateImage(display, DefaultVisual(display, screen),
                                 (unsigned)DefaultDepth(display, screen), ZPixmap, 0, NULL,
                                 (unsigned)width, (unsigned)height, 32, 0);
    int is_ours;

    if (image == NULL)
        return TT_ERROR_MEMORY;
    is_ours = image->bits_per_pixel == 32 && visual->red_mask == 0xFF0000 &&
              visual->green_mask == 0xFF00 && visual->blue_mask == 0xFF;
    if (is_ours) {
        image->byte_order = *(const char *)&one == 1 ? LSBFirst : MSBFirst;
        image->bytes_per_line = coloured->stride * 4;
        image->data = (char *)coloured->pixels;
        XInitImage(image);
    } else {
        image->data = malloc((size_t)image->bytes_per_line * (size_t)height);
        for (int y = 0; y < height && image->data != NULL; y++) {
            for (int x = 0; x < width; x++) {
                uint32_t from = coloured->pixels[(size_t)y * (size_t)coloured->stride + (size_t)x];
                XPutPixel(image, x, y, number_of(from));
            }
        }
    }
    if (image->data != NULL)
        XPutImage(display, windows[window].id, pen, image, 0, 0, coloured->rect.x,
                  coloured->rect.y, (unsigned)width, (unsigned)height);
    if (is_ours)
        image->data = NULL; /* it belongs to the item */
    width = image->data == NULL && !is_ours ? TT_ERROR_MEMORY : 0;
    XDestroyImage(image);
    return width;
}

/* One bit per pixel goes to the server; it puts in the two colours itself. */
static int send_bits(int window, const tti_picture *picture, tti_rect pixels)
{
    XImage image = {0};

    image.width = picture->width;
    /* One row more than there is. Otherwise libX11 thinks that a picture which is
     * drawn as a whole may be an old cursor, and loads libXcursor to find out. That
     * row is never read or sent. */
    image.height = picture->height + 1;
    image.format = XYBitmap;
    image.data = (char *)picture->bits;
    image.byte_order = LSBFirst;
    image.bitmap_unit = 8;
    image.bitmap_bit_order = LSBFirst;
    image.bitmap_pad = 8;
    image.depth = 1;
    image.bytes_per_line = picture->stride;
    image.bits_per_pixel = 1;
    if (!XInitImage(&image))
        return TT_ERROR_SYSTEM;
    XPutImage(display, windows[window].id, pen, &image, pixels.x, pixels.y, pixels.x, pixels.y,
              (unsigned)pixels.width, (unsigned)pixels.height);
    return 0;
}

/* The same in other colours. */
static int send_pair(int window, const tti_picture *picture, const tti_coloured *coloured)
{
    int error;

    XSetForeground(display, pen, number_of(coloured->pair.ink));
    XSetBackground(display, pen, number_of(coloured->pair.paper));
    error = send_bits(window, picture, coloured->rect);
    XSetForeground(display, pen, ink);
    XSetBackground(display, pen, paper);
    return error;
}

/* What has its own colours comes first, and is left out of the rest: it would flash
 * otherwise. 0, or an error. */
static int send_all_colours(int window, const tti_picture *picture, tti_rect pixels)
{
    tti_coloured coloured;
    XRectangle all = {(short)pixels.x, (short)pixels.y, (unsigned short)pixels.width,
                      (unsigned short)pixels.height};
    Region around;
    int error = 0;
    int at = tti_window_coloured(window, -1, pixels, &coloured);

    if (at < 0)
        return 0;
    around = XCreateRegion();
    if (around == NULL)
        return TT_ERROR_MEMORY;
    XUnionRectWithRegion(&all, around, around);
    for (; at >= 0; at = tti_window_coloured(window, at, pixels, &coloured)) {
        XRectangle one = {(short)coloured.rect.x, (short)coloured.rect.y,
                          (unsigned short)coloured.rect.width,
                          (unsigned short)coloured.rect.height};
        Region inside = XCreateRegion();
        if (inside != NULL) {
            XUnionRectWithRegion(&one, inside, inside);
            XSubtractRegion(around, inside, around);
            XDestroyRegion(inside);
        }
        if (error == 0)
            error = coloured.pixels == NULL ? send_pair(window, picture, &coloured)
                                            : send_colours(window, &coloured);
    }
    XSetRegion(display, pen, around);
    XDestroyRegion(around);
    return error;
}

static int x_send(int window, const tti_picture *picture, tti_rect pixels)
{
    int error;

    if (lost)
        return TT_ERROR_SERVER_LOST;
    error = send_all_colours(window, picture, pixels);
    if (send_bits(window, picture, pixels) != 0)
        error = TT_ERROR_SYSTEM;
    XSetClipMask(display, pen, None);
    return error < 0 ? error : 1;
}

/* ---- Text ---- */

/* The program that helps with typing has ended, and Xlib has forgotten all of it. */
static void on_input_method_gone(XIM which, XPointer data, XPointer call)
{
    (void)which;
    (void)data;
    (void)call;
    input_method = NULL;
    input_method_tried = 0;
    input_method_gone = 1;
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        windows[i].typing = NULL;
}

/* These settings of Xlib name a program for typing, for instance "@im=ibus". */
static int names_no_program(const char *modifiers)
{
    const char *name = strstr(modifiers, "@im=");
    size_t length;

    if (name == NULL)
        return 1;
    name += strlen("@im=");
    length = strcspn(name, "@");
    return length == 0 || (length == 4 && strncmp(name, "none", length) == 0) ||
           (length == 5 && strncmp(name, "local", length) == 0);
}

/* Only when the first text field gets the keyboard: a calculator needs none of this.
 * Xlib looks at the language settings of the program, and most programs leave them at
 * "C". So we set the user's for this moment. */
static int find_input_method(int window, XEvent *event)
{
    XIMCallback gone = {NULL, on_input_method_gone};
    const char *modifiers = XSupportsLocale() ? XSetLocaleModifiers("") : NULL;

    (void)window, (void)event;
    if (modifiers != NULL) {
        input_method_is_xlib = names_no_program(modifiers);
        input_method = XOpenIM(display, NULL, NULL, NULL);
    }
    /* The one that is built into Xlib knows dead keys and the compose key. */
    if (input_method == NULL && !lost && XSetLocaleModifiers("@im=none") != NULL) {
        input_method_is_xlib = 1;
        input_method = XOpenIM(display, NULL, NULL, NULL);
    }
    if (input_method != NULL)
        XSetIMValues(input_method, XNDestroyCallback, &gone, NULL);
    return 1;
}

static void open_input_method(void)
{
    const char *now = setlocale(LC_CTYPE, NULL);
    char *before = now == NULL ? NULL : malloc(strlen(now) + 1);

    input_method_tried = 1;
    if (before == NULL)
        return;
    memcpy(before, now, strlen(now) + 1);
    setlocale(LC_CTYPE, "");
    ask_method(find_input_method, -1, NULL);
    setlocale(LC_CTYPE, before);
    free(before);
}

/* Half a letter does not wait for the next field, which may be in this window. */
static int forget_half_letter(int window, XEvent *event)
{
    char *rest = Xutf8ResetIC(windows[window].typing);

    (void)event;
    if (rest != NULL)
        XFree(rest);
    return 1;
}

static int start_typing(int window, XEvent *event)
{
    x_window *w = &windows[window];
    long events = 0;
    XWindowAttributes now;

    (void)event;
    w->typing = XCreateIC(input_method, XNInputStyle, XIMPreeditNothing | XIMStatusNothing,
                          XNClientWindow, w->id, XNFocusWindow, w->id, NULL);
    if (w->typing != NULL && XGetICValues(w->typing, XNFilterEvents, &events, NULL) == NULL &&
        XGetWindowAttributes(display, w->id, &now))
        XSelectInput(display, w->id, now.your_event_mask | events);
    return 1;
}

static int tell_who_types(int window, XEvent *event)
{
    (void)event;
    if (windows[window].has_text)
        XSetICFocus(windows[window].typing);
    else
        XUnsetICFocus(windows[window].typing);
    return 1;
}

static void x_text_input(int window, int on)
{
    x_window *w = &windows[window];

    if (lost || w->id == 0)
        return;
    if (w->typing != NULL)
        ask_method(forget_half_letter, window, NULL);
    if (w->has_text == on)
        return;
    w->has_text = on;
    if (on && !lost && input_method == NULL && !input_method_tried)
        open_input_method();
    if (on && !lost && w->typing == NULL && input_method != NULL)
        ask_method(start_typing, window, NULL);
    if (!lost && w->typing != NULL)
        ask_method(tell_who_types, window, NULL);
}

/* Otherwise nobody could type more than ASCII until another item gets the keyboard. Not in
 * the callback itself: there, Xlib is still busy with the old one. */
static void replace_input_method(void)
{
    input_method_gone = 0;
    for (int i = 0; i < TTI_WINDOWS_MOST; i++) {
        if (windows[i].id == 0 || !windows[i].has_text)
            continue;
        windows[i].has_text = 0;
        x_text_input(i, 1);
    }
}

/* What the key types, in UTF-8. Uses the buffer, or returns memory in *more. */
static const char *typed_text(int window, XKeyEvent *event, char *buffer, int size,
                              KeySym *keysym, char **more)
{
    XIC typing = windows[window].typing;
    Status status = XLookupNone;
    char *text = buffer;
    int length;

    *more = NULL;
    length = Xutf8LookupString(typing, event, buffer, size - 1, keysym, &status);
    if (status == XBufferOverflow && length > 0) {
        *more = malloc((size_t)length + 1);
        if (*more == NULL)
            return "";
        text = *more;
        length = Xutf8LookupString(typing, event, text, length, keysym, &status);
    }
    if (status != XLookupKeySym && status != XLookupBoth)
        *keysym = NoSymbol;
    if ((status != XLookupChars && status != XLookupBoth) || length < 0)
        length = 0;
    text[length] = '\0';
    return text;
}

/* ---- The clipboard ---- */

static Atom selection_name(int which)
{
    return which == TTI_CLIPBOARD ? atoms[CLIPBOARD] : XA_PRIMARY;
}

static Window hidden_window(void)
{
    XSetWindowAttributes attributes = {0};

    attributes.event_mask = PropertyChangeMask;
    return XCreateWindow(display, DefaultRootWindow(display), -1, -1, 1, 1, 0, 0, InputOnly,
                         CopyFromParent, CWEventMask, &attributes);
}

/* ---- To the front ---- */

/* ":0.0" and ":0" are the same display, only with another screen. */
static const char *x_display_name(void)
{
    static char name[256];
    char *colon;

    snprintf(name, sizeof name, "x %s", DisplayString(display));
    colon = strrchr(name, ':');
    if (colon != NULL)
        colon[1 + strcspn(colon + 1, ".")] = 0;
    return name;
}

/* The desktop puts the time of the click into the name of the start. */
static void x_start_token(char *buffer, size_t size)
{
    const char *id = getenv("DESKTOP_STARTUP_ID");
    const char *time = id == NULL ? NULL : strstr(id, "_TIME");
    size_t length = time == NULL ? 0 : strspn(time + 5, "0123456789");

    if (length < size) {
        if (length > 0)
            memcpy(buffer, time + 5, length);
        buffer[length] = 0;
    }
    unsetenv("DESKTOP_STARTUP_ID"); /* or the programs that we start would say that it is theirs */
}

/* Is it in this list of a window? */
static int has_atom(Window id, int property, int value)
{
    Atom type;
    int format;
    unsigned long count = 0;
    unsigned long left;
    unsigned char *found = NULL;
    int has = 0;

    if (XGetWindowProperty(display, id, atoms[property], 0, 1024, False,
                           XA_ATOM, &type, &format, &count, &left, &found) != Success)
        return 0;
    if (format == 32)
        for (unsigned long i = 0; i < count; i++)
            has |= ((Atom *)(void *)found)[i] == atoms[value];
    if (found != NULL)
        XFree(found);
    return has;
}

/* Does the window manager know this? */
static int is_supported(int what)
{
    return has_atom(DefaultRootWindow(display), NET_SUPPORTED, what);
}

/* The ways to ask it for something are all alike. */
static void ask_manager(Window id, int message, long first, long second, long fourth)
{
    XEvent event = {0};

    event.xclient.type = ClientMessage;
    event.xclient.window = id;
    event.xclient.message_type = atoms[message];
    event.xclient.format = 32;
    event.xclient.data.l[0] = first;
    event.xclient.data.l[1] = second;
    event.xclient.data.l[3] = fourth;
    XSendEvent(display, DefaultRootWindow(display), False,
               SubstructureNotifyMask | SubstructureRedirectMask, &event);
}

static void present_now(Time time)
{
    Window id = presented < 0 ? None : windows[presented].id;

    presented = -1;
    if (id == None || lost)
        return;
    if (!is_supported(NET_ACTIVE_WINDOW)) { /* an old window manager: we may do it ourselves */
        XMapRaised(display, id);
        XSetInputFocus(display, id, RevertToParent, time);
        return;
    }
    /* 1: a program asks, and not a task bar */
    ask_manager(id, NET_ACTIVE_WINDOW, 1, (long)time, 0);
}

/* With an old window manager the keyboard can stay with another window of ours: the twm of NetBSD
 * leaves it with the main window as long as a tool window is open. The rules of X (ICCCM 4.1.7)
 * let a program move the keyboard from one of its windows to another, but not take it from other
 * programs. */
static void take_keyboard(int window, Time time)
{
    Window focus = None;
    int back;

    if (windows[window].kind == TTI_MENU)
        return;
    XGetInputFocus(display, &focus, &back);
    if (focus == windows[window].id || find_window(focus) < 0 ||
        is_supported(NET_ACTIVE_WINDOW))
        return;
    XSetInputFocus(display, windows[window].id, RevertToParent, time);
}

/* The window manager compares the time with that of the last key: who types somewhere else in
 * the meantime is not disturbed. Without one, the time is now, and only the server knows it. It
 * comes with the news about a change of our own. */
static void x_present(int window, const char *token)
{
    Time time = token == NULL ? last_time : (Time)strtoul(token, NULL, 10);

    if (lost)
        return;
    presented = window;
    if (time != CurrentTime) {
        present_now(time);
        return;
    }
    if (owner == None)
        owner = hidden_window();
    XChangeProperty(display, owner, atoms[ANSWER], XA_INTEGER, 32, PropModeAppend, NULL, 0);
}

/* If the server is lost, tt_wait() says so, and not this. */
static int x_has_fullscreen(void) { return lost || is_supported(NET_WM_STATE_FULLSCREEN); }

static void x_set_fullscreen(int window, int on)
{
    if (!lost) /* the last 1: a program asks */
        ask_manager(windows[window].id, NET_WM_STATE, on, (long)atoms[NET_WM_STATE_FULLSCREEN], 1);
}

static int x_own(int which)
{
    if (lost)
        return TT_ERROR_SERVER_LOST;
    if (owner == None)
        owner = hidden_window();
    owned_since[which] = last_time;
    XSetSelectionOwner(display, selection_name(which), owner, last_time);
    return XGetSelectionOwner(display, selection_name(which)) == owner ? 0 : TT_ERROR_SYSTEM;
}

static void stop_asking(void)
{
    if (asker != None)
        XDestroyWindow(display, asker);
    asker = None;
}

/* Every question has a window of its own. What comes too late then finds none. */
static int x_ask(int which, int window)
{
    (void)window;
    if (lost)
        return TT_ERROR_SERVER_LOST;
    stop_asking();
    asker = hidden_window();
    in_parts = 0;
    XConvertSelection(display, selection_name(which), atoms[UTF8_STRING], atoms[ANSWER], asker,
                      last_time);
    return 0;
}

/* Reads what the other program has put at our window, and takes it away: that is the
 * sign for the next part. Returns how much there was, or -1 if no more is wanted. */
static long read_answer(void)
{
    enum { WORDS = 16384 };
    long offset = 0;
    long length = 0;
    unsigned long count;
    unsigned long left = 0;

    do {
        unsigned char *bytes = NULL;
        Atom type = None;
        int format = 0;
        int wanted = 1;
        if (XGetWindowProperty(display, asker, atoms[ANSWER], offset, WORDS, False,
                               AnyPropertyType, &type, &format, &count, &left, &bytes) != Success)
            return -1;
        if (type == atoms[INCR] && !in_parts) {
            in_parts = 1;
            length = 1; /* only says that parts will come */
            left = 0;
        } else if (type == atoms[UTF8_STRING] && format == 8 && count > 0) {
            wanted = tti_clipboard_part((const char *)bytes, (int)count);
            length += (long)count;
            offset += WORDS;
        } else {
            left = 0;
        }
        if (bytes != NULL && format == 8)
            tti_editor_wipe((char *)bytes, (int)count); /* it may be a password */
        if (bytes != NULL)
            XFree(bytes);
        if (!wanted)
            return -1;
    } while (left > 0 && !lost);
    XDeleteProperty(display, asker, atoms[ANSWER]);
    return length;
}

static void handle_answer(const XSelectionEvent *event)
{
    long length;

    if (event->property == None) {
        tti_clipboard_end(0);
        stop_asking();
        return;
    }
    length = read_answer();
    if (in_parts && length >= 0)
        return;
    tti_clipboard_end(1);
    stop_asking();
}

static void handle_part(const XPropertyEvent *event)
{
    if (!in_parts || event->state != PropertyNewValue || event->atom != atoms[ANSWER])
        return;
    part_moved = 1;
    if (read_answer() > 0)
        return;
    tti_clipboard_end(1); /* an empty part is the end */
    stop_asking();
}

static void end_send(int send)
{
    int others = 0;

    for (int i = 0; i < SENDS_MOST; i++)
        others += i != send && sends[i].to == sends[send].to;
    if (others == 0 && !lost)
        XSelectInput(display, sends[send].to, NoEventMask);
    forget_send(send);
}

/* Who takes nothing away for so long does not come back. If our own program is slow, the other one
 * only waits for it. Milliseconds until then, or -1 if this one is not waited for. */
static int send_time_left(int send)
{
    enum { PATIENCE = 10000 };
    int64_t passed = tti_clock_ms() - sends[send].moved;

    if (sends[send].to == None || sends[send].is_waiting)
        return -1;
    return passed >= PATIENCE ? 0 : (int)(PATIENCE - passed);
}

static void end_old_sends(void)
{
    for (int i = 0; i < SENDS_MOST; i++)
        if (send_time_left(i) == 0)
            end_send(i);
}

/* The end of a send has to come also when nothing else happens: until then a helper that writes
 * the picture hangs. If the other program was gone before we looked at its window, the server does
 * not tell us that it is. */
static int x_patience(void)
{
    int least = -1;

    for (int i = 0; i < SENDS_MOST; i++) {
        int left = send_time_left(i);
        if (left >= 0 && (least < 0 || left < least))
            least = left;
    }
    return least;
}

static int find_send(Window window, Atom property)
{
    for (int i = 0; i < SENDS_MOST; i++)
        if (sends[i].to == window && sends[i].property == property)
            return i;
    return -1;
}

/* The program hears that it has to write the picture, and we read it from the other end. */
static int open_pipe(int send)
{
    int ends[2];

    if (pipe(ends) != 0)
        return TT_ERROR_SYSTEM;
    if (!tti_make_ours(ends[0])) {
        close(ends[0]);
        close(ends[1]);
        return TT_ERROR_SYSTEM;
    }
    if (tti_event_wanted(ends[1]) != 0) {
        close(ends[0]);
        return TT_ERROR_SYSTEM;
    }
    sends[send].has_pipe = 1;
    sends[send].pipe = ends[0];
    return 0;
}

/* Anybody can send us a request that names any window. None means a free place among the sends, and
 * for a window of ours we would change which events it gets. */
static int is_foreign(Window window)
{
    return window != None && window != owner && window != asker && find_window(window) < 0;
}

/* Without content it is only promised. 0 if it is on its way, or an error. Programs that never
 * take their text away must not stop others, so the one goes that has not moved for the longest
 * time when there is no room. */
static int start_send(Window window, Atom property, Atom type, const tti_pieces *content)
{
    int send = find_send(window, property);
    long length = 0; /* At least so much will come. */

    if (!is_foreign(window))
        return TT_ERROR_VALUE;
    if (send < 0)
        send = find_send(None, None);
    if (send < 0) {
        send = 0;
        for (int i = 1; i < SENDS_MOST; i++)
            send = sends[i].moved < sends[send].moved ? i : send;
    }
    if (sends[send].to != None)
        end_send(send);
    if (content == NULL ? open_pipe(send) != 0
                        : tti_pieces_part(content, 0, content->length, &sends[send].content) != 0)
        return TT_ERROR_MEMORY;
    if (content != NULL)
        length = content->length > INT32_MAX ? INT32_MAX : (long)content->length;
    sends[send].to = window;
    sends[send].property = property;
    sends[send].type = type;
    sends[send].moved = tti_clock_ms();
    XSelectInput(display, window, PropertyChangeMask | StructureNotifyMask);
    XChangeProperty(display, window, property, atoms[INCR], 32, PropModeReplace,
                    (unsigned char *)&length, 1);
    return 0;
}

/* This much of part[]. Nothing is the end. */
static void send_part(int send, int64_t length)
{
    XChangeProperty(display, sends[send].to, sends[send].property, sends[send].type, 8,
                    PropModeReplace, (unsigned char *)part, (int)length);
    part_moved = 1;
    sends[send].done += length;
    sends[send].moved = tti_clock_ms();
    sends[send].is_waiting = 0;
    if (length == 0)
        end_send(send);
}

/* Never more than one part is taken from the pipe, and only when the last one is gone. So whoever
 * writes the picture waits for who reads it, and it is nowhere as a whole. */
static void pass_on(int send)
{
    ssize_t length = read(sends[send].pipe, part, sizeof part);

    tti_unwatch(sends[send].pipe);
    sends[send].is_waiting = length < 0 && (errno == EAGAIN || errno == EINTR) &&
                             tti_watch_silently(sends[send].pipe) == 0;
    if (!sends[send].is_waiting)
        send_part(send, length < 0 ? 0 : length);
}

static void pass_all_on(void)
{
    for (int i = 0; i < SENDS_MOST; i++)
        if (sends[i].is_waiting)
            pass_on(i);
}

/* The other program has taken the last part. */
static void go_on_sending(const XPropertyEvent *event)
{
    int send = event->state == PropertyDelete ? find_send(event->window, event->atom) : -1;

    if (send < 0 || sends[send].to == None)
        return;
    if (sends[send].has_pipe)
        pass_on(send);
    else
        send_part(send, tti_pieces_copy(&sends[send].content, sends[send].done, part,
                                        sizeof part));
}

/* Another program wants what we have. */
static void answer_request(const XSelectionRequestEvent *request)
{
    int which = request->selection == atoms[CLIPBOARD] ? TTI_CLIPBOARD : TTI_SELECTED;
    Atom property = request->property != None ? request->property : request->target;
    const tti_pieces *content = tti_clipboard_content(which);
    int is_promised = tti_clipboard_is_promised(which);
    Atom type = atoms[tti_clipboard_is_picture(which) ? IMAGE_PNG : UTF8_STRING];
    /* Room for the request itself. */
    long most = (XExtendedMaxRequestSize(display) > 0 ? XExtendedMaxRequestSize(display)
                                                      : XMaxRequestSize(display)) * 4 - 100;
    char *all = NULL;
    XEvent answer = {0};

    answer.xselection.type = SelectionNotify;
    answer.xselection.requestor = request->requestor;
    answer.xselection.selection = request->selection;
    answer.xselection.target = request->target;
    answer.xselection.time = request->time;
    answer.xselection.property = property;
    if ((content == NULL && !is_promised) || request->selection != selection_name(which)) {
        answer.xselection.property = None;
    } else if (request->target == atoms[TARGETS]) {
        Atom targets[] = {atoms[TARGETS], atoms[TIMESTAMP], type};
        XChangeProperty(display, request->requestor, property, XA_ATOM, 32, PropModeReplace,
                        (unsigned char *)targets, 3);
    } else if (request->target == atoms[TIMESTAMP]) {
        long since = (long)owned_since[which];
        XChangeProperty(display, request->requestor, property, XA_INTEGER, 32, PropModeReplace,
                        (unsigned char *)&since, 1);
    } else if (request->target == type && !is_promised && content->length <= most &&
               content->length <= AT_ONCE && (all = malloc((size_t)content->length)) != NULL) {
        int length = (int)tti_pieces_copy(content, 0, all, content->length);
        XChangeProperty(display, request->requestor, property, type, 8, PropModeReplace,
                        (unsigned char *)all, length);
        free(all);
    } else if (request->target == type &&
               start_send(request->requestor, property, type, content) == 0) {
        /* The rest follows. */
    } else {
        answer.xselection.property = None;
    }
    XSendEvent(display, request->requestor, False, NoEventMask, &answer);
}

/* 1 if the event was about the clipboard. */
static int handle_clipboard(const XEvent *event)
{
    if (event->type == SelectionRequest) {
        if (event->xselectionrequest.owner == owner)
            answer_request(&event->xselectionrequest);
        return 1;
    }
    if (event->type == SelectionClear) {
        int which = event->xselectionclear.selection == atoms[CLIPBOARD] ? TTI_CLIPBOARD
                                                                         : TTI_SELECTED;
        /* We may have copied again since that happened. */
        if (XGetSelectionOwner(display, selection_name(which)) != owner)
            tti_clipboard_lost(which);
        return 1;
    }
    if (event->type == SelectionNotify) {
        if (asker != None && event->xselection.requestor == asker)
            handle_answer(&event->xselection);
        return 1;
    }
    if (event->type == DestroyNotify) { /* somebody else's: the text is not wanted any more */
        for (int i = 0; i < SENDS_MOST; i++)
            if (sends[i].to != None && sends[i].to == event->xdestroywindow.window)
                end_send(i);
        return 0;
    }
    if (event->type == PropertyNotify) {
        if (owner != None && event->xproperty.window == owner)
            present_now(event->xproperty.time);
        else if (asker != None && event->xproperty.window == asker)
            handle_part(&event->xproperty);
        else
            go_on_sending(&event->xproperty);
        return 1;
    }
    return 0;
}

/* ---- Events ---- */

/* Notes that the key went down or up. Returns 0 if it only repeats. */
static int note_key(const XKeyEvent *event)
{
    unsigned code = event->keycode % 256;
    int bit = 1 << (code % 8);
    /* Text from an input method comes as key 0, which nobody ever lets go. */
    int was_down = code != 0 && (keys_down[code / 8] & bit) != 0;

    if (event->type == KeyPress)
        keys_down[code / 8] = (unsigned char)(keys_down[code / 8] | bit);
    else
        keys_down[code / 8] = (unsigned char)(keys_down[code / 8] & ~bit);
    return event->type != KeyPress || !was_down;
}

/* The server says which keys are down, right after the keyboard came to us.
 * - From another window: a key that is down already may have opened ours, and
 *   must not count again.
 * - Back from a grab: only that keys were let go is news. A hotkey program may
 *   have looked at a key first and passed it on. Then it is down already, but
 *   its press comes after this. The price: a key that is still held when such
 *   a program ends gives one event here. Losing keys would be worse. */
static void note_all_keys(const unsigned char *down)
{
    for (size_t i = 0; i < sizeof keys_down; i++)
        keys_down[i] = focus_is_new ? down[i] : keys_down[i] & down[i];
    focus_is_new = 0;
}

/* While a question is open, it gets the keys of the window behind it. An old window manager can
 * leave the keyboard there, and a click brings it back there. Only the window that gets the key
 * knows how to make a letter of it. */
static Window typed_into(Window id)
{
    int window = find_window(id);

    return window < 0 ? id : windows[tti_window_with_keyboard(window)].id;
}

/* A program that was busy finds many repeats waiting. The cursor would run on after the
 * key was let go. So only the last one counts. */
static int is_followed_by_repeat(const XKeyEvent *event)
{
    XEvent next;

    if (XEventsQueued(display, QueuedAlready) == 0)
        return 0;
    XPeekEvent(display, &next);
    return next.type == KeyPress && next.xkey.keycode == event->keycode &&
           typed_into(next.xkey.window) == event->window;
}

static int modifiers_in(unsigned state)
{
    return (state & ShiftMask ? TT_SHIFT : 0) | (state & ControlMask ? TT_CTRL : 0) |
           (state & Mod1Mask ? TT_ALT : 0);
}

/* named: the window that has the keyboard, says X. */
static void handle_key(int window, int named, XKeyEvent *event, int is_repeat)
{
    int what = event->type == KeyRelease ? TTI_KEY_UP : is_repeat ? TTI_KEY_AGAIN : TTI_KEY_DOWN;
    int modifiers = modifiers_in(event->state);
    int key;
    KeySym keysym = NoSymbol;
    char buffer[64];
    char *more = NULL;
    const char *text = "";

    if (what != TTI_KEY_UP && windows[window].has_text && windows[window].typing != NULL)
        text = typed_text(window, event, buffer, sizeof buffer, &keysym, &more);
    else /* knows about Shift, Num Lock and the layout */
        XLookupString(event, buffer, sizeof buffer, &keysym, NULL);
    key = keysym == XK_Alt_L ? TTI_KEY_ALT : tti_key_from_keysym((uint32_t)keysym);
    /* Without an input method, plain letters still work. */
    if (windows[window].typing == NULL && key >= ' ' && key < 0x7F) {
        buffer[0] = (char)key;
        buffer[1] = '\0';
        text = buffer;
    }
    tti_key(named, what, (int)(event->keycode % 256), key, modifiers, text,
            (uint32_t)event->time);
    /* It may be a letter of a password. */
    if (more != NULL)
        tti_editor_wipe(more, (int)strlen(more));
    free(more);
    tti_editor_wipe(buffer, sizeof buffer);
}

static void handle_message(int window, XClientMessageEvent *event)
{
    if (event->message_type != atoms[WM_PROTOCOLS] || event->format != 32)
        return;
    if ((Atom)event->data.l[0] == atoms[WM_DELETE_WINDOW]) {
        tti_window_close_wanted(window);
    } else if ((Atom)event->data.l[0] == atoms[NET_WM_PING]) {
        XEvent answer;
        answer.xclient = *event;
        answer.xclient.window = DefaultRootWindow(display);
        XSendEvent(display, answer.xclient.window, False,
                   SubstructureNotifyMask | SubstructureRedirectMask, &answer);
    }
}

static int menu_is_open(void)
{
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (windows[i].id != 0 && windows[i].kind == TTI_MENU)
            return 1;
    return 0;
}

/* Another one has the focus, or nobody has it. Some window managers take it away and give it
 * back, for instance after a dialog. That is two steps, and we may look between them: so
 * nobody is asked again for a moment. Only an open menu ever waits here. */
static int has_lost_focus(int window)
{
    enum { TRIES = 5, PAUSE_MS = 10 };

    for (int i = 0;; i++) {
        Window now;
        int revert;
        int with_focus;
        XGetInputFocus(display, &now, &revert);
        with_focus = find_window(now);
        if (with_focus >= 0 && tti_window_with_keyboard(with_focus) == window)
            return 0;
        if ((now != None && now != PointerRoot) || i == TRIES || lost)
            return 1;
        poll(NULL, 0, PAUSE_MS);
    }
}

/* Another window has the focus now, but an open menu would go on taking all clicks. If we
 * are slow, it can even open after the user has gone.
 *
 * It is no reason that a hotkey program looks at a key. The event may be old, so the server
 * is asked who has the focus now.
 *
 * A list in a dialog also gets the keys of the window behind it, so that one may have it too. */
static void close_menus(int mode)
{
    if (mode != NotifyNormal && mode != NotifyWhileGrabbed)
        return;
    /* A submenu goes with its menu. */
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (windows[i].id != 0 && windows[i].kind == TTI_MENU &&
            windows[windows[i].owner].kind != TTI_MENU && has_lost_focus(windows[i].owner))
            tti_window_dismissed(i);
}

static int filter(int window, XEvent *event)
{
    (void)window;
    return XFilterEvent(event, None);
}

/* After a dead key, Xlib itself also takes the next key away if both give no letter. That may
 * be the key of a stop button. A program for typing (ibus, for instance) is different: it
 * needs Escape, or sends it back to us. */
static int is_swallowed(XKeyEvent *event)
{
    KeySym key = XLookupKeysym(event, 0);

    return input_method_is_xlib && (key == XK_Escape || (key >= XK_F1 && key <= XK_F12));
}

/* The input method takes the keys it needs, for instance a dead key, but only while a
 * text field has the keyboard: everywhere else, and in an open menu, a key is a key. */
static int is_filtered(XEvent *event)
{
    int window;

    if (input_method == NULL)
        return 0;
    if (event->type == KeyPress || event->type == KeyRelease) {
        window = find_window(event->xkey.window);
        if (window < 0 || !windows[window].has_text || menu_is_open())
            return 0;
    }
    return ask_method(filter, -1, event) &&
           (lost || event->type != KeyPress || !is_swallowed(&event->xkey));
}

static void note_time(const XEvent *event)
{
    if (event->type == KeyPress || event->type == KeyRelease)
        last_time = event->xkey.time;
    if (event->type == ButtonPress || event->type == ButtonRelease)
        last_time = event->xbutton.time;
}

/* No menu of ours had the pointer when this happened. If we were busy, that was long before we read
 * it: a menu that is closed by now was still open then. */
static int is_without_menu(const XAnyEvent *event)
{
    if (menu_is_open())
        return 0;
    if (menu_lingers && (long)(event->serial - menu_gone) >= 0)
        menu_lingers = 0;
    return !menu_lingers;
}

/* Our own menus grab the pointer, and that is not leaving. When others do, for instance to move
 * the window with Alt and the pointer, it is. Outside while something is held is not either, if the
 * moves go on coming, and so does the release. */
static int is_leaving(int window, const XEvent *event)
{
    if (event->xcrossing.mode != NotifyNormal)
        return is_without_menu(&event->xany);
    return !tti_pointer_holds(window) || !(menu_is_open() || press_has_pointer);
}

/* The button is up, or goes down only now. What is still held has missed that it was let go. */
static void let_go_of_all(void)
{
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (windows[i].id != 0)
            tti_pointer_lost(i);
}

static void handle(XEvent *event)
{
    int window;
    int named = find_window(event->xany.window);
    int is_repeat = 0;

    note_time(event);
    if (event->type == KeyPress || event->type == KeyRelease)
        event->xkey.window = typed_into(event->xkey.window);
    if (is_filtered(event))
        return;
    /* The window manager writes there what has become of a window. */
    if (event->type == PropertyNotify && find_window(event->xproperty.window) >= 0) {
        if (event->xproperty.atom == atoms[NET_WM_STATE])
            tti_window_fullscreen(find_window(event->xproperty.window),
                                  has_atom(event->xproperty.window, NET_WM_STATE,
                                           NET_WM_STATE_FULLSCREEN));
        return;
    }
    if (handle_clipboard(event))
        return;

    if (event->type == MappingNotify) {
        XRefreshKeyboardMapping(&event->xmapping);
        return;
    }
    if (event->type == KeymapNotify) {
        note_all_keys((const unsigned char *)event->xkeymap.key_vector);
        return;
    }
    if (event->type == FocusIn)
        focus_is_new = event->xfocus.mode == NotifyNormal ||
                       event->xfocus.mode == NotifyWhileGrabbed;
    /* Also for a window that is closed by now. */
    if (event->type == FocusOut)
        focus_is_given = 0;
    if (event->type == KeyPress || event->type == KeyRelease)
        is_repeat = !note_key(&event->xkey);
    if (is_repeat && is_followed_by_repeat(&event->xkey))
        return;
    window = find_window(event->xany.window);
    if (window < 0)
        return;
    switch (event->type) {
    case Expose:
        tti_window_exposed(window, (tti_rect){event->xexpose.x, event->xexpose.y,
                                              event->xexpose.width, event->xexpose.height});
        break;
    case ConfigureNotify:
        /* Any program can send this event, with any size. */
        if (event->xconfigure.width < 1 || event->xconfigure.width > TTI_PICTURE_SIDE_MOST ||
            event->xconfigure.height < 1 || event->xconfigure.height > TTI_PICTURE_SIDE_MOST)
            break;
        windows[window].width = event->xconfigure.width;
        windows[window].height = event->xconfigure.height;
        tti_window_resized(window, event->xconfigure.width, event->xconfigure.height, scale);
        break;
    case DestroyNotify:
        /* Not by us, or we would not know the window any more. */
        if (windows[window].kind == TTI_MENU)
            tti_window_dismissed(window);
        else
            tti_window_close_wanted(window);
        break;
    case ClientMessage: handle_message(window, &event->xclient); break;
    case KeyPress:
    case KeyRelease: handle_key(window, named, &event->xkey, is_repeat); break;
    case ButtonPress:
    case ButtonRelease:
        tti_modifiers(modifiers_in(event->xbutton.state));
        if (event->type == ButtonPress && event->xbutton.button <= Button3)
            take_keyboard(window, event->xbutton.time);
        if (event->type == ButtonPress && event->xbutton.button == Button1) {
            let_go_of_all();
            press_has_pointer = is_without_menu(&event->xany);
        }
        if (event->type == ButtonRelease && event->xbutton.button == Button1 &&
            !tti_pointer_holds(window))
            let_go_of_all(); /* a scroll bar of a list that was pulled as far as here */
        if (event->xbutton.button == Button1)
            tti_pointer(window, event->type == ButtonPress ? TTI_PRESS : TTI_RELEASE,
                        event->xbutton.x, event->xbutton.y, (uint32_t)event->xbutton.time);
        else if (event->type == ButtonPress && event->xbutton.button == Button2)
            tti_middle(window, event->xbutton.x, event->xbutton.y,
                       (uint32_t)event->xbutton.time);
        else if (event->type == ButtonPress && event->xbutton.button == Button3)
            tti_right(window, event->xbutton.x, event->xbutton.y,
                      (uint32_t)event->xbutton.time);
        else if (event->type == ButtonPress &&
                 (event->xbutton.button == Button4 || event->xbutton.button == Button5))
            tti_wheel(window, event->xbutton.x, event->xbutton.y,
                      event->xbutton.button == Button4 ? -TTI_WHEEL_STEP : TTI_WHEEL_STEP,
                      (uint32_t)event->xbutton.time);
        else if (event->type == ButtonPress &&
                 (event->xbutton.button == WHEEL_LEFT || event->xbutton.button == WHEEL_RIGHT))
            tti_wheel_across(window, event->xbutton.x, event->xbutton.y,
                             event->xbutton.button == WHEEL_LEFT ? -TTI_WHEEL_STEP
                                                                 : TTI_WHEEL_STEP,
                             (uint32_t)event->xbutton.time);
        break;
    case UnmapNotify: /* as an icon, for instance: the server takes the pointer from it */
        tti_pointer_lost(window);
        break;
    case MotionNotify: /* others, such as EnterNotify, do not know of a finger */
        if (!(event->xmotion.state & Button1Mask))
            let_go_of_all();
        tti_modifiers(modifiers_in(event->xmotion.state));
        tti_pointer(window, TTI_MOVE, event->xmotion.x, event->xmotion.y,
                    (uint32_t)event->xmotion.time);
        break;
    case EnterNotify:
        if (event->xcrossing.focus)
            tti_window_focused(window);
        break;
    case LeaveNotify:
        if (event->xcrossing.focus && !focus_is_given && event->xcrossing.mode == NotifyNormal)
            tti_keyboard_left(window);
        if (is_leaving(window, event))
            tti_pointer(window, TTI_LEAVE, event->xcrossing.x, event->xcrossing.y,
                        (uint32_t)event->xcrossing.time);
        break;
    case FocusIn:
        focus_is_given = event->xfocus.detail != NotifyPointer;
        tti_window_focused(window);
        break;
    case FocusOut:
        tti_keyboard_left(window);
        close_menus(event->xfocus.mode);
        break;
    default: break;
    }
}

static int x_receive(void)
{
    XEvent event;

    /* XPending() also sends what waits, and reads what has arrived. It has to be the last to
     * speak with the server: Xlib keeps what comes during another question, and then the
     * descriptor knows nothing of it. */
    part_moved = 0;
    do {
        if (input_method_gone && !lost)
            replace_input_method();
        while (!lost && XPending(display) > 0) {
            /* A fast program has always asked for the next part already. Without this, nobody
             * else would get a turn until all of a large text is over there. */
            if (part_moved) {
                XFlush(display);
                return lost ? TT_ERROR_SERVER_LOST : 1;
            }
            XNextEvent(display, &event);
            if (!lost)
                handle(&event);
        }
        /* Not before: if we were busy, their wish for more waits among the events. */
        if (!lost) {
            pass_all_on();
            end_old_sends();
        }
    } while (!lost && (input_method_gone || XPending(display) > 0));
    return lost ? TT_ERROR_SERVER_LOST : 0;
}

/* On X the window manager draws the title bar. */
static void x_drag(int window, int edges)
{
    (void)window;
    (void)edges;
}

const tti_carrier tti_carrier_x = {
    .name = "x",
    .connect = x_connect,
    .disconnect = x_disconnect,
    .descriptor = x_descriptor,
    .open = x_open,
    .close = x_close,
    .set_title = x_set_title,
    .set_least = x_set_least,
    .has_colours = x_has_colours,
    .send = x_send,
    .receive = x_receive,
    .text_input = x_text_input,
    .own = x_own,
    .ask = x_ask,
    .patience = x_patience,
    .drag = x_drag,
    .display_name = x_display_name,
    .start_token = x_start_token,
    .present = x_present,
    .has_fullscreen = x_has_fullscreen,
    .set_fullscreen = x_set_fullscreen,
};
