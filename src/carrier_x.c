/* The X carrier. The only file that knows X.
 *
 * It keeps to the conventions of the ICCCM and of the EWMH, so that window
 * managers treat our windows like any others. */
#include "carrier.h"
#include "twotone.h"

#include <X11/XKBlib.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    Window id; /* 0: not open */
    int kind, one_size;
    int width, height; /* pixels, as last reported by the server */
} x_window;

enum {
    WM_PROTOCOLS, WM_DELETE_WINDOW, NET_WM_PING, NET_WM_PID, NET_WM_NAME,
    UTF8_STRING, NET_WM_WINDOW_TYPE, NET_WM_WINDOW_TYPE_NORMAL, NET_WM_WINDOW_TYPE_DIALOG,
    NET_WM_WINDOW_TYPE_DROPDOWN_MENU, NET_WM_STATE, NET_WM_STATE_MODAL, ATOMS
};

static char *atom_names[ATOMS] = {
    "WM_PROTOCOLS", "WM_DELETE_WINDOW", "_NET_WM_PING", "_NET_WM_PID",
    "_NET_WM_NAME", "UTF8_STRING", "_NET_WM_WINDOW_TYPE", "_NET_WM_WINDOW_TYPE_NORMAL",
    "_NET_WM_WINDOW_TYPE_DIALOG", "_NET_WM_WINDOW_TYPE_DROPDOWN_MENU", "_NET_WM_STATE",
    "_NET_WM_STATE_MODAL",
};

static Display *display;
static GC pen;
static int scale;
static int lost;
static Atom atoms[ATOMS];
static x_window windows[TTI_WINDOWS_MOST];
static unsigned char keys_down[256 / 8];
static int focus_is_new; /* it came from another window, not from a grab */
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
/* Without this Xlib calls exit() when the server goes away. */
static void on_lost(Display *where, void *data)
{
    (void)where;
    (void)data;
    lost = 1;
}
#endif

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

static void x_disconnect(void)
{
    if (!lost)
        XFreeGC(display, pen);
    XCloseDisplay(display);
    XSetErrorHandler(other_error_handler);
    XSetIOErrorHandler(other_io_handler);
    display = NULL;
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
    focus_is_new = 0;
    other_error_handler = XSetErrorHandler(on_error);
    other_io_handler = XSetIOErrorHandler(on_io_error);
#ifdef TWOTONE_X_EXIT_HANDLER
    XSetIOErrorExitHandler(display, on_lost, NULL);
#endif
    XInternAtoms(display, atom_names, ATOMS, False, atoms);
    screen = DefaultScreen(display);
    pen = XCreateGC(display, RootWindow(display, screen), 0, NULL);
    XSetForeground(display, pen, BlackPixel(display, screen));
    XSetBackground(display, pen, WhitePixel(display, screen));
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
    hints.flags = PMinSize;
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
    if (opening->kind == TTI_DIALOG) {
        XSetTransientForHint(display, id, windows[opening->owner].id);
        set_atom(id, NET_WM_WINDOW_TYPE, NET_WM_WINDOW_TYPE_DIALOG);
        set_atom(id, NET_WM_STATE, NET_WM_STATE_MODAL);
    } else {
        set_atom(id, NET_WM_WINDOW_TYPE, NET_WM_WINDOW_TYPE_NORMAL);
    }
}

/* Below its title, but on the screen. */
static void place_menu(int window, const tti_opening *opening, int width, int height, int *x,
                       int *y)
{
    int owner_x = 0;
    int owner_y = 0;
    int screen = DefaultScreen(display);
    tti_rect anchor = opening->anchor;
    Window child;

    XTranslateCoordinates(display, windows[opening->owner].id, RootWindow(display, screen), 0, 0,
                          &owner_x, &owner_y, &child);
    *x = owner_x + anchor.x * scale;
    *y = owner_y + (anchor.y + anchor.height) * scale;
    if (*x + width > DisplayWidth(display, screen))
        *x = DisplayWidth(display, screen) - width;
    if (*y + height > DisplayHeight(display, screen))
        *y -= height + anchor.height * scale;
    if (*x < 0)
        *x = 0;
    if (*y < 0)
        *y = 0;
    tti_window_placed(window, *x - owner_x, *y - owner_y);
}

/* While a menu is open, it gets all clicks and keys, also those outside of our
 * windows. */
static int grab(Window id)
{
    unsigned events = ButtonPressMask | ButtonReleaseMask | PointerMotionMask;

    if (XGrabPointer(display, id, True, events, GrabModeAsync, GrabModeAsync, None, None,
                     CurrentTime) != GrabSuccess)
        return 0;
    /* If this fails, keys still come to the window that owns the menu. */
    XGrabKeyboard(display, id, True, GrabModeAsync, GrabModeAsync, CurrentTime);
    return 1;
}

