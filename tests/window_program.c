/* Opens an empty window and prints every event. For tests/drive_window.py. */
#include "twotone.h"

#include <stdio.h>

int main(int count, char **arguments)
{
    tt_event event;
    int result = tt_init(TT_API_1);
    int window;

    if (result == 0) {
        window = tt_window(count > 1 ? arguments[1] : "Window", TT_COLOURS_2);
        result = tt_show(window);
        while (result >= 0 && (result = tt_wait(&event, -1)) > 0) {
            printf("%d key=%d modifiers=%d\n", event.type, event.key, event.modifiers);
            if (event.key == 't')
                printf("age %s\n", event.age < 0 ? "?" : event.age < 700 ? "new" : "old");
            fflush(stdout);
            if (event.type == TT_EVENT_CLOSE) {
                tt_close(window);
                tt_quit();
                puts("closed");
                return 0;
            }
        }
    }
    printf("error: %s\n", tt_error_text(result));
    return 1;
}
