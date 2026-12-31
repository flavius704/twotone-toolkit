/* Fonts for drawings: no pixels, but shapes in the units of the font, for any size. */
#ifndef TTI_FACE_H
#define TTI_FACE_H

#include <stddef.h>
#include <stdint.h>

/* One letter of a face. */
typedef struct {
    int32_t code; /* 0: an unused place */
    int glyph;    /* the number that the font gives it. 0: it has none, and a box is shown */
    int advance;  /* to the next letter */
} tti_shape;

/* Bytes that are no letters. They are shown as a box, too. */
enum { TTI_NO_LETTER = 0x110000 };

typedef struct {
    char *name;
    int line;    /* the height of a line, from the highest to the lowest point of the letters */
    int ascent;  /* from the top of the line down to where the letters stand */
    int em;      /* what other programs call the size of the font */
    void *system; /* what FreeType has opened, or NULL: the bundled font */
    tti_shape *known; /* letters that were asked for lately */
} tti_face;

/* The fonts that the pages of one print use. They stay until the end: the numbers in the
 * drawings mean them. */
enum { TTI_FACES_MOST = 64 };
typedef struct {
    tti_face *all[TTI_FACES_MOST];
    int count;
} tti_faces;

/* A font by its name, as for tt_set_font(). number says which it is. 1 if that exact font is
 * not there: then it is the bundled one. Or an error. */
int tti_faces_find(tti_faces *faces, const char *name, int *number);
void tti_faces_free(tti_faces *faces);

/* Never fails. A code below 32 is a mistake in a text, and a box. */
tti_shape tti_face_shape(tti_face *face, int32_t code);

/* Follows the outline of a letter. All numbers are thirds of the units of the font, y goes
 * up, and 0 is where the letters stand. In thirds, because the curves of TrueType, which have
 * one point between two others, become curves with two points without any rounding. */
typedef struct {
    void (*move)(void *to, long x, long y);
    void (*line)(void *to, long x, long y);
    void (*curve)(void *to, long x1, long y1, long x2, long y2, long x, long y);
    void *to;
} tti_pen;
void tti_face_draw(tti_face *face, tti_shape shape, const tti_pen *pen);

/* Can the file of this font, or a part of it, be put into another file? Only TrueType, and only
 * if the font does not forbid it. */
int tti_face_is_embeddable(const tti_face *face);
/* A table of the font file, such as "glyf". 0, or an error; free() is for the caller. */
int tti_face_table(const tti_face *face, const char *name, unsigned char **bytes, size_t *length);
/* The name inside the font file, or a name for the bundled one. Never NULL. */
const char *tti_face_real_name(const tti_face *face);

#endif