static void x_close(int window)
{
    if (!lost)
        XDestroyWindow(display, windows[window].id); /* a grab ends with it */
    memset(&windows[window], 0, sizeof windows[window]);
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
    w->width = opening->width * scale;
    w->height = opening->height * scale;
    if (w->width > TTI_PICTURE_SIDE_MOST || w->height > TTI_PICTURE_SIDE_MOST)
        return TT_ERROR_VALUE;
    /* No background: the server would paint it before our picture arrives. */
    attributes.background_pixmap = None;
    attributes.bit_gravity = NorthWestGravity;
    attributes.override_redirect = opening->kind == TTI_MENU;
    attributes.save_under = opening->kind == TTI_MENU;
    attributes.event_mask = ExposureMask | StructureNotifyMask | KeyPressMask | KeyReleaseMask |
                            ButtonPressMask | ButtonReleaseMask | PointerMotionMask |
                            LeaveWindowMask | FocusChangeMask | KeymapStateMask;
    if (opening->kind == TTI_MENU)
        place_menu(window, opening, w->width, w->height, &x, &y);
    w->id = XCreateWindow(display, DefaultRootWindow(display), x, y, (unsigned)w->width,
                          (unsigned)w->height, 0, CopyFromParent, InputOutput, CopyFromParent,
                          CWBackPixmap | CWBitGravity | CWOverrideRedirect | CWSaveUnder |
                              CWEventMask,
                          &attributes);
    if (opening->kind == TTI_MENU) {
        set_atom(w->id, NET_WM_WINDOW_TYPE, NET_WM_WINDOW_TYPE_DROPDOWN_MENU);
        XMapRaised(display, w->id);
        if (!grab(w->id)) {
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

/* One bit per pixel goes to the server; it puts in the two colours itself. */
static int x_send(int window, const tti_picture *picture, tti_rect pixels)
{
    XImage image = {0};

    if (lost)
        return TT_ERROR_SERVER_LOST;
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
    return 1;
}

/* Notes that the key went down or up. Returns 0 if it only repeats. */
static int note_key(const XKeyEvent *event)
{
    unsigned code = event->keycode % 256;
    int bit = 1 << (code % 8);
    int was_down = (keys_down[code / 8] & bit) != 0;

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

static void handle_key(int window, XKeyEvent *event)
{
    unsigned code = event->keycode % 256;
    int down = event->type == KeyPress;
    int modifiers = 0;
    KeySym keysym = NoSymbol;
    char text[8];

    if (event->state & ShiftMask)
        modifiers |= TT_SHIFT;
    if (event->state & ControlMask)
        modifiers |= TT_CTRL;
    if (event->state & Mod1Mask)
        modifiers |= TT_ALT;
    /* Knows about Shift, Num Lock and the layout. */
    XLookupString(event, text, sizeof text, &keysym, NULL);
    if (keysym == XK_Alt_L)
        tti_key(window, down, (int)code, TTI_KEY_ALT, modifiers, (uint32_t)event->time);
    else
        tti_key(window, down, (int)code, tti_key_from_keysym((uint32_t)keysym), modifiers,
                (uint32_t)event->time);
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

static void handle(XEvent *event)
{
    int window;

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
    if ((event->type == KeyPress || event->type == KeyRelease) && !note_key(&event->xkey))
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
    case KeyRelease: handle_key(window, &event->xkey); break;
    case ButtonPress:
    case ButtonRelease:
        if (event->xbutton.button == Button1)
            tti_pointer(window, event->type == ButtonPress ? TTI_PRESS : TTI_RELEASE,
                        event->xbutton.x, event->xbutton.y, (uint32_t)event->xbutton.time);
        else if (event->type == ButtonPress &&
                 (event->xbutton.button == Button4 || event->xbutton.button == Button5))
            tti_wheel(window, event->xbutton.x, event->xbutton.y,
                      event->xbutton.button == Button4 ? -TTI_WHEEL_STEP : TTI_WHEEL_STEP,
                      (uint32_t)event->xbutton.time);
        break;
    case MotionNotify:
        tti_pointer(window, TTI_MOVE, event->xmotion.x, event->xmotion.y,
                    (uint32_t)event->xmotion.time);
        break;
    case LeaveNotify:
        /* Our own menus grab the pointer, and that is not leaving. When others
         * do, for instance to move the window with Alt and the pointer, it is. */
        if (event->xcrossing.mode == NotifyNormal || !menu_is_open())
            tti_pointer(window, TTI_LEAVE, event->xcrossing.x, event->xcrossing.y,
                        (uint32_t)event->xcrossing.time);
        break;
    case FocusOut: tti_keyboard_left(window); break;
    default: break;
    }
}

static int x_receive(void)
{
    XEvent event;

    /* XPending() also sends what waits, and reads what has arrived. */
    while (!lost && XPending(display) > 0) {
        XNextEvent(display, &event);
        if (!lost)
            handle(&event);
    }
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
    .send = x_send,
    .receive = x_receive,
    .drag = x_drag,
};
