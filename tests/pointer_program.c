/* A picture with a context menu, a button to stop, and a line of help. Prints what it hears.
 * For tests/drive_pointer.py. */
#include "twotone.h"

#include <stdio.h>

static const char *name_of(const tt_event *event)
{
    static const char *const names[] = {"?", "move", "press", "drag", "release"};

    if (event->type == TT_EVENT_WHEEL)
        return "wheel";
    return names[event->value >= TT_POINTER_MOVE && event->value <= TT_POINTER_RELEASE
                     ? event->value
                     : 0];
}

int main(void)
{
    tt_event event;
    int window;
    int picture;
    int result = tt_init(TT_API_1);

    if (result != 0)
        return 1;
    window = tt_window("Pointer", TT_COLOURS_2);
    tt_menu_item(tt_menu(window, "File"), "Entry");
    picture = tt_picture(window);
    tt_set_size(picture, 300, 200);
    tt_set_stop(tt_button(window, "Stop"), 1);
    tt_set_help(picture, "Drag me");
    tt_menu_item(tt_context_menu(picture), "Entry");
    result = tt_set_pointer(picture, 1);
    if (result >= 0)
        result = tt_show(window);
    while (result >= 0 && (result = tt_wait(&event, -1)) > 0) {
        if (event.type == TT_EVENT_CLOSE) {
            tt_quit();
            return 0;
        }
        if (event.type == TT_EVENT_POINTER || event.type == TT_EVENT_WHEEL)
            printf("%s %d %d %d %s %s\n", name_of(&event), event.x, event.y, event.value,
                   event.modifiers == TT_CTRL ? "ctrl" : event.modifiers == 0 ? "-" : "other",
                   event.age < 0 ? "?" : "aged");
        fflush(stdout);
    }
    printf("error: %s\n", tt_error_text(result));
    return 1;
}
