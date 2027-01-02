/* The X carrier, seen from outside through a second connection: properties,
 * pixels, sizes and the messages of a window manager. */
#include "check.h"
#include "clipboard.h"
#include "field.h"
#include "input.h"
#include "item.h"
#include "paint.h"
#include "twotone.h"
#include "window.h"

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static Display *outside;
static tt_event last;

static void settle(void)
{
    tt_event event;

    XSync(outside, False);
    while (tt_wait(&event, 150) > 0)
        last = event;
    XSync(outside, False);
}

static Window find_window(const char *title)
{
    Window root;
    Window parent;
    Window *children;
    unsigned count;
    Window found = 0;

    XQueryTree(outside, DefaultRootWindow(outside), &root, &parent, &children, &count);
    for (unsigned i = 0; i < count; i++) {
        Atom type;
        int format;
        unsigned long length;
        unsigned long rest;
        unsigned char *name = NULL;
        XGetWindowProperty(outside, children[i], XInternAtom(outside, "_NET_WM_NAME", False), 0,
                           100, False, XInternAtom(outside, "UTF8_STRING", False), &type, &format,
                           &length, &rest, &name);
        if (name != NULL && strcmp((char *)name, title) == 0)
            found = children[i];
        XFree(name);
    }
    XFree(children);
    return found;
}

static void check_colour(Window window, int x, int y, unsigned long colour)
{
    XImage *image = XGetImage(outside, window, x, y, 1, 1, AllPlanes, ZPixmap);

    CHECK(image != NULL);
    if (image != NULL) {
        CHECK(XGetPixel(image, 0, 0) == colour);
        XDestroyImage(image);
    }
}

static void check_size(Window window, int width, int height)
{
    XWindowAttributes attributes;

    CHECK(XGetWindowAttributes(outside, window, &attributes));
    CHECK(attributes.width == width && attributes.height == height);
    CHECK(attributes.map_state == IsViewable);
}

/* What an old window manager shows. */
static void check_old_name(Window window, const char *title)
{
    XTextProperty property;
    char **list = NULL;
    int count = 0;

    CHECK(XGetWMName(outside, window, &property));
    Xutf8TextPropertyToTextList(outside, &property, &list, &count);
    CHECK(count == 1 && strcmp(list[0], title) == 0);
    XFreeStringList(list);
    XFree(property.value);
}

/* What a window manager sends when the user closes the window. */
static void want_closed(Window window)
{
    XEvent message = {0};

    message.xclient.type = ClientMessage;
    message.xclient.window = window;
    message.xclient.message_type = XInternAtom(outside, "WM_PROTOCOLS", False);
    message.xclient.format = 32;
    message.xclient.data.l[0] = (long)XInternAtom(outside, "WM_DELETE_WINDOW", False);
    XSendEvent(outside, window, False, NoEventMask, &message);
}

static void check_scale(int scale)
{
    char text[2] = {(char)('0' + scale), '\0'};
    unsigned long white;
    unsigned long black;
    XSizeHints hints;
    long given;
    Window window;
    int handle;

    setenv("TT_SCALE", text, 1);
    CHECK(tt_init(TT_API_1) == 0);
    handle = tt_window("Žvirblis", 2);
    CHECK(tt_show(handle) == 0);
    settle();
    window = find_window("Žvirblis");
    CHECK(window != 0);
    if (window == 0)
        exit(1);
    check_old_name(window, "Žvirblis");
    white = WhitePixel(outside, 0);
    black = BlackPixel(outside, 0);
    check_size(window, 240 * scale, 120 * scale);
    CHECK(XGetWMNormalHints(outside, window, &hints, &given));
    CHECK(hints.min_width == 240 * scale && hints.min_height == 120 * scale);
    CHECK((hints.flags & PBaseSize) != 0 && hints.base_width == 0 && hints.base_height == 0);
    check_colour(window, 0, 0, white);
    check_colour(window, 240 * scale - 1, 120 * scale - 1, white);

    /* Larger, not a multiple of the scale, and all of it is drawn. */
    XResizeWindow(outside, window, 401, 299);
    settle();
    check_size(window, 401, 299);
    check_colour(window, 400, 298, white);
    /* Something lay on top of it, and is gone. */
    XSetForeground(outside, DefaultGC(outside, 0), black);
    XFillRectangle(outside, window, DefaultGC(outside, 0), 0, 0, 100, 100);
    check_colour(window, 50, 50, black);
    XClearArea(outside, window, 0, 0, 100, 100, True);
    settle();
    check_colour(window, 50, 50, white);

    want_closed(window);
    memset(&last, 0, sizeof last);
    settle();
    CHECK(last.type == TT_EVENT_CLOSE && last.window == handle);
    CHECK(find_window("Žvirblis") == window); /* the program decides */
    CHECK(tt_close(handle) == 0);
    settle();
    CHECK(find_window("Žvirblis") == 0);
    tt_quit();
}

static void send_size(Window window, int width, int height)
{
    XEvent event;

    memset(&event, 0, sizeof event);
    event.xconfigure.type = ConfigureNotify;
    event.xconfigure.event = event.xconfigure.window = window;
    event.xconfigure.width = width;
    event.xconfigure.height = height;
    XSendEvent(outside, window, False, StructureNotifyMask, &event);
}

/* Any program can send these. */
static void check_hostile_events(void)
{
    static const int sizes[][2] = {{0, 0}, {0, 100}, {-1, 100}, {65535, 100}, {40000, 40000}};
    Window window;
    int handle;

    CHECK(tt_init(TT_API_1) == 0);
    handle = tt_window("Hostile", 2);
    CHECK(tt_show(handle) == 0);
    settle();
    window = find_window("Hostile");
    for (int i = 0; i < 5; i++) {
        send_size(window, sizes[i][0], sizes[i][1]);
        XSync(outside, False);
        CHECK(tt_wait(&last, 50) == 0);
        /* It still draws. */
        XClearArea(outside, window, 0, 0, 0, 0, True);
        settle();
        check_colour(window, 50, 50, WhitePixel(outside, 0));
    }
    /* Destroyed from outside: as if the user had closed it. */
    XDestroyWindow(outside, window);
    memset(&last, 0, sizeof last);
    settle();
    CHECK(last.type == TT_EVENT_CLOSE && last.window == handle);
    CHECK(tt_close(handle) == 0);
    CHECK(tt_show(tt_window("After", 2)) == 0);
    settle();
    CHECK(find_window("After") != 0);
    tt_quit();
}

