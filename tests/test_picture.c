/* The drawing core: exact pixels, scaling, and no way out of the clip. */
#include "check.h"
#include "look.h"
#include "paint.h"
#include "twotone.h"

#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static int pixel(const tti_picture *picture, int x, int y)
{
    return picture->bits[y * picture->stride + x / 8] >> (x % 8) & 1;
}

static uint32_t seed = 12345;

static uint32_t next_random(void)
{
    seed = seed * 1103515245u + 12345u;
    return seed >> 8;
}

static int random_number(void)
{
    static const int extreme[] = {INT_MIN, INT_MIN + 1, -32769, -1, 0, 1, 7, 8,
                                  9, 32767, 32768, INT_MAX - 1, INT_MAX};

    if (next_random() % 8 == 0)
        return extreme[next_random() % (sizeof extreme / sizeof *extreme)];
    return (int)(next_random() % 200) - 60;
}

static tti_rect random_rect(void)
{
    tti_rect rect;

    rect.x = random_number();
    rect.y = random_number();
    rect.width = random_number();
    rect.height = random_number();
    return rect;
}

static void check_sizes(void)
{
    tti_picture picture = {0};

    CHECK(tti_picture_resize(&picture, 0, 5, 1) == TT_ERROR_VALUE);
    CHECK(tti_picture_resize(&picture, 5, -1, 1) == TT_ERROR_VALUE);
    CHECK(tti_picture_resize(&picture, 32768, 5, 1) == TT_ERROR_VALUE);
    CHECK(tti_picture_resize(&picture, 5, 5, 0) == TT_ERROR_VALUE);
    CHECK(tti_picture_resize(&picture, 5, 5, 4) == TT_ERROR_VALUE);
    CHECK(tti_picture_resize(&picture, 1, 1, 3) == 0);
    tti_fill(&picture, (tti_rect){0, 0, 1, 1}, TTI_INK);
    CHECK(pixel(&picture, 0, 0) == 1);
    CHECK(tti_picture_resize(&picture, 9, 2, 1) == 0);
    CHECK(pixel(&picture, 0, 0) == 0);
    tti_picture_free(&picture);
}

/* Every fill of a small picture, compared with the plain definition. */
static void check_fill(void)
{
    tti_picture picture = {0};

    CHECK(tti_picture_resize(&picture, 27, 3, 1) == 0);
    for (int x = -2; x < 29; x++) {
        for (int width = 0; width < 30; width++) {
            for (int colour = 0; colour < 2; colour++) {
                memset(picture.bits, colour ? 0 : 0xFF, (size_t)(picture.stride * 3));
                tti_fill(&picture, (tti_rect){x, 1, width, 1}, colour);
                for (int at = 0; at < 27; at++) {
                    int inside = at >= x && at < x + width;
                    CHECK(pixel(&picture, at, 1) == (inside ? colour : !colour));
                    CHECK(pixel(&picture, at, 0) == !colour);
                    CHECK(pixel(&picture, at, 2) == !colour);
                }
            }
        }
    }
    tti_picture_free(&picture);
}

static void draw_anything(tti_picture *picture)
{
    static const char *const texts[] = {"", "7", "Quit", "\xFF\n", "a very long text indeed"};
    const char *text = texts[next_random() % 5];
    int state = (int)(next_random() % 16);
    tti_rect rect = random_rect();

    switch (next_random() % 11) {
    case 0: tti_fill(picture, rect, (int)(next_random() % 2)); break;
    case 1: tti_frame(picture, rect, 1 + (int)(next_random() % 3), TTI_INK); break;
    case 2: tti_checker(picture, rect, 2); break;
    case 3: tti_dotted_frame(picture, rect, (int)(next_random() % 2)); break;
    case 4: tti_text(picture, &tti_font_large, rect.x, rect.y, text, TTI_INK); break;
    case 5: {
        const int insets[] = TTI_CORNER;
        tti_fill_round(picture, rect, insets, TTI_CORNER_ROWS, TTI_INK);
        break;
    }
    default:
        /* Painting items comes after layout, which keeps to sane numbers. */
        rect.x = rect.x % 40000;
        rect.y = rect.y % 40000;
        rect.width = abs(rect.width % 40000);
        rect.height = abs(rect.height % 40000);
        switch (next_random() % 5) {
        case 0: tti_paint_button(picture, rect, &tti_font_bold, text, state); break;
        case 1: tti_paint_display(picture, rect, text); break;
        case 2: tti_paint_title_bar(picture, rect, text, state); break;
        case 3: tti_paint_menu(picture, rect); break;
        default: tti_paint_menu_entry(picture, rect, text, "Ctrl+Q", state); break;
        }
    }
}

/* Random calls must stay inside the clip. The sanitizers watch the memory. */
static void check_clip(void)
{
    for (int round = 0; round < 3000; round++) {
        tti_picture picture = {0};
        int scale = 1 + (int)(next_random() % 3);
        int width = 1 + (int)(next_random() % 90);
        int height = 1 + (int)(next_random() % 60);
        tti_rect clip;

        CHECK(tti_picture_resize(&picture, width, height, scale) == 0);
        tti_picture_clip(&picture, random_rect());
        clip = picture.clip;
        for (int i = 0; i < 5; i++)
            draw_anything(&picture);
        CHECK(memcmp(&clip, &picture.clip, sizeof clip) == 0);
        for (int y = 0; y < height; y++)
            for (int x = 0; x < width; x++)
                if (!tti_rect_contains(clip, x, y))
                    CHECK(pixel(&picture, x, y) == 0);
        tti_picture_free(&picture);
    }
}

/* 2x and 3x are the picture at 1x with every pixel repeated. */
static void check_scale(void)
{
    tti_picture pictures[4] = {{0}};

    for (int scale = 1; scale <= 3; scale++) {
        tti_picture *picture = &pictures[scale];
        CHECK(tti_picture_resize(picture, 200 * scale, 60 * scale, scale) == 0);
        tti_checker(picture, (tti_rect){0, 0, 200, 9}, 2);
        tti_paint_button(picture, (tti_rect){10, 10, 70, 40}, &tti_font_bold, "Ąž7",
                         TTI_FOCUSED);
        tti_paint_button(picture, (tti_rect){90, 10, 71, 41}, &tti_font_large, "=",
                         TTI_DISABLED);
    }
    for (int scale = 2; scale <= 3; scale++)
        for (int y = 0; y < 60 * scale; y++)
            for (int x = 0; x < 200 * scale; x++)
                CHECK(pixel(&pictures[scale], x, y) == pixel(&pictures[1], x / scale, y / scale));
    for (int scale = 1; scale <= 3; scale++)
        tti_picture_free(&pictures[scale]);
}

int main(void)
{
    check_sizes();
    check_fill();
    check_clip();
    check_scale();
    return CHECK_RESULT();
}
