/* Starting, stopping, and the text for each error. */
#include "twotone.h"
#include "event.h"
#include "item.h"
#include "window.h"

#include <stddef.h>

const tti_carrier *tti_server;

int tt_init(int api_version)
{
    int error;

    if (tti_server != NULL)
        return TT_ERROR_STARTED;
    if (api_version != TT_API_1)
        return TT_ERROR_VERSION;
    error = tti_events_start();
    if (error != 0)
        return error;
    tti_server = tti_choose_carrier(&error);
    if (tti_server == NULL)
        tti_events_stop();
    return error;
}

void tt_quit(void)
{
    if (tti_server == NULL)
        return;
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (tti_windows[i].kind != 0)
            tti_window_close(i);
    tti_items_forget_all();
    tti_server->disconnect();
    tti_server = NULL;
    tti_events_stop();
}

const char *tt_error_text(int error)
{
    if (error >= 0)
        return "No error";
    switch (error) {
    case TT_ERROR_NOT_STARTED: return "The toolkit is not started";
    case TT_ERROR_VERSION: return "This library does not support the requested version";
    case TT_ERROR_NO_SERVER: return "No X or Wayland server could be reached";
    case TT_ERROR_SERVER_LOST: return "The connection to the display server was lost";
    case TT_ERROR_MEMORY: return "Out of memory";
    case TT_ERROR_HANDLE: return "This window or item does not exist, or is of another kind";
    case TT_ERROR_VALUE: return "A value is not acceptable";
    case TT_ERROR_NOT_SUPPORTED: return "Not supported yet";
    case TT_ERROR_SYSTEM: return "The operating system refused a request";
    case TT_ERROR_STARTED: return "The toolkit is already started";
    case TT_ERROR_FULL: return "Too many windows, items or descriptors";
    default: return "Unknown error";
    }
}