/* The keyboard comes with this mode, a key is down already, and then its press
 * arrives. Returns how many events the program gets. */
static int press_after_focus(Window window, int mode, int code)
{
    XEvent event;
    int count = 0;

    memset(&event, 0, sizeof event);
    event.xfocus.type = FocusIn;
    event.xfocus.window = window;
    event.xfocus.mode = mode;
    XSendEvent(outside, window, False, NoEventMask, &event);
    memset(&event, 0, sizeof event);
    event.xkeymap.type = KeymapNotify;
    event.xkeymap.window = window;
    event.xkeymap.key_vector[code / 8] = (char)(1 << code % 8);
    XSendEvent(outside, window, False, NoEventMask, &event);
    for (int down = 1; down >= 0; down--) {
        memset(&event, 0, sizeof event);
        event.xkey.type = down ? KeyPress : KeyRelease;
        event.xkey.window = window;
        event.xkey.root = DefaultRootWindow(outside);
        event.xkey.keycode = (unsigned)code;
        XSendEvent(outside, window, False, NoEventMask, &event);
    }
    XSync(outside, False);
    while (tt_wait(&last, 100) > 0)
        count += last.type == TT_EVENT_KEY;
    return count;
}

static void check_keys_that_are_down(void)
{
    int code = XKeysymToKeycode(outside, XK_a);
    Window window;

    CHECK(tt_init(TT_API_1) == 0);
    CHECK(tt_show(tt_window("Keys", 2)) == 0);
    settle();
    window = find_window("Keys");
    /* It was pressed elsewhere and only repeats here. */
    CHECK(press_after_focus(window, NotifyNormal, code) == 0);
    /* A hotkey program looked at it first and passed it on. */
    CHECK(press_after_focus(window, NotifyUngrab, code) == 1);
    CHECK(press_after_focus(window, NotifyUngrab, code) == 1);
    tt_quit();
}

/* Menus are the only windows that the window manager is not asked about. */
static Window find_menu(void)
{
    Window root;
    Window parent;
    Window *children;
    unsigned count;
    Window result = None;

    XQueryTree(outside, DefaultRootWindow(outside), &root, &parent, &children, &count);
    for (unsigned i = 0; i < count; i++) {
        XWindowAttributes about;
        if (XGetWindowAttributes(outside, children[i], &about) && about.override_redirect &&
            about.map_state == IsViewable)
            result = children[i];
    }
    XFree(children);
    return result;
}

static int is_menu_open(void) { return find_menu() != None; }

/* On the screen, from the left or from above. */
static int middle_of(Window window, int is_down)
{
    XWindowAttributes about;
    Window child;
    int x;
    int y;

    XGetWindowAttributes(outside, window, &about);
    XTranslateCoordinates(outside, window, DefaultRootWindow(outside), 0, 0, &x, &y, &child);
    return is_down ? y + about.height / 2 : x + about.width / 2;
}

/* An open menu does not take the keyboard from other programs. And some window managers take
 * the focus away and give it back at once. */
static void check_focus_and_menu(void)
{
    int code = XKeysymToKeycode(outside, XK_F10);
    Window other = XCreateSimpleWindow(outside, DefaultRootWindow(outside), 900, 600, 50, 50, 0, 0,
                                       0);
    Window window;
    int handle;
    int question;
    int list;

    XMapWindow(outside, other);
    CHECK(tt_init(TT_API_1) == 0);
    handle = tt_window("Focus", 2);
    tt_menu_item(tt_menu(handle, "File"), "Quit");
    CHECK(tt_show(handle) == 0);
    settle();
    window = find_window("Focus");
    XMoveWindow(outside, window, 300, 200);
    XSetInputFocus(outside, window, RevertToNone, CurrentTime);
    settle();
    press_after_focus(window, NotifyUngrab, code);
    CHECK(is_menu_open());
    CHECK(XGrabKeyboard(outside, DefaultRootWindow(outside), False, GrabModeAsync, GrabModeAsync,
                        CurrentTime) == GrabSuccess);
    XUngrabKeyboard(outside, CurrentTime);
    settle();
    CHECK(is_menu_open());
    XSetInputFocus(outside, None, RevertToNone, CurrentTime);
    XSetInputFocus(outside, window, RevertToNone, CurrentTime);
    settle();
    CHECK(is_menu_open());
    /* The same in two steps that another program takes, as a window manager would. */
    for (int i = 0; i < 40; i++) {
        pid_t child = fork();
        if (child == 0) {
            Display *manager = XOpenDisplay(NULL);
            XSetInputFocus(manager, None, RevertToNone, CurrentTime);
            XSync(manager, False);
            XSetInputFocus(manager, window, RevertToNone, CurrentTime);
            XSync(manager, False);
            _exit(0);
        }
        CHECK(child > 0);
        while (waitpid(child, NULL, WNOHANG) == 0)
            tt_wait(&last, 1);
        settle();
        CHECK(is_menu_open());
    }
    /* This time the user is really gone. */
    XSetInputFocus(outside, None, RevertToNone, CurrentTime);
    settle();
    CHECK(!is_menu_open());

    /* Without a focus, the window under the pointer gets the keys. Here that is the menu. */
    XSetInputFocus(outside, PointerRoot, RevertToNone, CurrentTime);
    XWarpPointer(outside, None, window, 0, 0, 0, 0, 20, 60);
    settle();
    press_after_focus(window, NotifyUngrab, code);
    CHECK(is_menu_open());
    XSetInputFocus(outside, other, RevertToNone, CurrentTime);
    settle();
    CHECK(!is_menu_open());
    /* A list in a dialog, opened while the window behind it has the focus. */
    XSetInputFocus(outside, window, RevertToNone, CurrentTime);
    question = tt_dialog(handle, "Question");
    list = tt_dropdown(question);
    CHECK(tt_add(list, "One") >= 0 && tt_set_focus(list) == 0);
    CHECK(tt_show(question) == 0);
    settle();
    /* Over the middle of its window. */
    CHECK(middle_of(find_window("Question"), 0) == middle_of(window, 0) &&
          middle_of(find_window("Question"), 1) == middle_of(window, 1) + 1);
    XSetInputFocus(outside, window, RevertToNone, CurrentTime);
    settle();
    press_after_focus(window, NotifyUngrab, XKeysymToKeycode(outside, XK_space));
    CHECK(is_menu_open());
    XSetInputFocus(outside, other, RevertToNone, CurrentTime);
    settle();
    CHECK(!is_menu_open());
    XDestroyWindow(outside, other);
    tt_quit();
}

