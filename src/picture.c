#include "picture.h"
#include "look.h"
#include "system_font.h"
#include "twotone.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

static int lesser(int a, int b) { return a < b ? a : b; }
static int greater(int a, int b) { return a > b ? a : b; }

/* a + b without overflow. */
static int sum(int a, int b)
{
    if (b > 0 && a > INT_MAX - b)
        return INT_MAX;
    if (b < 0 && a < INT_MIN - b)
        return INT_MIN;
    return a + b;
}

/* a - b without overflow, for a > b. */
static int difference(int a, int b)
{
    return b < 0 && a > INT_MAX + b ? INT_MAX : a - b;
}

static tti_rect rect_between(int left, int top, int right, int bottom)
{
    tti_rect rect = {left, top, 0, 0};

    if (right > left && bottom > top) {
        rect.width = difference(right, left);
        rect.height = difference(bottom, top);
    }
    return rect;
}

tti_rect tti_rect_sane(tti_rect rect)
{
    int far = TTI_FAR;

    rect.x = greater(-far, lesser(far, rect.x));
    rect.y = greater(-far, lesser(far, rect.y));
    rect.width = greater(0, lesser(far, rect.width));
    rect.height = greater(0, lesser(far, rect.height));
    return rect;
}

tti_rect tti_rect_common(tti_rect a, tti_rect b)
{
    return rect_between(greater(a.x, b.x), greater(a.y, b.y),
                        lesser(sum(a.x, a.width), sum(b.x, b.width)),
                        lesser(sum(a.y, a.height), sum(b.y, b.height)));
}

tti_rect tti_rect_around(tti_rect a, tti_rect b)
{
    if (a.width <= 0 || a.height <= 0)
        return b;
    if (b.width <= 0 || b.height <= 0)
        return a;
    return rect_between(lesser(a.x, b.x), lesser(a.y, b.y),
                        greater(sum(a.x, a.width), sum(b.x, b.width)),
                        greater(sum(a.y, a.height), sum(b.y, b.height)));
}

tti_rect tti_rect_grown(tti_rect rect, int by)
{
    rect.x = sum(rect.x, -by);
    rect.y = sum(rect.y, -by);
    rect.width = sum(rect.width, 2 * by);
    rect.height = sum(rect.height, 2 * by);
    return rect;
}

int tti_rect_contains(tti_rect rect, int x, int y)
{
    return x >= rect.x && y >= rect.y && x < sum(rect.x, rect.width) &&
           y < sum(rect.y, rect.height);
}

int tti_picture_resize(tti_picture *picture, int width, int height, int scale)
{
    unsigned char *bits;
    int stride;

    if (width < 1 || height < 1 || width > TTI_PICTURE_SIDE_MOST ||
        height > TTI_PICTURE_SIDE_MOST || scale < 1 || scale > 3)
        return TT_ERROR_VALUE;
    stride = (width + 7) / 8;
    bits = calloc((size_t)height, (size_t)stride);
    if (bits == NULL)
        return TT_ERROR_MEMORY;
    free(picture->bits);
    picture->bits = bits;
    picture->width = width;
    picture->height = height;
    picture->scale = scale;
    picture->stride = stride;
    tti_picture_clip_all(picture);
    return 0;
}

void tti_picture_free(tti_picture *picture)
{
    free(picture->bits);
    memset(picture, 0, sizeof *picture);
}

/* Logical units to pixels. Cut first, so that the product always fits. */
static int pixels(const tti_picture *picture, int units)
{
    int most = TTI_PICTURE_SIDE_MOST + 1;

    return greater(-most, lesser(most, units)) * picture->scale;
}

tti_rect tti_picture_pixels(const tti_picture *picture, tti_rect rect)
{
    tti_rect all = {0, 0, picture->width, picture->height};

    return tti_rect_common(all, rect_between(pixels(picture, rect.x), pixels(picture, rect.y),
                                             pixels(picture, sum(rect.x, rect.width)),
                                             pixels(picture, sum(rect.y, rect.height))));
}

void tti_picture_clip(tti_picture *picture, tti_rect rect)
{
    picture->clip = tti_picture_pixels(picture, rect);
}

void tti_picture_clip_all(tti_picture *picture)
{
    picture->clip = (tti_rect){0, 0, picture->width, picture->height};
}

