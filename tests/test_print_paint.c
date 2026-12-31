/* The pixels of the preview, without a window. The sheet is as large as the drawing, or half as
 * large, so it is known what each pixel has to be.
 * Usage: test_print_paint [FONT FILE.ppm]: draws a page to look at */
#include "check.h"
#include "font.h"
#include "print_paint.h"
#include "random.h"
#include "twotone.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SIDE = 100, WHITE = 0xFFFFFF, RED = 0xFF0000 };

static uint32_t pixels[SIDE * SIDE];
static tti_faces faces;
static int bundled;

static uint32_t at(int x, int y) { return pixels[y * SIDE + x]; }

static void add(tti_drawing *drawing, int what, const int32_t numbers[TTI_DRAWN_NUMBERS],
                const void *bytes, int length)
{
    tti_drawn drawn = {.what = what, .length = length, .bytes = bytes};

    memcpy(drawn.numbers, numbers, sizeof drawn.numbers);
    tti_drawing_add(drawing, &drawn);
}

/* In units of which so many are the width of the whole. */
static void draw_on(const tti_placed *placed, int is_colourful, int units, int what,
                    const int32_t numbers[TTI_DRAWN_NUMBERS], const void *bytes, int length)
{
    tti_print_painting on = {pixels, SIDE, SIDE, SIDE * 1000, is_colourful};
    tti_drawing drawing = {0};

    for (int i = 0; i < SIDE * SIDE; i++)
        pixels[i] = WHITE;
    add(&drawing, TTI_DRAWN_UNITS, (const int32_t[TTI_DRAWN_NUMBERS]){units, units}, NULL, 0);
    add(&drawing, what, numbers, bytes, length);
    CHECK(tti_print_paint(&on, &drawing, &faces, placed) == 0);
    tti_drawing_free(&drawing);
}

static const tti_placed whole = {SIDE * 1000, SIDE * 1000, 0, 0, SIDE * 1000};
#define DRAW(units, what, ...) \
    draw_on(&whole, 1, units, what, (const int32_t[TTI_DRAWN_NUMBERS]){__VA_ARGS__}, NULL, 0)

/* How many pixels are not white. */
static int count_inked(void)
{
    int count = 0;

    for (int i = 0; i < SIDE * SIDE; i++)
        count += pixels[i] != WHITE;
    return count;
}

static void check_boxes(void)
{
    DRAW(SIDE, TTI_DRAWN_BOX, 10, 20, 30, 40, -1, RED);
    CHECK(count_inked() == 30 * 40 && at(10, 20) == RED && at(39, 59) == RED);
    /* The line lies inside. */
    DRAW(SIDE, TTI_DRAWN_BOX, 10, 20, 30, 40, 2, RED);
    CHECK(count_inked() == 30 * 40 - 26 * 36 && at(11, 21) == RED && at(12, 22) == WHITE);
    CHECK(at(38, 58) == RED && at(37, 57) == WHITE);
    /* The line is as thick as the box. */
    DRAW(SIDE, TTI_DRAWN_BOX, 10, 20, 4, 40, 2, RED);
    CHECK(count_inked() == 4 * 40);
    /* Half a pixel is half as dark. */
    DRAW(2 * SIDE, TTI_DRAWN_BOX, 21, 40, 20, 20, -1, 0);
    CHECK(count_inked() == 11 * 10 && at(10, 20) == 0x808080 && at(11, 20) == 0);
    CHECK(at(20, 20) == 0x808080);
    /* A line that would be too thin to see is one pixel. */
    DRAW(10 * SIDE, TTI_DRAWN_BOX, 100, 100, 300, 300, 1, 0);
    CHECK(count_inked() == 30 * 30 - 28 * 28 && at(10, 10) == 0);
    DRAW(SIDE, TTI_DRAWN_BOX, 10, 20, 0, 40, -1, RED);
    CHECK(count_inked() == 0);
}