/* Time 0 is now. */
static void press(Window window, Time time)
{
    XEvent event;

    memset(&event, 0, sizeof event);
    event.xbutton.type = ButtonPress;
    event.xbutton.window = window;
    event.xbutton.button = Button1;
    event.xbutton.time = time;
    XSendEvent(outside, window, False, ButtonPressMask, &event);
    event.xbutton.type = ButtonRelease;
    XSendEvent(outside, window, False, ButtonReleaseMask, &event);
    settle();
}

static Time key_time; /* of the next ones, or CurrentTime */

static void send_key(Window window, int type, int code)
{
    XEvent event;

    memset(&event, 0, sizeof event);
    event.xkey.type = type;
    event.xkey.window = window;
    event.xkey.root = DefaultRootWindow(outside);
    event.xkey.same_screen = True;
    event.xkey.keycode = (unsigned)code;
    event.xkey.time = key_time;
    XSendEvent(outside, window, False, type == KeyPress ? KeyPressMask : KeyReleaseMask, &event);
}

static void type_key(Window window, int code)
{
    send_key(window, KeyPress, code);
    send_key(window, KeyRelease, code);
    settle();
}

static int has_keyboard(Window window)
{
    Window focus;
    int back;

    XGetInputFocus(outside, &focus, &back);
    return focus == window;
}

/* An old window manager that gives the keyboard to one window only: a click takes it to another
 * one of ours, but never away from other programs, or behind the back of a modern one. */
static void check_click_brings_keyboard(void)
{
    Window root = DefaultRootWindow(outside);
    Atom supported = XInternAtom(outside, "_NET_SUPPORTED", False);
    Atom active = XInternAtom(outside, "_NET_ACTIVE_WINDOW", False);
    Window stranger = XCreateSimpleWindow(outside, root, 600, 400, 50, 50, 0, 0, 0);
    Window first;
    Window second;
    int handle;

    CHECK(tt_init(TT_API_1) == 0);
    handle = tt_window("First", 2);
    tt_menu_item(tt_menu(handle, "File"), "Quit");
    CHECK(tt_show(handle) == 0);
    CHECK(tt_show(tt_window("Second", 2)) == 0);
    XMapWindow(outside, stranger);
    settle();
    first = find_window("First");
    second = find_window("Second");
    XSetInputFocus(outside, first, RevertToParent, CurrentTime);
    settle();
    press(first, CurrentTime);
    CHECK(has_keyboard(first));
    press(second, 1); /* long before the keyboard came here */
    CHECK(has_keyboard(first));
    press(second, CurrentTime);
    CHECK(has_keyboard(second));
    XSetInputFocus(outside, stranger, RevertToParent, CurrentTime);
    press(first, CurrentTime);
    CHECK(has_keyboard(stranger));
    XSetInputFocus(outside, first, RevertToParent, CurrentTime);
    settle();
    type_key(first, XKeysymToKeycode(outside, XK_F10));
    CHECK(is_menu_open());
    press(find_menu(), CurrentTime); /* a menu gets the keys of its window */
    CHECK(has_keyboard(first));
    XSetInputFocus(outside, first, RevertToParent, CurrentTime);
    XChangeProperty(outside, root, supported, XA_ATOM, 32, PropModeReplace,
                    (unsigned char *)&active, 1);
    settle();
    press(second, CurrentTime);
    CHECK(has_keyboard(first));
    XDeleteProperty(outside, root, supported);
    XDestroyWindow(outside, stranger);
    tt_quit();
}

static int knows_keyboard(int handle) { return tti_windows[tti_window_find(handle)].has_keyboard; }

/* A question gets the letters of the window behind it, also those that only an input method
 * knows: a click on the window behind can leave the keyboard there. */
static void check_letters_for_question(void)
{
    int code = XKeysymToKeycode(outside, XK_F12); /* any that is there on every keyboard */
    KeySym before = XK_F12;
    KeySym e_acute = XK_eacute;
    char answer[20] = "";
    Window stranger = XCreateSimpleWindow(outside, DefaultRootWindow(outside), 600, 400, 50, 50,
                                          0, 0, 0);
    int behind;
    int question;

    XMapWindow(outside, stranger);
    setenv("LC_ALL", "C.UTF-8", 1);
    XChangeKeyboardMapping(outside, code, 1, &e_acute, 1);
    XSync(outside, False);
    CHECK(tt_init(TT_API_1) == 0);
    behind = tt_window("Behind", 2);
    tt_button(behind, "Button");
    CHECK(tt_show(behind) == 0);
    question = tt_ask_line(behind, "Question", "");
    settle();
    XSetInputFocus(outside, find_window("Question"), RevertToParent, CurrentTime);
    settle();
    type_key(find_window("Question"), code);
    press(find_window("Behind"), CurrentTime);
    CHECK(has_keyboard(find_window("Behind")));
    type_key(find_window("Behind"), code);
    type_key(find_window("Behind"), XKeysymToKeycode(outside, XK_a));
    tt_answer(question, answer, sizeof answer);
    CHECK(strcmp(answer, "\303\251\303\251a") == 0);
    /* The library still knows that the window behind has the keyboard, and who gets its keys. */
    CHECK(knows_keyboard(question));
    XSetInputFocus(outside, stranger, RevertToParent, CurrentTime);
    settle();
    CHECK(!knows_keyboard(question));
    XSetInputFocus(outside, find_window("Behind"), RevertToParent, CurrentTime);
    settle();
    CHECK(knows_keyboard(question));
    type_key(find_window("Behind"), XKeysymToKeycode(outside, XK_Return));
    CHECK(find_window("Question") == None && knows_keyboard(behind));
    XDestroyWindow(outside, stranger);
    tt_quit();
    XChangeKeyboardMapping(outside, code, 1, &before, 1);
    XSync(outside, False);
    setenv("LC_ALL", "C", 1);
}

static int is_down(int button)
{
    return (tti_input_state(tti_item_find(button)) & TTI_PRESSED) != 0;
}

/* A dialog does the same with its keys, whether it has the keyboard itself or X has left that
 * with the window behind. */