static void set_bits(unsigned char *byte, int mask, int colour)
{
    if (colour == TTI_INK)
        *byte = (unsigned char)(*byte | mask);
    else
        *byte = (unsigned char)(*byte & ~mask);
}

static void fill_pixels(tti_picture *picture, tti_rect pixels, int colour)
{
    tti_rect area = tti_rect_common(pixels, picture->clip);
    int right = area.x + area.width - 1;
    int first = area.x / 8;
    int last = right / 8;
    int first_mask = 0xFF & (0xFF << (area.x % 8));
    int last_mask = 0xFF >> (7 - right % 8);

    if (area.width <= 0 || area.height <= 0)
        return;
    if (first == last)
        first_mask &= last_mask;
    for (int y = area.y; y < area.y + area.height; y++) {
        unsigned char *row = picture->bits + (size_t)y * (size_t)picture->stride;
        set_bits(row + first, first_mask, colour);
        if (last > first) {
            memset(row + first + 1, colour == TTI_INK ? 0xFF : 0, (size_t)(last - first - 1));
            set_bits(row + last, last_mask, colour);
        }
    }
}

void tti_fill(tti_picture *picture, tti_rect rect, int colour)
{
    fill_pixels(picture, tti_picture_pixels(picture, rect), colour);
}

void tti_frame(tti_picture *picture, tti_rect rect, int thickness, int colour)
{
    int right = sum(rect.x, rect.width);
    int bottom = sum(rect.y, rect.height);

    tti_fill(picture, (tti_rect){rect.x, rect.y, rect.width, thickness}, colour);
    tti_fill(picture, (tti_rect){rect.x, sum(bottom, -thickness), rect.width, thickness}, colour);
    tti_fill(picture, (tti_rect){rect.x, rect.y, thickness, rect.height}, colour);
    tti_fill(picture, (tti_rect){sum(right, -thickness), rect.y, thickness, rect.height}, colour);
}

void tti_fill_round(tti_picture *picture, tti_rect rect, const int *insets, int rows, int colour)
{
    if (rect.height < 2 * rows) {
        tti_fill(picture, rect, colour);
        return;
    }
    for (int i = 0; i < rows; i++) {
        int x = sum(rect.x, insets[i]);
        int width = sum(rect.width, -2 * insets[i]);
        tti_fill(picture, (tti_rect){x, sum(rect.y, i), width, 1}, colour);
        tti_fill(picture, (tti_rect){x, sum(sum(rect.y, rect.height), -1 - i), width, 1}, colour);
    }
    tti_fill(picture, (tti_rect){rect.x, sum(rect.y, rows), rect.width, rect.height - 2 * rows},
             colour);
}

/* The part of rect that can be seen, in logical units. Patterns are drawn
 * square by square, and must not walk through parts nobody sees. */
static tti_rect visible_part(const tti_picture *picture, tti_rect rect)
{
    int scale = picture->scale;
    tti_rect clip = rect_between(picture->clip.x / scale, picture->clip.y / scale,
                                 (picture->clip.x + picture->clip.width + scale - 1) / scale,
                                 (picture->clip.y + picture->clip.height + scale - 1) / scale);

    return tti_rect_common(clip, rect);
}

void tti_checker(tti_picture *picture, tti_rect rect, int square)
{
    tti_rect seen = visible_part(picture, rect);

    tti_fill(picture, rect, TTI_PAPER);
    for (int y = seen.y; y < seen.y + seen.height; y++) {
        for (int x = seen.x; x < seen.x + seen.width; x++) {
            /* seen lies inside rect, so the differences are not negative. */
            unsigned column = ((unsigned)x - (unsigned)rect.x) / (unsigned)square;
            unsigned row = ((unsigned)y - (unsigned)rect.y) / (unsigned)square;
            if ((column + row) % 2 == 1)
                tti_fill(picture, (tti_rect){x, y, 1, 1}, TTI_INK);
        }
    }
}

