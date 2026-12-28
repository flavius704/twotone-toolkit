/* Draws a sheet with system fonts for the eye, as PBM: three sizes of a text with
 * all Lithuanian letters, and buttons. Usage: draw_fonts SCALE FONT... > sheet.pbm */
#include "font.h"
#include "look.h"
#include "paint.h"
#include "system_font.h"
#include "twotone.h"

#include <stdio.h>
#include <stdlib.h>

enum { WIDTH = 760, HEIGHT = 250 }; /* for each font */

static const tti_font *system_font(const char *name, int size)
{
    const tti_font *font = NULL;
    int error = tti_system_font(name, size, &font);

    if (error != 0) {
        fprintf(stderr, "%s: %s\n", name, tt_error_text(error));
        exit(1);
    }
    return font;
}

static void draw(tti_picture *picture, const char *name, int y)
{
    static const int sizes[] = {14, 16, 20, 28};
    static const char *const buttons[] = {"Išsaugoti", "Ęžys", "Probe Z", "\xE6\xBC\xA2 ?"};
    int x = 10;

    tti_text(picture, &tti_font_normal, 10, y, name, TTI_INK);
    y += 22;
    for (int i = 0; i < 4; i++) {
        tti_text(picture, system_font(name, sizes[i]), 10, y,
                 "Įlinkdama fechtuotojo špaga sublykčiojusi pragręžė apvalų arbūzą 0O 1lI 5S 8B 2Z",
                 TTI_INK);
        y += sizes[i] + 6;
    }
    for (int i = 0; i < 4; i++) {
        const tti_font *font = system_font(name, 20 + 4 * i);
        int width = tti_text_width(font, buttons[i]) + 2 * TTI_BUTTON_PADDING;
        tti_paint_button(picture, (tti_rect){x, y + 6, width, TTI_BUTTON_HEIGHT}, font,
                         buttons[i], i == 1 ? TTI_PRESSED : i == 2 ? TTI_FOCUSED : 0);
        x += width + 14;
    }
}

int main(int count, char **arguments)
{
    tti_picture picture = {0};
    int scale = count > 2 ? atoi(arguments[1]) : 0;

    if (scale < 1 || tti_picture_resize(&picture, WIDTH * scale, HEIGHT * (count - 2) * scale,
                                        scale) != 0)
        return 2;
    for (int i = 2; i < count; i++)
        draw(&picture, arguments[i], 10 + (i - 2) * HEIGHT);
    printf("P4\n%d %d\n", picture.width, picture.height);
    for (int i = 0; i < picture.stride * picture.height; i++) {
        int turned = 0;
        for (int bit = 0; bit < 8; bit++)
            if (picture.bits[i] >> bit & 1)
                turned |= 0x80 >> bit;
        putchar(turned);
    }
    tti_picture_free(&picture);
    tti_system_fonts_forget();
    return 0;
}