static void check_keys_for_dialog(void)
{
    static const char *const holders[] = {"Dialog", "Behind"};
    int alt = XKeysymToKeycode(outside, XK_Alt_L);
    int escape = XKeysymToKeycode(outside, XK_Escape);
    int space = XKeysymToKeycode(outside, XK_space);
    Window stranger = XCreateSimpleWindow(outside, DefaultRootWindow(outside), 600, 400, 50, 50,
                                          0, 0, 0);
    int behind;
    int dialog;
    int button;

    XMapWindow(outside, stranger);
    CHECK(tt_init(TT_API_1) == 0);
    behind = tt_window("Behind", 2);
    tt_button(behind, "Button");
    CHECK(tt_show(behind) == 0);
    dialog = tt_dialog(behind, "Dialog");
    tt_menu_item(tt_menu(dialog, "File"), "Quit");
    button = tt_button(dialog, "Press");
    CHECK(tt_show(dialog) == 0 && tt_set_focus(button) == 0);
    settle();
    for (int i = 0; i < 2; i++) {
        Window holder = find_window(holders[i]);

        XSetInputFocus(outside, holder, RevertToParent, CurrentTime);
        settle();
        type_key(holder, alt);
        CHECK(is_menu_open());
        type_key(holder, escape);
        CHECK(!is_menu_open());
        send_key(holder, KeyPress, space);
        settle();
        CHECK(is_down(button));
        XSetInputFocus(outside, stranger, RevertToParent, CurrentTime);
        settle();
        CHECK(!is_down(button));
    }
    /* If the keyboard only goes from the window behind to the dialog, nothing changes for it. */
    XSetInputFocus(outside, find_window("Behind"), RevertToParent, CurrentTime);
    settle();
    send_key(find_window("Behind"), KeyPress, space);
    settle();
    XSetInputFocus(outside, find_window("Dialog"), RevertToParent, CurrentTime);
    settle();
    CHECK(is_down(button));
    send_key(find_window("Dialog"), KeyRelease, space);
    settle();
    CHECK(last.type == TT_EVENT_PRESS && last.item == button);
    XDestroyWindow(outside, stranger);
    XSync(outside, False);
    tt_quit();
}

/* How many bytes another program finds in this property. It is deleted then, which asks for the
 * next part. -1: nothing is there */
static Atom part_type;
static long take_part(Window taker, Atom property)
{
    Atom type;
    int format;
    unsigned long count;
    unsigned long left;
    unsigned char *part = NULL;

    XGetWindowProperty(outside, taker, property, 0, 1 << 20, True, AnyPropertyType, &type,
                       &format, &count, &left, &part);
    if (part != NULL)
        XFree(part);
    XSync(outside, False);
    part_type = type;
    if (type == None)
        return -1;
    return type == XInternAtom(outside, "INCR", False) ? 0 : (long)count;
}

/* A long text goes in parts. The program is busy for more than ten seconds, and the other one
 * has asked for more meanwhile: it is not one of those that never take their text away. */
static void check_busy_while_sending(void)
{
    enum { LENGTH = 2000000, BUSY_AFTER = 3, BUSY_SECONDS = 11 };
    Window taker = XCreateSimpleWindow(outside, DefaultRootWindow(outside), 0, 0, 1, 1, 0, 0, 0);
    Atom property = XInternAtom(outside, "TAKEN", False);
    char *text = malloc(LENGTH + 1);
    long all = 0;
    long count;
    int area;

    CHECK(text != NULL);
    if (text == NULL)
        return;
    for (int i = 0; i < LENGTH; i++)
        text[i] = i % 50 == 49 ? '\n' : 'a';
    text[LENGTH] = '\0';
    CHECK(tt_init(TT_API_1) == 0);
    area = tt_area(tt_window("Sender", 2), text);
    CHECK(area > 0);
    free(text);
    tti_clipboard_offer(TTI_CLIPBOARD, &tti_items[tti_item_find(area)].field->editor.text, 0,
                        LENGTH);
    settle();
    XConvertSelection(outside, XInternAtom(outside, "CLIPBOARD", False),
                      XInternAtom(outside, "UTF8_STRING", False), property, taker, CurrentTime);
    XSync(outside, False);
    settle();
    CHECK(take_part(taker, property) == 0); /* it begins with an announcement */
    for (int parts = 1;; parts++) {
        settle();
        count = take_part(taker, property);
        if (count <= 0)
            break;
        all += count;
        if (parts == BUSY_AFTER)
            sleep(BUSY_SECONDS);
    }
    CHECK(count == 0 && all == LENGTH);
    XDestroyWindow(outside, taker);
    XSync(outside, False);
    tt_quit();
}

/* How many parts have come to this window since the last time. */
static int new_parts(Window taker)
{
    XEvent event;
    int parts = 0;

    XSync(outside, False);
    while (XCheckWindowEvent(outside, taker, PropertyChangeMask, &event))
        parts += event.xproperty.state == PropertyNewValue;
    return parts;
}

/* Does an event loop of the program's own go on? What another connection has asked for can take
 * a moment until it is here, so this waits for it. */
static int is_awake(int most_ms)
{
    int descriptors[4];
    struct pollfd waiting[4];
    int count = tt_descriptors(descriptors, 4);

    for (int i = 0; i < count; i++)
        waiting[i] = (struct pollfd){descriptors[i], POLLIN, 0};
    return poll(waiting, (nfds_t)count, most_ms) > 0;
}

/* This window wants so many parts, all at once. */
static void want_parts(Window taker, Atom property, int parts)
{
    XEvent event = {0};

    event.xproperty.type = PropertyNotify;
    event.xproperty.window = taker;
    event.xproperty.atom = property;
    event.xproperty.state = PropertyDelete;
    for (int i = 0; i < parts; i++)
        XSendEvent(outside, taker, False, PropertyChangeMask, &event);
    new_parts(taker); /* these events come to us, too */
}

/* A program that takes a large text faster than we give it has always asked for the next part
 * already. Ours gets its turn nevertheless, also with an event loop of its own, and the text
 * goes on. */
