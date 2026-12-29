/* Two windows with a field each. Says how many letters are in a field when that
 * changes: so a test sees whether a held key repeats, and in which window. */
#include "twotone.h"

#include <stdio.h>

int main(void)
{
    static const char *const names[] = {"One", "Two"};
    int fields[2];
    int lengths[2] = {0, 0};
    int result = 0;
    tt_event event;

    if (tt_init(TT_API_1) != 0)
        return 1;
    for (int i = 0; i < 2 && result >= 0; i++) {
        int window = tt_window(names[i], TT_COLOURS_2);
        fields[i] = tt_field(window, "");
        tt_set_size(window, 400, 300);
        tt_set_focus(fields[i]);
        result = tt_show(window);
    }
    while (result >= 0 && (result = tt_wait(&event, -1)) == 1) {
        if (event.type == TT_EVENT_CLOSE)
            break;
        for (int i = 0; i < 2; i++) {
            char text[1000];
            int length = tt_text(fields[i], text, sizeof text);
            if (length != lengths[i])
                printf("%s %d\n", names[i], length);
            lengths[i] = length;
        }
        fflush(stdout);
    }
    tt_quit();
    return result < 0;
}
