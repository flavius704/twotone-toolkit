/* The Wayland carrier. The only file that knows Wayland. */
#include "carrier.h"
#include "twotone.h"

#include <wayland-client.h>

static struct wl_display *display;

static int wayland_connect(void)
{
    display = wl_display_connect(NULL);
    return display == NULL ? TT_ERROR_NO_SERVER : 0;
}

static void wayland_disconnect(void)
{
    wl_display_disconnect(display);
    display = NULL;
}

const tti_carrier tti_carrier_wayland = {"wayland", wayland_connect, wayland_disconnect};
