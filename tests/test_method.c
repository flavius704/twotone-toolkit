/* An input method server that never answers, and then the X server is lost too. Xlib waits
 * for the first one inside of XOpenIM(), and it would do so for ever: XIfEvent() does not
 * notice that the connection is gone (libX11, issue 240). The program has to be told. */
#include "check.h"
#include "twotone.h"

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <dlfcn.h>
#include <poll.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static void *cut_soon(void *descriptor)
{
    poll(NULL, 0, 300);
    shutdown(*(const int *)descriptor, SHUT_RDWR);
    return NULL;
}

/* It only has the name of an input method. Xlib asks for "LOCALES" if that word exists. */
static void be_silent_method(Display *outside)
{
    Window window = XCreateSimpleWindow(outside, DefaultRootWindow(outside), 0, 0, 1, 1, 0, 0, 0);
    Atom name = XInternAtom(outside, "@server=silent", False);

    XInternAtom(outside, "LOCALES", False);
    XSetSelectionOwner(outside, name, window, CurrentTime);
    XChangeProperty(outside, DefaultRootWindow(outside),
                    XInternAtom(outside, "XIM_SERVERS", False), XA_ATOM, 32, PropModeAppend,
                    (const unsigned char *)&name, 1);
    XSync(outside, False);
}

/* The other questions to a method: these stand before the ones of Xlib. In one of them the
 * connection is cut, and then they wait as Xlib does. */
enum { NOWHERE, IN_FILTER, IN_FOCUS, IN_RESET, IN_DESTROY, IN_CLOSE, PLACES };
static int hang_in;
static int connection;

static Bool never(Display *display, XEvent *event, XPointer data)
{
    (void)display, (void)event, (void)data;
    return False;
}

static void perhaps_hang(int place, Display *display)
{
    XEvent event;

    if (hang_in != place)
        return;
    hang_in = NOWHERE;
    shutdown(connection, SHUT_RDWR);
    XIfEvent(display, &event, never, NULL);
}

Bool XFilterEvent(XEvent *event, Window window)
{
    Bool (*real)(XEvent *, Window);

    *(void **)&real = dlsym(RTLD_NEXT, "XFilterEvent");
    perhaps_hang(IN_FILTER, event->xany.display);
    return real(event, window);
}

void XSetICFocus(XIC typing)
{
    void (*real)(XIC);

    *(void **)&real = dlsym(RTLD_NEXT, "XSetICFocus");
    perhaps_hang(IN_FOCUS, XDisplayOfIM(XIMOfIC(typing)));
    real(typing);
}

char *Xutf8ResetIC(XIC typing)
{
    char *(*real)(XIC);

    *(void **)&real = dlsym(RTLD_NEXT, "Xutf8ResetIC");
    perhaps_hang(IN_RESET, XDisplayOfIM(XIMOfIC(typing)));
    return real(typing);
}

void XDestroyIC(XIC typing)
{
    void (*real)(XIC);

    *(void **)&real = dlsym(RTLD_NEXT, "XDestroyIC");
    perhaps_hang(IN_DESTROY, XDisplayOfIM(XIMOfIC(typing)));
    real(typing);
}

Status XCloseIM(XIM method)
{
    Status (*real)(XIM);

    *(void **)&real = dlsym(RTLD_NEXT, "XCloseIM");
    perhaps_hang(IN_CLOSE, XDisplayOfIM(method));
    return real(method);
}

/* What Xlib calls when the program for typing has ended. */
static XIMCallback method_gone;

char *XSetIMValues(XIM method, ...)
{
    va_list values;

    (void)method;
    va_start(values, method);
    if (strcmp(va_arg(values, const char *), XNDestroyCallback) == 0)
        method_gone = *va_arg(values, XIMCallback *);
    va_end(values);
    return NULL;
}

static Display *closes_window; /* as soon as the library asks the server something. NULL: no */