static void check_lines(void)
{
    DRAW(SIDE, TTI_DRAWN_LINE, 10, 50, 90, 50, 4, 0);
    for (int x = 10; x < 90; x++)
        CHECK(at(x, 47) == WHITE && at(x, 48) == 0 && at(x, 51) == 0 && at(x, 52) == WHITE);
    CHECK(at(9, 50) != WHITE && at(7, 50) == WHITE); /* the end is round */
    DRAW(SIDE, TTI_DRAWN_LINE, 50, 90, 50, 10, 4, 0);
    CHECK(at(47, 50) == WHITE && at(48, 50) == 0 && at(51, 50) == 0 && at(52, 50) == WHITE);
    DRAW(SIDE, TTI_DRAWN_LINE, 10, 10, 90, 90, 4, 0);
    for (int i = 10; i < 90; i++)
        CHECK(at(i, i) == 0 && at(i, i > 50 ? i - 5 : i + 5) == WHITE);
    /* A point. */
    DRAW(SIDE, TTI_DRAWN_LINE, 50, 50, 50, 50, 10, 0);
    CHECK(at(50, 50) == 0 && at(46, 50) == 0 && at(44, 50) == WHITE && at(54, 54) == WHITE);
}

/* At its own size, the bundled font has to be just what it is in a window. */
static void check_letters(void)
{
    static const char text[] = "The Wood Elf (8)";
    int wrong = 0;

    draw_on(&whole, 1, SIDE, TTI_DRAWN_TEXT,
            (const int32_t[TTI_DRAWN_NUMBERS]){bundled, 16, 0, 2, 5}, text, 12);
    for (int i = 0; i < 12; i++) {
        const unsigned char *rows = tti_font_letter(&tti_font_normal, text[i]);
        for (int y = 0; y < 16; y++)
            for (int x = 0; x < 8; x++)
                wrong += at(2 + 8 * i + x, 5 + y) != (rows[y] >> x & 1 ? 0 : WHITE);
    }
    CHECK(wrong == 0);
    draw_on(&whole, 1, SIDE, TTI_DRAWN_TEXT,
            (const int32_t[TTI_DRAWN_NUMBERS]){bundled, 32, 0, 0, 0}, "\xF0\x9F\x98\x80", 4);
    CHECK(count_inked() > 40 && at(8, 16) == WHITE); /* no such letter: a box, and empty */
}

static void check_pictures(void)
{
    static const unsigned char colours[] = {255, 0, 0, 0, 255, 0, 0, 0, 255, 0, 0, 0};
    static const unsigned char bits[] = {0x80, 0x40};
    int count = 0;

    draw_on(&whole, 1, SIDE, TTI_DRAWN_PICTURE,
            (const int32_t[TTI_DRAWN_NUMBERS]){10, 10, 20, 20, 2, 2, -1}, colours, 12);
    CHECK(at(10, 10) == RED && at(29, 10) == 0x00FF00 && at(10, 29) == 0x0000FF && at(29, 29) == 0);
    CHECK(count_inked() == 400);
    draw_on(&whole, 1, SIDE, TTI_DRAWN_PICTURE,
            (const int32_t[TTI_DRAWN_NUMBERS]){10, 10, 20, 20, 2, 2, RED}, bits, 2);
    CHECK(at(10, 10) == RED && at(29, 10) == WHITE && at(10, 29) == WHITE && at(29, 29) == RED);
    /* Much smaller than it is: a mean of what it has, and in two colours a pattern. */
    for (int is_colourful = 0; is_colourful < 2; is_colourful++) {
        unsigned char chequers[64 * 64 / 8];
        for (int i = 0; i < 64 * 8; i++)
            chequers[i] = i / 8 % 2 ? 0x55 : 0xAA;
        draw_on(&whole, is_colourful, SIDE, TTI_DRAWN_PICTURE,
                (const int32_t[TTI_DRAWN_NUMBERS]){0, 0, 16, 16, 64, 64, 0}, chequers,
                sizeof chequers);
        count = count_inked();
        CHECK(is_colourful ? count == 256 && at(3, 3) == 0x808080 : count == 128);
    }
}

/* A page beside another, half as large. What the program draws too far out is not seen. */
static void check_place(void)
{
    static const tti_placed half = {50000, 100000, 50000, 25000, 25000};
    static const int32_t box[TTI_DRAWN_NUMBERS] = {-1000, -1000, 5000, 5000, -1, 0};

    draw_on(&half, 1, 0, TTI_DRAWN_BOX, box, NULL, 0);
    CHECK(count_inked() == 25 * 50 && at(50, 25) == 0 && at(74, 74) == 0);
    draw_on(&half, 1, 50, TTI_DRAWN_BOX, (const int32_t[TTI_DRAWN_NUMBERS]){10, 10, 10, 10, -1, 0},
            NULL, 0);
    CHECK(count_inked() == 5 * 5 && at(55, 30) == 0 && at(59, 34) == 0);
}

