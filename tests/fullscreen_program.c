/* A picture that can fill the screen, with a line above it that goes meanwhile. With "start" it
 * opens that way. Prints what it hears. For tests/drive_fullscreen.py. */
#include "twotone.h"

#include <stdio.h>
#include <string.h>

static int window, line;

static int fill(int on)
{
    int result = tt_set_fullscreen(window, on);

    if (result == TT_ERROR_NOT_SUPPORTED) {
        puts("not here");
        return 0;
    }
    return result;
}

static int hear(const tt_event *event)
{
    if (event->type == TT_EVENT_FULLSCREEN) {
        printf("fullscreen %d %d\n", event->value, tt_fullscreen(window));
        return tt_set_shown(line, !event->value);
    }
    if (event->type == TT_EVENT_KEY && (event->key == 'f' || event->key == 'e'))
        return fill(event->key == 'f');
    return 0;
}

int main(int count, char **arguments)
{
    tt_event event;
    int result = tt_init(TT_API_1);

    if (result != 0)
        return 1;
    window = tt_window("Full", TT_COLOURS_2);
    line = tt_label(window, "A line above the picture");
    tt_set_size(tt_picture(window), 300, 200);
    if (count > 1 && strcmp(arguments[1], "start") == 0)
        result = fill(1);
    if (result >= 0)
        result = tt_show(window);
    while (result >= 0 && (result = tt_wait(&event, -1)) > 0) {
        if (event.type == TT_EVENT_CLOSE) {
            tt_quit();
            return 0;
        }
        result = hear(&event);
        fflush(stdout);
    }
    printf("error: %s\n", tt_error_text(result));
    return 1;
}