static void check_turns_while_sending(void)
{
    enum { LENGTH = 2000000, WANTED = 12, TURNS_LEAST = WANTED / 3 - 1, IN_TIME = 10000 };
    Window taker = XCreateSimpleWindow(outside, DefaultRootWindow(outside), 0, 0, 1, 1, 0, 0, 0);
    Atom property = XInternAtom(outside, "TAKEN", False);
    char *text = malloc(LENGTH + 1);
    int ends[2];
    int parts;
    int turns = 0;
    tt_event event;

    CHECK(text != NULL && pipe(ends) == 0);
    if (text == NULL)
        return;
    memset(text, 'a', LENGTH);
    text[LENGTH] = '\0';
    CHECK(tt_init(TT_API_1) == 0);
    CHECK(tt_show(tt_window("Giver", 2)) == 0);
    CHECK(tt_copy_text(text) == 0);
    free(text);
    XSelectInput(outside, taker, PropertyChangeMask);
    XConvertSelection(outside, XInternAtom(outside, "CLIPBOARD", False),
                      XInternAtom(outside, "UTF8_STRING", False), property, taker, CurrentTime);
    settle();
    CHECK(new_parts(taker) == 1); /* the announcement */

    want_parts(taker, property, WANTED);
    CHECK(is_awake(IN_TIME));
    CHECK(write(ends[1], "x", 1) == 1 && tt_watch(ends[0]) == 0);
    CHECK(tt_wait(&event, 0) == 1 && event.type == TT_EVENT_DESCRIPTOR);
    CHECK(tt_unwatch(ends[0]) == 0);
    parts = new_parts(taker);
    CHECK(parts <= 2);

    /* tt_wait() makes two steps with a part each, and one more if it was rung for. */
    do {
        while (tt_wait(&event, 0) > 0)
            ;
        parts += new_parts(taker);
        turns++;
    } while (parts < WANTED && is_awake(IN_TIME));
    CHECK(parts == WANTED && turns >= TURNS_LEAST);
    close(ends[0]);
    close(ends[1]);
    XDestroyWindow(outside, taker);
    XSync(outside, False);
    tt_quit();
}

/* Says to who asks for a text that it will come in parts. */
static void announce_parts(const XSelectionRequestEvent *asked)
{
    XEvent answer = {0};
    long length = 1000000;

    answer.xselection.type = SelectionNotify;
    answer.xselection.requestor = asked->requestor;
    answer.xselection.selection = asked->selection;
    answer.xselection.target = asked->target;
    answer.xselection.property = asked->property;
    answer.xselection.time = asked->time;
    XChangeProperty(outside, asked->requestor, asked->property,
                    XInternAtom(outside, "INCR", False), 32, PropModeReplace,
                    (unsigned char *)&length, 1);
    XSendEvent(outside, asked->requestor, False, NoEventMask, &answer);
}

/* The same for a large text that comes. What has arrived behind a part is with Xlib already, so
 * the connection does not wake an event loop for it: tt_wait() has to.
 * is_watching: the program watches something else, which comes between the two. */
static void check_turns_while_receiving(int is_watching)
{
    enum { IN_TIME = 10000 };
    Window giver = XCreateSimpleWindow(outside, DefaultRootWindow(outside), 0, 0, 1, 1, 0, 0, 0);
    Atom clipboard = XInternAtom(outside, "CLIPBOARD", False);
    XSelectionRequestEvent asked;
    XEvent event = {0};
    Window taker;
    tt_event got;
    int ends[2];
    int window;
    int area;

    CHECK(pipe(ends) == 0 && write(ends[1], "x", 1) == 1);
    CHECK(tt_init(TT_API_1) == 0);
    window = tt_window("Taker", 2);
    area = tt_area(window, "");
    CHECK(tt_show(window) == 0);
    settle();
    taker = find_window("Taker");
    XSetSelectionOwner(outside, clipboard, giver, CurrentTime);
    XSync(outside, False);
    tti_clipboard_ask(TTI_CLIPBOARD, tti_item_find(area));
    settle();
    CHECK(XCheckTypedWindowEvent(outside, giver, SelectionRequest, &event));
    asked = event.xselectionrequest;
    announce_parts(&asked);
    settle();

    /* A part, and in the same moment the user closes the window. */
    memset(&last, 0, sizeof last);
    XGrabServer(outside);
    XChangeProperty(outside, asked.requestor, asked.property, asked.target, 8, PropModeReplace,
                    (const unsigned char *)"part", 4);
    want_closed(taker);
    XUngrabServer(outside);
    XSync(outside, False);
    CHECK(is_awake(IN_TIME));
    if (is_watching) {
        CHECK(tt_watch(ends[0]) == 0);
        CHECK(tt_wait(&got, 0) == 1 && got.type == TT_EVENT_DESCRIPTOR);
        CHECK(tt_unwatch(ends[0]) == 0);
    }
    /* No waiting here: the server answered nobody until both were sent, and a later sign of it
     * would hide that tt_wait() has forgotten something. */
    do
        while (tt_wait(&got, 0) > 0)
            last = got;
    while (last.type != TT_EVENT_CLOSE && is_awake(0));
    CHECK(last.type == TT_EVENT_CLOSE);
    close(ends[0]);
    close(ends[1]);
    XDestroyWindow(outside, giver);
    XSync(outside, False);
    tt_quit();
}

/* What another program gets when it asks for the clipboard in this form: the bytes of a short
 * answer, or None as its type. */
static Atom ask_for(const char *form, unsigned char *bytes, unsigned long size, long *count)
{
    Window taker = XCreateSimpleWindow(outside, DefaultRootWindow(outside), 0, 0, 1, 1, 0, 0, 0);
    Atom property = XInternAtom(outside, "TAKEN", False);
    unsigned long length = 0;
    unsigned long left;
    unsigned char *data = NULL;
    Atom type = None;
    int format = 0;

    XConvertSelection(outside, XInternAtom(outside, "CLIPBOARD", False),
                      XInternAtom(outside, form, False), property, taker, CurrentTime);
    XSync(outside, False);
    settle();
    XGetWindowProperty(outside, taker, property, 0, 1000, False, AnyPropertyType, &type, &format,
                       &length, &left, &data);
    *count = (long)length;
    length *= format == 32 ? sizeof(long) : 1;
    memset(bytes, 0, size);
    if (data != NULL)
        memcpy(bytes, data, length < size ? length : size);
    XFree(data);
    XDestroyWindow(outside, taker);
    XSync(outside, False);
    return type;
}

/* Another program has copied something since the last key. Then ours comes too late, and says so.
 * Without any key it is taken, until the next one copies. */
static void check_refused_copy(void)
{
    Window other = XCreateSimpleWindow(outside, DefaultRootWindow(outside), 0, 0, 1, 1, 0, 0, 0);
    Atom clipboard = XInternAtom(outside, "CLIPBOARD", False);

    CHECK(tt_init(TT_API_1) == 0);
    CHECK(tt_show(tt_window("Late", 2)) == 0);
    settle();
    CHECK(tt_copy_text("without a key") == 0 && tti_clipboard_content(TTI_CLIPBOARD) != NULL);
    XSetSelectionOwner(outside, clipboard, other, CurrentTime);
    XSync(outside, False);
    CHECK(tt_copy_text("again") == 0);
    settle(); /* the news about the first one comes only now */
    CHECK(tti_clipboard_content(TTI_CLIPBOARD) != NULL);
    XSetSelectionOwner(outside, clipboard, other, CurrentTime);
    XSync(outside, False);
    settle();
    CHECK(tti_clipboard_content(TTI_CLIPBOARD) == NULL);
    key_time = 1;
    type_key(find_window("Late"), XKeysymToKeycode(outside, XK_F2));
    key_time = CurrentTime;
    CHECK(tt_copy_text("too late") == TT_ERROR_SYSTEM);
    CHECK(tti_clipboard_content(TTI_CLIPBOARD) == NULL);
    CHECK(XGetSelectionOwner(outside, clipboard) == other);
    XDestroyWindow(outside, other);
    XSync(outside, False);
    tt_quit();
}

