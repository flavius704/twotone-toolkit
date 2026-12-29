/* Pictures in which each pixel says where it belongs, for drive_colours.py. The keys: f
 * shows a film of 60 pictures, q ends. */
#include "twotone.h"

#include <stdio.h>
#include <stdlib.h>

static int window, list, large, small;

/* Never black and never white: those are for everything else. */
static int fill(int item, int width, int height, unsigned blue)
{
    uint32_t *pixels = malloc((size_t)width * (size_t)height * sizeof *pixels);
    int result;

    if (pixels == NULL)
        return TT_ERROR_MEMORY;
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++)
            pixels[y * width + x] = (uint32_t)(255 - x % 200) << 16 | (uint32_t)(y % 256) << 8 |
                                    (blue & 0xFF);
    result = tt_set_picture(item, TT_PICTURE_RGB, width, height, width * 4, pixels);
    free(pixels);
    return result;
}

static int fill_place(int item, unsigned blue)
{
    int width;
    int height;
    int result = tt_picture_size(item, &width, &height);

    return result != 0 || width < 1 || height < 1 ? result : fill(item, width, height, blue);
}

static int film(void)
{
    for (unsigned i = 0; i < 60; i++) {
        tt_event event;
        int result = fill_place(large, 100 + i);
        if (result >= 0)
            result = tt_wait(&event, 30);
        if (result < 0)
            return result;
    }
    puts("end");
    return fflush(stdout);
}

static int build(void)
{
    int grid;
    int area;

    window = tt_window("Colours", TT_COLOURS_FULL);
    grid = tt_grid(window, 2);
    area = tt_panel(grid, "Under a list");
    list = tt_dropdown(area);
    for (int i = 0; i < 6; i++)
        tt_add(list, "An entry");
    large = tt_picture(area);
    tt_set_size(large, 260, 260);
    area = tt_scroll(grid, "Scrolled");
    tt_label(area, "Above the picture");
    small = tt_picture(area);
    tt_set_size(small, 150, 150);
    for (int i = 0; i < 12; i++)
        tt_label(area, "Below the picture");
    return tt_show(window);
}

int main(void)
{
    int result = tt_init(TT_API_1);
    tt_event event;

    if (result == 0)
        result = build();
    while (result >= 0 && (result = tt_wait(&event, -1)) == 1) {
        if (event.type == TT_EVENT_CLOSE || (event.type == TT_EVENT_KEY && event.key == 'q'))
            break;
        if (event.type == TT_EVENT_KEY && event.key == 'f')
            result = film();
        if (event.type == TT_EVENT_SIZE)
            result = fill_place(event.item, event.item == large ? 90 : 200);
    }
    tt_quit();
    if (result < 0)
        fprintf(stderr, "%s\n", tt_error_text(result));
    return result < 0;
}
