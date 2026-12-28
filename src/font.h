/* Bitmap fonts with letters of one width, and UTF-8. */
#ifndef TTI_FONT_H
#define TTI_FONT_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    int width, height;
    int letters;
    const uint16_t *codes; /* sorted */
    /* height rows per letter, top first; the leftmost pixel is the lowest bit
     * of the first byte. */
    const unsigned char *bits;
} tti_font;

extern const tti_font tti_font_normal; /* 8 x 16 */
extern const tti_font tti_font_bold;   /* 8 x 16 */
extern const tti_font tti_font_large;  /* 16 x 32, bold */

/* The rows of a letter, or NULL if the font does not have it. */
const unsigned char *tti_font_letter(const tti_font *font, int32_t code);

/* Reads one character and moves *text behind it. Returns 0 at the end of the
 * text, and -1 for a byte that is not valid UTF-8. */
int32_t tti_next_character(const char **text);

/* Also counts characters that will be shown as a box. */
int tti_text_length(const char *text);

#endif
