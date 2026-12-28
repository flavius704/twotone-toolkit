/* The X carrier. The only file that knows X. */
#include "carrier.h"
#include "twotone.h"

#include <X11/Xlib.h>

static Display *display;

static int x_connect(void)
{
    display = XOpenDisplay(NULL);
    return display == NULL ? TT_ERROR_NO_SERVER : 0;
}

static void x_disconnect(void)
{
    XCloseDisplay(display);
    display = NULL;
}

const tti_carrier tti_carrier_x = {"x", x_connect, x_disconnect};