/* Whatever numbers a program gives, nothing is written outside of the picture. */
static void check_odd(void)
{
    static const int32_t odd[] = {0, 1, -1, 2147483647, -2147483647 - 1, 100000, 7, 50, 99, 100};
    enum { ODD = sizeof odd / sizeof *odd };
    static const unsigned char bytes[12] = {1, 2, 3};

    for (int round = 0; round < 4000; round++) {
        int32_t n[TTI_DRAWN_NUMBERS];
        tti_placed placed = whole;
        int what = TTI_DRAWN_UNITS + round % 5;
        for (int i = 0; i < TTI_DRAWN_NUMBERS; i++)
            n[i] = odd[next_number() % ODD];
        if (what == TTI_DRAWN_TEXT) {
            n[0] = bundled;
            n[1] = 1 + abs(n[1] / 2) % TTI_DRAWN_SIZE_MOST;
        }
        if (what == TTI_DRAWN_PICTURE)
            n[4] = n[5] = 2;
        if (round % 3 == 0)
            placed = (tti_placed){1 + (int)(next_number() % 1000000),
                                  1 + (int)(next_number() % 1000000),
                                  odd[next_number() % ODD] / 2, odd[next_number() % ODD] / 2,
                                  1 + (int)(next_number() % 10000000)};
        draw_on(&placed, round % 2, 1 + abs(odd[next_number() % ODD] / 2), what, n, bytes,
                what == TTI_DRAWN_TEXT || what == TTI_DRAWN_PICTURE ? 12 : 0);
    }
}

static int draw_page(const char *font, const char *path)
{
    static uint32_t page[298 * 421];
    static const char text[] = "The Quick Wood Elf Jumps Over a Lazy Battleaxeman Guard.";
    tti_print_painting on = {page, 298, 421, 210000, 1};
    tti_placed placed = {180000, 267000, 20000, 15000, 180000};
    tti_drawing drawing = {0};
    FILE *file = fopen(path, "wb");
    int face;

    if (file == NULL || tti_faces_find(&faces, font, &face) < 0)
        return 2;
    memset(page, 0xFF, sizeof page);
    for (int i = 0; i < 12; i++)
        add(&drawing, TTI_DRAWN_TEXT,
            (const int32_t[TTI_DRAWN_NUMBERS]){i % 2 ? face : bundled, 12 + 4 * i, 0, 0, 60 * i},
            text, (int)strlen(text));
    for (int i = 0; i < 8; i++)
        add(&drawing, TTI_DRAWN_LINE,
            (const int32_t[TTI_DRAWN_NUMBERS]){0, 740, 80 * i, 940, i * 2, 0x0080FF}, NULL, 0);
    add(&drawing, TTI_DRAWN_BOX, (const int32_t[TTI_DRAWN_NUMBERS]){0, 950, 680, 59, 3, 0}, NULL,
        0);
    CHECK(tti_print_paint(&on, &drawing, &faces, &placed) == 0);
    fprintf(file, "P6\n298 421\n255\n");
    for (size_t i = 0; i < sizeof page / sizeof *page; i++) {
        putc((int)(page[i] >> 16 & 255), file);
        putc((int)(page[i] >> 8 & 255), file);
        putc((int)(page[i] & 255), file);
    }
    tti_drawing_free(&drawing);
    return fclose(file) == 0 ? CHECK_RESULT() : 2;
}

int main(int count, char **arguments)
{
    int result = 0;

    CHECK(tti_faces_find(&faces, "", &bundled) == 0);
    if (count == 3) {
        result = draw_page(arguments[1], arguments[2]);
    } else {
        check_boxes();
        check_lines();
        check_letters();
        check_pictures();
        check_place();
        check_odd();
    }
    tti_faces_free(&faces);
    return result != 0 ? result : CHECK_RESULT();
}