/* More than goes at once. */
static void check_large_picture(Atom png)
{
    enum { SIDE = 700 };
    Window taker = XCreateSimpleWindow(outside, DefaultRootWindow(outside), 0, 0, 1, 1, 0, 0, 0);
    Atom property = XInternAtom(outside, "TAKEN", False);
    uint32_t *pixels = calloc(SIDE * SIDE, sizeof *pixels);
    long all = 0;
    long count;

    CHECK(pixels != NULL && tt_copy_picture(TT_PICTURE_RGB, SIDE, SIDE, SIDE * 4, pixels) == 0);
    free(pixels);
    XConvertSelection(outside, XInternAtom(outside, "CLIPBOARD", False), png, property, taker,
                      CurrentTime);
    XSync(outside, False);
    settle();
    CHECK(take_part(taker, property) == 0);
    do {
        settle();
        count = take_part(taker, property);
        CHECK(part_type == png);
        all += count;
    } while (count > 0);
    CHECK(count == 0 && all > SIDE * SIDE * 3);
    XDestroyWindow(outside, taker);
    XSync(outside, False);
}

static void check_copied_picture(void)
{
    static const unsigned char bits[] = {0x80, 0x01};
    Atom png = XInternAtom(outside, "image/png", False);
    Atom text = XInternAtom(outside, "UTF8_STRING", False);
    union {
        unsigned char bytes[200];
        Atom atoms[20];
    } got;
    long count;

    CHECK(tt_init(TT_API_1) == 0);
    CHECK(tt_show(tt_window("Copier", 2)) == 0);
    CHECK(tt_copy_picture(TT_PICTURE_BITS, 8, 2, 1, bits) == 0);
    CHECK(ask_for("TARGETS", got.bytes, sizeof got.bytes, &count) == XA_ATOM && count == 3);
    CHECK(got.atoms[2] == png);
    CHECK(ask_for("UTF8_STRING", got.bytes, sizeof got.bytes, &count) == None && count == 0);
    CHECK(ask_for("image/png", got.bytes, sizeof got.bytes, &count) == png);
    CHECK(count > 57 && memcmp(got.bytes, "\x89PNG\r\n\x1A\n", 8) == 0);
    CHECK(tt_copy_text("a name") == 0);
    CHECK(ask_for("TARGETS", got.bytes, sizeof got.bytes, &count) == XA_ATOM && count == 3);
    CHECK(got.atoms[2] == text);
    CHECK(ask_for("image/png", got.bytes, sizeof got.bytes, &count) == None && count == 0);
    CHECK(ask_for("UTF8_STRING", got.bytes, sizeof got.bytes, &count) == text && count == 6);
    CHECK(memcmp(got.bytes, "a name", 6) == 0);
    check_large_picture(png);
    tt_quit();
}

static int open_descriptors(void)
{
    int count = 0;

    for (int i = 0; i < 1000; i++)
        count += fcntl(i, F_GETFD) != -1;
    return count;
}

static void want_picture(Window taker, const char *property)
{
    XConvertSelection(outside, XInternAtom(outside, "CLIPBOARD", False),
                      XInternAtom(outside, "image/png", False),
                      XInternAtom(outside, property, False), taker, CurrentTime);
    XSync(outside, False);
}

/* settle() would close what comes with it. */
static int is_next(int type)
{
    while (tt_wait(&last, 5000) == 1)
        if (last.type == type)
            return 1;
    return 0;
}

/* The picture comes in parts from our program, when it has them, and the windows never wait. */
static void check_promised_parts(Window taker, Atom property)
{
    Atom png = XInternAtom(outside, "image/png", False);
    int fd;

    want_picture(taker, "TAKEN");
    CHECK(is_next(TT_EVENT_WANTED));
    fd = dup(last.fd);
    settle();
    CHECK(take_part(taker, property) == 0 && part_type == XInternAtom(outside, "INCR", False));
    settle();
    /* A loop of the program's own hears of the next part, too. */
    CHECK(take_part(taker, property) == -1 && tt_descriptors(NULL, 0) == 3);
    for (int i = 0; i < 2; i++) {
        CHECK(!is_awake(0) && write(fd, "part", 4) == 4 && is_awake(5000));
        settle();
        CHECK(take_part(taker, property) == 4 && part_type == png);
        settle();
    }
    CHECK(close(fd) == 0);
    settle();
    CHECK(take_part(taker, property) == 0 && part_type == png);
    CHECK(tt_descriptors(NULL, 0) == 2);
}

/* A program that does not care, and others that ask for ever. */
static void check_promise_not_kept(Window taker, Atom property, int open_before)
{
    enum { ASKED = 40, AT_ONCE = 8 };
    char name[20];
    int fd;

    want_picture(taker, "TAKEN");
    CHECK(is_next(TT_EVENT_WANTED));
    fd = last.fd;
    tt_wait(&last, 0);
    CHECK(fcntl(fd, F_GETFD) == -1);
    settle();
    CHECK(take_part(taker, property) == 0);
    settle();
    CHECK(take_part(taker, property) == 0 && part_type == XInternAtom(outside, "image/png", False));
    settle();
    CHECK(open_descriptors() == open_before);
    for (int i = 0; i < ASKED; i++) {
        snprintf(name, sizeof name, "TAKEN%d", i);
        want_picture(taker, name);
    }
    settle();
    CHECK(open_descriptors() <= open_before + AT_ONCE);
    XDestroyWindow(outside, taker);
    XSync(outside, False);
    settle();
    CHECK(open_descriptors() == open_before);
}

