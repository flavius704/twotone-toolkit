/* A window with a field, an area and a password. For each line that it reads, it says
 * what is in them, and how many keys nothing used: so the test also sees that the program is alive. */
#include "twotone.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char text[1000001];

static void say(const char *name, int item)
{
    int length = tt_text(item, text, sizeof text);

    printf("%s %d ", name, length);
    for (const char *at = text; *at != '\0' && at < text + 100; at++)
        printf("%02x", (unsigned char)*at);
    putchar(' ');
}

int main(void)
{
    int items[4];
    int keys = 0; /* that nothing used */
    int result;
    tt_event event;
    char command[64];

    if (tt_init(TT_API_1) != 0)
        return 1;
    tt_set_application("twotone-text-test");
    items[0] = tt_window("Text test", TT_COLOURS_2);
    items[1] = tt_field(items[0], "");
    items[2] = tt_area(items[0], "");
    items[3] = tt_password(items[0]);
    tt_set_size(items[0], 600, 400);
    tt_set_focus(items[1]);
    tt_watch(STDIN_FILENO);
    result = tt_show(items[0]);
    while (result >= 0 && (result = tt_wait(&event, -1)) == 1) {
        if (event.type == TT_EVENT_CLOSE)
            break;
        keys += event.type == TT_EVENT_KEY;
        if (event.type != TT_EVENT_DESCRIPTOR)
            continue;
        if (read(STDIN_FILENO, command, sizeof command) <= 0)
            break;
        if (command[0] == 'e') {
            keys = 0;
            for (int i = 1; i < 4; i++)
                tt_set_text(items[i], "");
        }
        say("field", items[1]);
        say("area", items[2]);
        say("password", items[3]);
        printf("keys %d \n", keys);
        fflush(stdout);
    }
    tt_quit();
    return result < 0;
}