void tti_dots(tti_picture *picture, tti_rect rect, int square)
{
    tti_rect seen = visible_part(picture, rect);
    int in = (square - TTI_DOT) / 2;
    /* seen lies inside rect, so the differences are not negative. */
    int first_column = (int)(((unsigned)seen.x - (unsigned)rect.x) / (unsigned)square);
    int first_row = (int)(((unsigned)seen.y - (unsigned)rect.y) / (unsigned)square);
    tti_rect before = picture->clip;

    tti_fill(picture, rect, TTI_PAPER);
    picture->clip = tti_rect_common(before, tti_picture_pixels(picture, seen));
    for (int row = first_row;; row++) {
        int y = sum(rect.y, row * square + in);
        if (y >= sum(seen.y, seen.height))
            break;
        for (int column = first_column;; column++) {
            int x = sum(rect.x, column * square + in);
            if (x >= sum(seen.x, seen.width))
                break;
            tti_fill(picture, (tti_rect){x, y, TTI_DOT, TTI_DOT}, TTI_INK);
        }
    }
    picture->clip = before;
}

void tti_hatch(tti_picture *picture, tti_rect rect)
{
    enum { STEP = 8, INK = 5 };
    tti_rect seen = visible_part(picture, rect);
    tti_rect before = picture->clip;

    tti_fill(picture, rect, TTI_PAPER);
    picture->clip = tti_rect_common(before, tti_picture_pixels(picture, seen));
    for (int y = seen.y; y < seen.y + seen.height; y++) {
        /* seen lies inside rect, so the differences are not negative. */
        unsigned moved = ((unsigned)seen.x - (unsigned)rect.x) + ((unsigned)y - (unsigned)rect.y);
        for (int x = sum(seen.x, -(int)(moved % STEP)); x < seen.x + seen.width; x += STEP)
            tti_fill(picture, (tti_rect){x, y, INK, 1}, TTI_INK);
    }
    picture->clip = before;
}

void tti_dotted_line(tti_picture *picture, int x, int y, int length, int down)
{
    tti_rect seen = visible_part(picture, down ? (tti_rect){x, y, TTI_DOT, length}
                                               : (tti_rect){x, y, length, TTI_DOT});
    int start = down ? y : x;
    int seen_start = down ? seen.y : seen.x;
    int seen_end = seen_start + (down ? seen.height : seen.width);
    int dots = sum(length, TTI_DOT_STEP - TTI_DOT) / TTI_DOT_STEP;
    int rest = length - (dots * TTI_DOT_STEP - (TTI_DOT_STEP - TTI_DOT));
    int first;

    if (dots < 1 || seen.width <= 0 || seen.height <= 0)
        return;
    start = sum(start, rest / 2);
    first = greater(0, sum(seen_start, -start) / TTI_DOT_STEP - 1);
    for (int i = first; i < dots; i++) {
        int at = sum(start, i * TTI_DOT_STEP);
        if (at >= seen_end)
            break;
        tti_fill(picture, (tti_rect){down ? x : at, down ? at : y, TTI_DOT, TTI_DOT}, TTI_INK);
    }
}

void tti_dotted_frame(tti_picture *picture, tti_rect rect, int round)
{
    int near_corner = round ? TTI_CORNER_ROWS : TTI_DOT_STEP;
    int in = round ? 1 : 0;
    int right = sum(sum(rect.x, rect.width), -TTI_DOT);
    int bottom = sum(sum(rect.y, rect.height), -TTI_DOT);
    int across = sum(rect.width, -2 * near_corner);
    int down = sum(rect.height, -2 * near_corner);
    tti_rect before = picture->clip;

    /* Nothing may stick out of a rectangle that is smaller than its corners. */
    picture->clip = tti_rect_common(before, tti_picture_pixels(picture, rect));
    for (int i = 0; i < 4; i++) {
        int x = i % 2 == 0 ? sum(rect.x, in) : sum(right, -in);
        int y = i < 2 ? sum(rect.y, in) : sum(bottom, -in);
        tti_fill(picture, (tti_rect){x, y, TTI_DOT, TTI_DOT}, TTI_INK);
    }
    tti_dotted_line(picture, sum(rect.x, near_corner), rect.y, across, 0);
    tti_dotted_line(picture, sum(rect.x, near_corner), bottom, across, 0);
    tti_dotted_line(picture, rect.x, sum(rect.y, near_corner), down, 1);
    tti_dotted_line(picture, right, sum(rect.y, near_corner), down, 1);
    picture->clip = before;
}

static void draw_letter(tti_picture *picture, const tti_font *font, int x, int y,
                        const unsigned char *letter, int colour)
{
    for (int row = 0; row < font->height; row++) {
        const unsigned char *bits = letter + row * (font->width / 8);
        int column = 0;
        while (column < font->width) {
            int start = column;
            while (column < font->width && (bits[column / 8] >> (column % 8) & 1))
                column++;
            if (column > start)
                tti_fill(picture, (tti_rect){sum(x, start), sum(y, row), column - start, 1},
                         colour);
            else
                column++;
        }
    }
}

