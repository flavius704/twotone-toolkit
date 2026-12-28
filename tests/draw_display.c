/* Prints how a display with this text should look, one row of 0 and 1 for each
 * row of pixels. For tests/drive_calculator.py, which cannot read letters.
 * Usage: draw_display WIDTH SCALE TEXT */
#include "look.h"
#include "paint.h"

#include <stdio.h>
#include <stdlib.h>

int main(int count, char **arguments)
{
    tti_picture picture = {0};
    int width;
    int scale;

    if (count != 4)
        return 2;
    width = atoi(arguments[1]);
    scale = atoi(arguments[2]);
    if (tti_picture_resize(&picture, width * scale, TTI_DISPLAY_HEIGHT * scale, scale) != 0)
        return 1;
    tti_paint_display(&picture, (tti_rect){0, 0, width, TTI_DISPLAY_HEIGHT}, arguments[3]);
    for (int y = 0; y < picture.height; y++) {
        for (int x = 0; x < picture.width; x++)
            putchar('0' + (picture.bits[y * picture.stride + x / 8] >> x % 8 & 1));
        putchar('\n');
    }
    tti_picture_free(&picture);
    return 0;
}
