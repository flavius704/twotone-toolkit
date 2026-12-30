/* Starting, stopping, and the text for each error. */
#include "twotone.h"
#include "ask.h"
#include "clipboard.h"
#include "colours.h"
#include "compare.h"
#include "event.h"
#include "icon.h"
#include "item.h"
#include "one_copy.h"
#include "system_font.h"
#include "window.h"

#include <stddef.h>
#include <string.h>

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
    tti_scheme_read();
    tti_server = tti_choose_carrier(&error);
    if (tti_server == NULL)
        tti_events_stop();
    return error;
}

/* It becomes the name of a file, so only what is harmless in one. */
static int application_acceptable(const char *id)
{
    if (id == NULL || id[0] == '\0' || id[0] == '.' || id[0] == '-')
        return 0;
    for (int i = 0; id[i] != '\0'; i++) {
        char c = id[i];
        if (i == TTI_APPLICATION_MOST)
            return 0;
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              c == '.' || c == '-' || c == '_'))
            return 0;
    }
    return 1;
}

int tt_set_application(const char *id)
{
    if (tti_server == NULL)
        return TT_ERROR_NOT_STARTED;
    if (!application_acceptable(id))
        return TT_ERROR_VALUE;
    memcpy(tti_application, id, strlen(id) + 1); /* the length was checked */
    return 0;
}

void tt_quit(void)
{
    if (tti_server == NULL)
        return;
    tti_application[0] = '\0';
    tti_icon_forget();
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (tti_windows[i].kind != 0)
            tti_window_close(i);
    tti_ask_stop();
    tti_one_copy_stop();
    tti_items_forget_all();
    tti_clipboard_stop();
    tti_system_fonts_forget();
    tti_compare_stop();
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
    case TT_ERROR_COLOURS: return "The window or the display does not have these colours";
    case TT_ERROR_FULL: return "Too many windows, items, entries, fonts or descriptors";
    default: return "Unknown error";
    }
}