/* A request that names this window, as anybody can send it. */
static void forge_request(Window named)
{
    XEvent event = {0};
    Atom clipboard = XInternAtom(outside, "CLIPBOARD", False);
    Window giver = XGetSelectionOwner(outside, clipboard);

    event.xselectionrequest.type = SelectionRequest;
    event.xselectionrequest.owner = giver;
    event.xselectionrequest.requestor = named;
    event.xselectionrequest.selection = clipboard;
    event.xselectionrequest.target = XInternAtom(outside, "image/png", False);
    event.xselectionrequest.property = XInternAtom(outside, "TAKEN", False);
    XSendEvent(outside, giver, False, NoEventMask, &event);
    XSync(outside, False);
}

static void check_forged_requests(const char *title, int open_before)
{
    Window ours = find_window(title);
    Window giver = XGetSelectionOwner(outside, XInternAtom(outside, "CLIPBOARD", False));
    Window named[] = {None, None, ours, giver};
    XWindowAttributes before;
    XWindowAttributes after;

    CHECK(XGetWindowAttributes(outside, ours, &before) != 0);
    memset(&last, 0, sizeof last);
    for (size_t i = 0; i < sizeof named / sizeof named[0]; i++) {
        forge_request(named[i]);
        settle();
    }
    CHECK(last.type != TT_EVENT_WANTED && open_descriptors() == open_before);
    CHECK(XGetWindowAttributes(outside, ours, &after) != 0);
    CHECK(after.all_event_masks == before.all_event_masks);
}

/* Who asked is gone before we look, so the server never says that its window is. Whoever writes
 * the picture hears of it nevertheless, in one single wait in which nothing happens. */
static void check_asker_gone(void)
{
    enum { LONGER_THAN_PATIENCE = 12000 };
    Window taker = XCreateSimpleWindow(outside, DefaultRootWindow(outside), 0, 0, 1, 1, 0, 0, 0);
    void (*old)(int) = signal(SIGPIPE, SIG_IGN);
    int fd;

    want_picture(taker, "TAKEN");
    XDestroyWindow(outside, taker);
    XSync(outside, False);
    CHECK(is_next(TT_EVENT_WANTED));
    fd = dup(last.fd);
    CHECK(write(fd, "part", 4) == 4);
    while (tt_wait(&last, LONGER_THAN_PATIENCE) == 1)
        ;
    CHECK(write(fd, "part", 4) == -1 && errno == EPIPE);
    close(fd);
    signal(SIGPIPE, old);
}

static void check_offered_picture(void)
{
    Window taker = XCreateSimpleWindow(outside, DefaultRootWindow(outside), 0, 0, 1, 1, 0, 0, 0);
    Atom property = XInternAtom(outside, "TAKEN", False);
    int open_before = open_descriptors();
    union {
        unsigned char bytes[200];
        Atom atoms[20];
    } got;
    long count;

    CHECK(tt_init(TT_API_1) == 0);
    CHECK(tt_show(tt_window("Promises", 2)) == 0);
    CHECK(tt_offer_picture() == 0);
    settle();
    CHECK(ask_for("TARGETS", got.bytes, sizeof got.bytes, &count) == XA_ATOM && count == 3);
    CHECK(got.atoms[2] == XInternAtom(outside, "image/png", False));
    CHECK(ask_for("UTF8_STRING", got.bytes, sizeof got.bytes, &count) == None && count == 0);
    check_promised_parts(taker, property);
    check_promise_not_kept(taker, property, open_descriptors());
    check_forged_requests("Promises", open_descriptors());
    check_asker_gone();

    /* Another copy is the end of it, but not another offer, also if the end was not read yet. */
    CHECK(tt_copy_text("a name") == 0 && is_next(TT_EVENT_OFFER_OVER));
    CHECK(tt_offer_picture() == 0 && tt_copy_text("a name") == 0 && tt_offer_picture() == 0);
    CHECK(tt_offer_picture() == 0);
    memset(&last, 0, sizeof last);
    settle();
    CHECK(last.type != TT_EVENT_OFFER_OVER);

    /* Questions that nobody reads any more. */
    taker = XCreateSimpleWindow(outside, DefaultRootWindow(outside), 0, 0, 1, 1, 0, 0, 0);
    want_picture(taker, "TAKEN");
    want_picture(taker, "TAKEN2");
    want_picture(taker, "TAKEN3");
    CHECK(is_next(TT_EVENT_WANTED));
    tt_quit();
    CHECK(open_descriptors() == open_before);
    XDestroyWindow(outside, taker);
    XSync(outside, False);
}

/* The scale from the resource that desktops set. */
static void check_dpi(const char *resource, int scale)
{
    Window window;

    unsetenv("TT_SCALE");
    XChangeProperty(outside, DefaultRootWindow(outside), XA_RESOURCE_MANAGER, XA_STRING, 8,
                    PropModeReplace, (const unsigned char *)resource, (int)strlen(resource));
    XSync(outside, False);
    CHECK(tt_init(TT_API_1) == 0);
    CHECK(tt_show(tt_window("Dpi", 2)) == 0);
    settle();
    window = find_window("Dpi");
    CHECK(window != 0);
    if (window != 0)
        check_size(window, 240 * scale, 120 * scale);
    tt_quit();
}

static void check_class(Window window, const char *name)
{
    XClassHint class = {NULL, NULL};

    CHECK(window != 0 && XGetClassHint(outside, window, &class));
    if (class.res_name != NULL)
        CHECK(strcmp(class.res_name, name) == 0 && strcmp(class.res_class, name) == 0);
    XFree(class.res_name);
    XFree(class.res_class);
}

/* By the application ID a desktop finds the icon. */
static void check_application(void)
{
    int window;

    CHECK(tt_init(TT_API_1) == 0);
    window = tt_window("No name", 2);
    CHECK(tt_show(window) == 0);
    CHECK(tt_about(window, "Us", "", "") > 0);
    settle();
    check_class(find_window("No name"), "No name");
    check_class(find_window("About Us"), "No name");
    CHECK(tt_set_application("some-program") == 0);
    window = tt_window("Named", 2);
    CHECK(tt_show(window) == 0);
    CHECK(tt_about(window, "Them", "", "") > 0);
    settle();
    check_class(find_window("Named"), "some-program");
    check_class(find_window("About Them"), "some-program");
    tt_quit();
    CHECK(tt_init(TT_API_1) == 0);
    CHECK(tt_show(tt_window("Next", 2)) == 0);
    settle();
    check_class(find_window("Next"), "Next"); /* the name was forgotten */
    tt_quit();
}

