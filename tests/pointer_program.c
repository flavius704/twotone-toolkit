/* A picture that is all there is in a window, so a place in the window is one in the picture, too.
 * Prints what it hears of the pointer. For tests/drive_pointer.py. */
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
    picture = tt_picture(window);
    tt_set_size(picture, 300, 200);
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
