/* The bundled fonts, whose letters all have one width, fonts of the system, and
 * UTF-8. */
#ifndef TTI_FONT_H
#define TTI_FONT_H

#include <stddef.h>
#include <stdint.h>

struct tti_outlines;

typedef struct {
    int width;  /* of every letter; 0: they differ */
    int height; /* of a line */
    int letters;
    const uint16_t *codes; /* sorted */
    /* height rows per letter, top first; the leftmost pixel is the lowest bit
     * of the first byte. */
    const unsigned char *bits;
    int times; /* the letters are drawn so many times larger than their bits are */
    struct tti_outlines *outlines; /* of a system font, or NULL */
} tti_font;

/* The normal font in twice its size. */
const tti_font *tti_font_doubled(void);

/* A letter of a system font, drawn for one scale. */
typedef struct {
    int found;
    int advance;       /* to the next letter, pixels */
    int left, top;     /* from the corner of the line to the picture, pixels */
    int width, height; /* pixels */
    int stride;
    const unsigned char *bits; /* the leftmost pixel is the highest bit */
} tti_letter;

extern const tti_font tti_font_normal; /* 8 x 16 */
extern const tti_font tti_font_bold;   /* 8 x 16 */
extern const tti_font tti_font_large;  /* 16 x 32, bold */

/* The size of the built-in font that is nearest: 16 or 32. */
int tti_built_in_size(int size);

/* The rows of a letter, or NULL if the font does not have it. */
const unsigned char *tti_font_letter(const tti_font *font, int32_t code);

/* Reads one character and moves *text behind it. Returns 0 at the end of the
 * text, and -1 for a byte that is not valid UTF-8. */
int32_t tti_next_character(const char **text);
/* The same for a part of a text. What is behind its end is not looked at, and a zero within it is
 * not valid. If end is NULL, a zero ends the text. */
int32_t tti_next_within(const char **text, const char *end);
/* How many bytes from here on are plain letters for sure, one byte each and nothing special. For
 * large texts: it looks at many together, and stops at the first group with something else. */
int tti_plain_letters(const char *text, const char *end);

/* Also counts characters that will be shown as a box. */
int tti_text_length(const char *text);

/* In logical units, and never more than TTI_TEXT_WIDTH_MOST: longer text is cut
 * anyway. */
enum { TTI_TEXT_WIDTH_MOST = 32767 };
/* An accent that belongs to the letter before it, such as U+030C. File names often have
 * them. If the font has the accent, it takes no room of its own. */
int tti_is_mark(int32_t code);
int tti_letter_width(const tti_font *font, int32_t code);
int tti_text_width(const tti_font *font, const char *text);
/* How many bytes from the beginning fit into this room. */
int tti_fitting_bytes(const tti_font *font, const char *text, int room);
/* The width of the first bytes as they are drawn at this scale. That can be a
 * little less than what the layout keeps free for a system font. */
int tti_drawn_width(const tti_font *font, const char *text, int bytes, int scale);
/* Of the first bytes. */
int tti_part_width(const tti_font *font, const char *text, int bytes);

/* Text in lines: they end with a line feed, or between two words before they get
 * wider than room. A word that is wider than that has a line of its own. Says how
 * many bytes this line has, and returns where the next one starts, or NULL. */
const char *tti_line(const tti_font *font, const char *text, int room, int *bytes);

#endif