Status XGetWindowAttributes(Display *display, Window window, XWindowAttributes *about)
{
    Status (*real)(Display *, Window, XWindowAttributes *);
    Display *outside = closes_window;
    XEvent message;

    *(void **)&real = dlsym(RTLD_NEXT, "XGetWindowAttributes");
    closes_window = NULL;
    if (outside != NULL) {
        memset(&message, 0, sizeof message);
        message.xclient.type = ClientMessage;
        message.xclient.window = window;
        message.xclient.message_type = XInternAtom(outside, "WM_PROTOCOLS", False);
        message.xclient.format = 32;
        message.xclient.data.l[0] = (long)XInternAtom(outside, "WM_DELETE_WINDOW", False);
        XSendEvent(outside, window, False, NoEventMask, &message);
        XSync(outside, False);
    }
    return real(display, window, about);
}

/* The user closes the window while the library looks for another method. Xlib has the event in
 * its memory then, and nothing more comes from the server. */
static void check_event_meanwhile(Display *outside)
{
    tt_event event = {0};
    int window;

    CHECK(tt_init(TT_API_1) == 0);
    window = tt_window("Method", 2);
    CHECK(tt_set_focus(tt_field(window, "Text")) == 0);
    tt_show(window);
    while (tt_wait(&event, 300) > 0)
        ;
    CHECK(method_gone.callback != NULL);
    if (method_gone.callback != NULL)
        method_gone.callback(NULL, method_gone.client_data, NULL);
    closes_window = outside;
    CHECK(tt_wait(&event, 5000) == 1 && event.type == TT_EVENT_CLOSE);
    CHECK(closes_window == NULL); /* it was really there */
    tt_quit();
}

static void check_place(int place)
{
    tt_event event;
    int window;
    int field;
    int button;
    int result;

    CHECK(tt_init(TT_API_1) == 0);
    window = tt_window("Method", 2);
    field = tt_field(window, "Text");
    button = tt_button(window, "Button");
    CHECK(tt_set_focus(field) == 0);
    CHECK(tt_descriptors(&connection, 1) >= 1);
    hang_in = place == IN_FILTER || place == IN_FOCUS ? place : NOWHERE;
    tt_show(window);
    while ((result = tt_wait(&event, 300)) > 0)
        ;
    if (place != IN_FILTER && place != IN_FOCUS) {
        CHECK(result == 0);
        hang_in = place;
        if (place == IN_RESET)
            tt_set_focus(button);
        if (place == IN_DESTROY)
            tt_close(window);
        if (place != IN_CLOSE)
            result = tt_wait(&event, 5000);
    }
    CHECK(place == IN_CLOSE || result == TT_ERROR_SERVER_LOST);
    tt_quit();
    CHECK(hang_in == NOWHERE); /* it was really there */
}

int main(void)
{
    Display *outside = XOpenDisplay(NULL);
    tt_event event;
    pthread_t cutter;
    int descriptor;
    int window;
    int result;

    if (outside == NULL)
        return 1;
    alarm(20); /* or a fault would never end */
    be_silent_method(outside);
    setenv("TT_BACKEND", "x", 1);
    setenv("XMODIFIERS", "@im=silent", 1);
    for (int i = 0; i < 5; i++) {
        CHECK(tt_init(TT_API_1) == 0);
        window = tt_window("Method", 2);
        CHECK(tt_descriptors(&descriptor, 1) >= 1);
        CHECK(pthread_create(&cutter, NULL, cut_soon, &descriptor) == 0);
        CHECK(tt_set_focus(tt_field(window, "Text")) == 0);
        tt_show(window); /* the field gets the keyboard, and Xlib asks the method */
        while ((result = tt_wait(&event, 5000)) > 0)
            ;
        CHECK(result == TT_ERROR_SERVER_LOST);
        pthread_join(cutter, NULL);
        tt_quit();
    }
    setenv("XMODIFIERS", "@im=none", 1);
    for (int place = IN_FILTER; place < PLACES; place++)
        check_place(place);
    check_event_meanwhile(outside);
    XCloseDisplay(outside);
    return CHECK_RESULT();
}