/* The icon in all its sizes, against a picture in the file format PBM, as text. */
static void check_icon(Window window, const char *path, unsigned long ink, unsigned long paper)
{
    unsigned char *data = NULL;
    unsigned long count = 0;
    unsigned long left = 1;
    unsigned long at = 0;
    Atom type = None;
    int bits = 0;
    int is_ink[32][32];
    int wrong = 0;
    FILE *file = fopen(path, "r");

    CHECK(file != NULL);
    if (file == NULL)
        return;
    CHECK(fscanf(file, "P1 #%*[^\n] 32 32") == 0);
    for (int i = 0; i < 32 * 32; i++)
        CHECK(fscanf(file, "%d", &is_ink[i / 32][i % 32]) == 1);
    fclose(file);
    CHECK(XGetWindowProperty(outside, window, XInternAtom(outside, "_NET_WM_ICON", False), 0,
                             100000, False, XA_CARDINAL, &type, &bits, &count, &left,
                             &data) == Success);
    CHECK(type == XA_CARDINAL && bits == 32 && left == 0);
    CHECK(count == 3 * 2 + 32 * 32 * (1 + 4 + 9));
    for (unsigned long step = 1; step <= 3 && count == 3 * 2 + 32 * 32 * 14; step++) {
        const unsigned long *numbers = (const unsigned long *)data + at;
        CHECK(numbers[0] == 32 * step && numbers[1] == 32 * step);
        for (unsigned long i = 0; i < 32 * step * 32 * step; i++) {
            int dot = is_ink[i / (32 * step) / step][i % (32 * step) / step];
            wrong += (numbers[2 + i] & 0xFFFFFFFF) != (dot ? ink : paper);
        }
        at += 2 + 32 * step * 32 * step;
    }
    CHECK(wrong == 0);
    XFree(data);
}

static unsigned long icon_count;

static unsigned long icon_number(Window window, unsigned long which)
{
    unsigned char *data = NULL;
    unsigned long left;
    unsigned long number = 0;
    Atom type;
    int bits;

    icon_count = 0;
    if (window != 0)
        XGetWindowProperty(outside, window, XInternAtom(outside, "_NET_WM_ICON", False), 0,
                           100000, False, XA_CARDINAL, &type, &bits, &icon_count, &left, &data);
    if (which < icon_count)
        number = ((unsigned long *)data)[which] & 0xFFFFFFFF;
    XFree(data);
    return number;
}

static void check_icons(const char *snail)
{
    /* Wider than a byte, with rubbish behind each row, and no room for a second step. */
    static const unsigned char own[2 * 3] = {0x80, 0x7F, 0xFF, 0x01, 0xAA, 0x55};
    static unsigned char large[16 * 128];
    int window;

    CHECK(tt_set_icon(1, 1, 1, own) == TT_ERROR_NOT_STARTED);
    setenv("TT_COLOURS", "#33FF33 on #000000", 1);
    CHECK(tt_init(TT_API_1) == 0);
    window = tt_window("Snail", 2);
    CHECK(tt_show(window) == 0);
    settle();
    check_icon(find_window("Snail"), snail, 0xFF33FF33, 0xFF000000);
    CHECK(tt_set_icon(0, 1, 1, own) == TT_ERROR_VALUE);
    CHECK(tt_set_icon(1, 0, 1, own) == TT_ERROR_VALUE);
    CHECK(tt_set_icon(129, 1, 17, large) == TT_ERROR_VALUE);
    CHECK(tt_set_icon(1, 129, 1, large) == TT_ERROR_VALUE);
    CHECK(tt_set_icon(9, 1, 1, own) == TT_ERROR_VALUE);
    CHECK(tt_set_icon(-2147483647 - 1, 1, 1, own) == TT_ERROR_VALUE);
    CHECK(tt_set_icon(128, 128, 16, large) == 0);
    CHECK(tt_show(tt_window("Large", 2)) == 0);
    CHECK(tt_set_icon(9, 3, 2, own) == 0);
    CHECK(tt_show(tt_window("Own", 2)) == 0);
    settle();
    CHECK(icon_number(find_window("Large"), 0) == 128 && icon_count == 2 + 128 * 128);
    CHECK(icon_number(find_window("Own"), 0) == 9 && icon_number(find_window("Own"), 1) == 3);
    CHECK(icon_count == 6 + 27 * (1 + 4 + 9));
    CHECK(icon_number(find_window("Own"), 2) == 0xFF33FF33); /* the first pixel */
    CHECK(icon_number(find_window("Own"), 3) == 0xFF000000);
    CHECK(icon_number(find_window("Own"), 2 + 8) == 0xFF000000);
    CHECK(icon_number(find_window("Own"), 2 + 9 + 8) == 0xFF000000);
    CHECK(icon_number(find_window("Own"), 2 + 18) == 0xFF33FF33);
    CHECK(tt_set_icon(0, 0, 0, NULL) == 0);
    CHECK(tt_show(tt_window("Snail again", 2)) == 0);
    settle();
    check_icon(find_window("Snail again"), snail, 0xFF33FF33, 0xFF000000);
    unsetenv("TT_COLOURS");
    tt_quit();
}

/* libX11 loads it when it takes a picture for an old cursor, see x_send(). */
static void check_no_cursor_library(void)
{
    void *library = dlopen("libXcursor.so.1", RTLD_LAZY | RTLD_NOLOAD);

    CHECK(library == NULL);
    if (library != NULL)
        dlclose(library);
}

int main(int count, char **arguments)
{
    setenv("TT_BACKEND", "x", 1);
    setenv("LC_ALL", "C", 1);
    outside = XOpenDisplay(NULL);
    if (outside == NULL)
        return 1;
    for (int scale = 1; scale <= 3; scale++)
        check_scale(scale);
    check_hostile_events();
    check_keys_that_are_down();
    check_focus_and_menu();
    check_click_brings_keyboard();
    check_letters_for_question();
    check_keys_for_dialog();
    check_copied_picture();
    check_offered_picture();
    check_refused_copy();
    check_busy_while_sending();
    check_turns_while_sending();
    check_turns_while_receiving(0);
    check_turns_while_receiving(1);
    check_dpi("Xft.dpi:\t96\n", 1);
    check_dpi("a.b: c\nXft.dpi:\t143\nXft.x: 1\n", 1);
    check_dpi("Xft.dpi: 144", 2);
    check_dpi("Xft.dpi: 239.9\n", 2);
    check_dpi("Xft.dpi:\t240\n", 3);
    check_dpi("Xft.dpi: 99999999999999999999\n", 3);
    check_dpi("Xft.dpi: nonsense\n", 1);
    check_application();
    if (count == 2)
        check_icons(arguments[1]);
    check_no_cursor_library();
    XCloseDisplay(outside);
    return CHECK_RESULT();
}
