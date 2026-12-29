/* The drawing core: draws into plain memory, knows no display server.
 *
 * All coordinates are logical units; the picture multiplies them by its scale.
 * Whatever the numbers, nothing is ever written outside the clip. */
#ifndef TTI_PICTURE_H
#define TTI_PICTURE_H

#include "font.h"

typedef struct {
    int x, y, width, height;
} tti_rect;

typedef struct {
    int width, height; /* in pixels */
    int scale;         /* pixels per logical unit: 1, 2 or 3 */
    int stride;        /* bytes per row */
    tti_rect clip;     /* in pixels, always inside the picture */
    /* One bit per pixel, 1 is ink. The leftmost pixel is the lowest bit. */
    unsigned char *bits;
} tti_picture;

enum { TTI_PICTURE_SIDE_MOST = 32767 }; /* X cannot do more */
/* Places and sizes in a window go up to here. A scrolled area can hold much more than a
 * picture: 65,535 items of a usual height. Three times this, in pixels, fits an int. */
enum { TTI_FAR = 4000000 };

tti_rect tti_rect_common(tti_rect a, tti_rect b);
tti_rect tti_rect_around(tti_rect a, tti_rect b);
tti_rect tti_rect_grown(tti_rect rect, int by);
/* Near enough to a picture that plain arithmetic with it cannot overflow. */
tti_rect tti_rect_sane(tti_rect rect);
int tti_rect_contains(tti_rect rect, int x, int y);

/* A resized picture is empty paper. Returns 0 or TT_ERROR_...; after an error
 * the picture is unchanged. Start with a structure of zeros. */
int tti_picture_resize(tti_picture *picture, int width, int height, int scale);
void tti_picture_free(tti_picture *picture);

/* Pixels that a logical rectangle covers, cut to the picture. */
tti_rect tti_picture_pixels(const tti_picture *picture, tti_rect rect);
void tti_picture_clip(tti_picture *picture, tti_rect rect);
void tti_picture_clip_all(tti_picture *picture);

void tti_fill(tti_picture *picture, tti_rect rect, int colour);
void tti_frame(tti_picture *picture, tti_rect rect, int thickness, int colour);
/* insets says how many units are missing at both ends of the first rows, and
 * in reverse order of the last ones. */
void tti_fill_round(tti_picture *picture, tti_rect rect, const int *insets, int rows, int colour);
void tti_checker(tti_picture *picture, tti_rect rect, int square);
/* Dots of TTI_DOT, one in the middle of each square of this size. The squares are
 * counted from the corner of rect. */
void tti_dots(tti_picture *picture, tti_rect rect, int square);
/* Strokes from lower left to upper right, as in "/". */
void tti_hatch(tti_picture *picture, tti_rect rect);
/* Dots from start to end, the same distance from both. */
void tti_dotted_line(tti_picture *picture, int x, int y, int length, int down);
/* A dotted line along the inside of rect. round moves the corner dots in. */
void tti_dotted_frame(tti_picture *picture, tti_rect rect, int round);

/* Puts these bits in as they are, 1 is ink. Here x and y are pixels, not units. */
void tti_bits(tti_picture *picture, int x, int y, const unsigned char *bits, int stride,
              int width, int height);
void tti_text(tti_picture *picture, const tti_font *font, int x, int y, const char *text,
              int colour);
/* Only the first bytes of the text. */
void tti_text_part(tti_picture *picture, const tti_font *font, int x, int y, const char *text,
                   int bytes, int colour);

#endif
