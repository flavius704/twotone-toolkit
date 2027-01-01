/* A window with a field, an area and a password. For each line that it reads, it says
 * what is in them, and how many keys nothing used: so the test also sees that the program is alive.
 * After "picture FORMAT WIDTH HEIGHT" and "name", F2 copies such a picture or a name.
 * "copy" copies at once, although the user has pressed nothing. */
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

/* Each pixel in another colour, or every third one in ink. */
static int copy_picture(int format, int width, int height)
{
    int stride = format == TT_PICTURE_RGB ? 4 * width : (width + 7) / 8;
    unsigned char *pixels = calloc((size_t)stride, (size_t)height);
    int result;

    if (pixels == NULL)
        return TT_ERROR_MEMORY;
    for (int i = 0; i < width * height; i++) {
        unsigned char *row = pixels + (size_t)stride * (size_t)(i / width);
        if (format == TT_PICTURE_RGB)
            ((uint32_t *)(void *)row)[i % width] = (uint32_t)i;
        else if (i % 3 == 0)
            row[i % width / 8] |= (unsigned char)(0x80 >> (i % width % 8));
    }
    result = tt_copy_picture(format, width, height, stride, pixels);
    free(pixels);
    return result;
}

int main(int argc, char **argv)
{
    int items[4];
    int keys = 0; /* that nothing used */
    int picture[3] = {0, 0, 0}; /* format, width and height */
    int result;
    tt_event event;
    char command[64];

    if (tt_init(TT_API_1) != 0)
        return 1;
    tt_set_application("twotone-text-test");
    items[0] = tt_window(argc > 1 ? argv[1] : "Text test", TT_COLOURS_2);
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
        if (event.type == TT_EVENT_KEY && event.key == TT_KEY_F1 + 1)
            result = picture[0] == 0 ? tt_copy_text("a name č.png")
                                     : copy_picture(picture[0], picture[1], picture[2]);
        if (event.type != TT_EVENT_DESCRIPTOR)
            continue;
        memset(command, 0, sizeof command);
        if (read(STDIN_FILENO, command, sizeof command - 1) <= 0)
            break;
        if (command[0] == 'p' && sscanf(command, "picture %d %d %d", &picture[0], &picture[1],
                                        &picture[2]) != 3)
            break;
        if (command[0] == 'c')
            tt_copy_text("uninvited");
        if (command[0] == 'n')
            picture[0] = 0;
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