/* A letter of a system font is drawn for this very scale, in whole pixels. */
static void draw_system_letter(tti_picture *picture, const tti_letter *letter, int x, int y,
                               int colour)
{
    int left = sum(x, letter->left);
    int top = sum(pixels(picture, y), letter->top);

    for (int row = 0; row < letter->height; row++) {
        const unsigned char *bits = letter->bits + (size_t)row * (size_t)letter->stride;
        int column = 0;
        while (column < letter->width) {
            int start = column;
            while (column < letter->width && (bits[column / 8] << (column % 8) & 0x80))
                column++;
            if (column > start)
                fill_pixels(picture,
                            (tti_rect){sum(left, start), sum(top, row), column - start, 1},
                            colour);
            else
                column++;
        }
    }
}

/* A letter we do not have must be seen to be missing. */
static void draw_missing(tti_picture *picture, const tti_font *font, int x, int y, int colour)
{
    int width = font->outlines == NULL ? font->width : font->height / 2;
    int line = greater(1, width / 8);
    tti_rect box = {sum(x, line), sum(y, font->height / 8), width - 2 * line,
                    font->height - font->height / 4};

    tti_frame(picture, box, line, colour);
}

/* Letters of a system font follow each other in pixels, not in logical units. */
static void draw_system_text(tti_picture *picture, const tti_font *font, int x, int y,
                             const char *text, const char *end, int colour)
{
    int right = picture->clip.x + picture->clip.width;
    int32_t code;

    x = pixels(picture, x);
    while (x < right && text != end && (code = tti_next_character(&text)) != 0) {
        const tti_letter *letter = tti_system_letter(font, code, picture->scale);
        if (letter->found)
            draw_system_letter(picture, letter, x, y, colour);
        else
            draw_missing(picture, font, x / picture->scale, y, colour);
        x = sum(x, letter->advance);
    }
}

static void draw_bundled_text(tti_picture *picture, const tti_font *font, int x, int y,
                              const char *text, const char *end, int colour)
{
    int right = (picture->clip.x + picture->clip.width + picture->scale - 1) / picture->scale;
    int32_t code;

    while (x < right && text != end && (code = tti_next_character(&text)) != 0) {
        const unsigned char *letter = tti_font_letter(font, code);
        int width = tti_letter_width(font, code);
        if (letter == NULL)
            draw_missing(picture, font, x, y, colour);
        else /* an accent goes onto the letter before it */
            draw_letter(picture, font, sum(x, width - font->width), y, letter, colour);
        x = sum(x, width);
    }
}

/* Text may be very long. What is right of the clip is not looked at. */
static void text_until(tti_picture *picture, const tti_font *font, int x, int y,
                       const char *text, const char *end, int colour)
{
    if (font->outlines != NULL)
        draw_system_text(picture, font, x, y, text, end, colour);
    else
        draw_bundled_text(picture, font, x, y, text, end, colour);
}

void tti_text(tti_picture *picture, const tti_font *font, int x, int y, const char *text,
              int colour)
{
    text_until(picture, font, x, y, text, NULL, colour);
}

void tti_text_part(tti_picture *picture, const tti_font *font, int x, int y, const char *text,
                   int bytes, int colour)
{
    text_until(picture, font, x, y, text, text + bytes, colour);
}

void tti_bits(tti_picture *picture, int x, int y, const unsigned char *bits, int stride,
              int width, int height)
{
    tti_rect part = tti_rect_common(picture->clip, (tti_rect){x, y, width, height});

    for (int row = part.y; row < part.y + part.height; row++) {
        const unsigned char *from = bits + (size_t)(row - y) * (size_t)stride;
        unsigned char *to = picture->bits + (size_t)row * (size_t)picture->stride;
        for (int column = part.x; column < part.x + part.width; column++) {
            int bit = 1 << (column & 7);
            if (from[(column - x) >> 3] >> ((column - x) & 7) & 1)
                to[column >> 3] = (unsigned char)(to[column >> 3] | bit);
            else
                to[column >> 3] = (unsigned char)(to[column >> 3] & ~bit);
        }
    }
}
