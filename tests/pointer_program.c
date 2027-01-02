/* A picture with a context menu, another one for the rest of the window, a long list, a button to
 * stop, and a line of help. Prints what it hears. To stop opens another window. The entry of the
 * menu leaves the server and begins anew.
 * For tests/drive_pointer.py. */
#include "twotone.h"

#include <stdio.h>

static int window;
static int again;
static int stop;
static int chosen;

static const char *name_of(const tt_event *event)
{
    static const char *const names[] = {"?", "move", "press", "drag", "release"};

    if (event->type == TT_EVENT_WHEEL)
        return "wheel";
    return names[event->value >= TT_POINTER_MOVE && event->value <= TT_POINTER_RELEASE
                     ? event->value
                     : 0];
}

static int show_tool(void)
{
    int tool = tt_tool_window(window, "Tool");

    tt_label(tool, "Some text in another window");
    return tt_show(tool);
}

static int begin(void)
{
    int picture;
    int list;
    int result = tt_init(TT_API_1);

    if (result != 0)
        return result;
    window = tt_window("Pointer", TT_COLOURS_2);
    again = tt_menu_item(tt_menu(window, "File"), "Again");
    picture = tt_picture(window);
    tt_set_size(picture, 300, 200);
    list = tt_dropdown(window);
    for (int i = 0; i < 40; i++)
        tt_add(list, "Entry");
    stop = tt_button(window, "Stop");
    tt_set_stop(stop, 1);
    tt_set_help(picture, "Drag me");
    tt_menu_item(tt_context_menu(picture), "Entry");
    chosen = tt_menu_item(tt_context_menu(window), "Chosen");
    result = tt_set_pointer(picture, 1);
    return result < 0 ? result : tt_show(window);
}

int main(void)
{
    tt_event event;
    int result = begin();

    while (result >= 0 && (result = tt_wait(&event, -1)) > 0) {
        if (event.type == TT_EVENT_CLOSE) {
            tt_quit();
            return 0;
        }
        if (event.type == TT_EVENT_POINTER || event.type == TT_EVENT_WHEEL)
            printf("%s %d %d %d %s %s\n", name_of(&event), event.x, event.y, event.value,
                   event.modifiers == TT_CTRL ? "ctrl" : event.modifiers == 0 ? "-" : "other",
                   event.age < 0 ? "?" : "aged");
        if (event.type == TT_EVENT_PRESS && event.item == stop) {
            printf("stop 0 0 0 - aged\n");
            result = show_tool();
        }
        if (event.type == TT_EVENT_PRESS && event.item == chosen)
            printf("chosen 0 0 0 - aged\n");
        if (event.type == TT_EVENT_PRESS && event.item == again) {
            printf("again 0 0 0 - aged\n");
            tt_quit();
            result = begin();
        }
        fflush(stdout);
    }
    printf("error: %s\n", tt_error_text(result));
    return 1;
}
