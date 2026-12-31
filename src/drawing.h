/* What a program has drawn, written down: text as text and lines as lines. Nothing in here
 * knows what it is drawn on. A page for the printer is made from it, and later a part of a
 * window can be.
 *
 * All numbers are in the units of the program, and y goes down. */
#ifndef TTI_DRAWING_H
#define TTI_DRAWING_H

#include "face.h"

#include <stddef.h>
#include <stdint.h>

enum {
    TTI_DRAWN_UNITS = 1, /* numbers: so many units are the width and the height; 0: the usual */
    TTI_DRAWN_TEXT,      /* face, size, colour, x, y */
    TTI_DRAWN_LINE,      /* x1, y1, x2, y2, width, colour */
    TTI_DRAWN_BOX,       /* x, y, width, height, line, colour */
    TTI_DRAWN_PICTURE    /* x, y, width, height, pixels wide, pixels high, colour */
};
enum { TTI_DRAWN_NUMBERS = 7 };

typedef struct {
    int32_t what;
    int32_t numbers[TTI_DRAWN_NUMBERS];
    int64_t length; /* of what follows: */
    const unsigned char *bytes; /* the text; or the pixels: 3 bytes for each, or if colour is not
                                 * -1, one bit for each, 1 is ink, rows of whole bytes */
} tti_drawn;

typedef struct {
    unsigned char *bytes;
    size_t used, room;
    int is_failed; /* there was no memory for something */
} tti_drawing;

void tti_drawing_add(tti_drawing *drawing, const tti_drawn *drawn);
/* Makes room for the bytes and returns it, or NULL. */
unsigned char *tti_drawing_add_room(tti_drawing *drawing, const tti_drawn *drawn);
/* Start with at = 0. 0 at the end. */
int tti_drawing_next(const tti_drawing *drawing, size_t *at, tti_drawn *drawn);
/* Empty again, but it keeps its room. */
void tti_drawing_clear(tti_drawing *drawing);
void tti_drawing_free(tti_drawing *drawing);

/* ---- Text ---- */

/* A text has at most so many bytes, and a font this size: the sums stay within 64 bits. */
enum { TTI_DRAWN_TEXT_MOST = 1000000, TTI_DRAWN_SIZE_MOST = 1000000 };

/* Goes through a text letter by letter. at counts in units of the font, and a tab goes to the
 * next place that is a multiple of 8 spaces away from the start. */
typedef struct {
    tti_face *face;
    const char *text, *end;
    int64_t at;      /* where the letter starts */
    int64_t advance; /* and how wide it is */
    int32_t code;    /* '\t' for a tab, TTI_NO_LETTER for a byte that is none */
    tti_shape shape;
} tti_walk;
tti_walk tti_walk_start(tti_face *face, const char *text, int length);
int tti_walk_next(tti_walk *walk); /* 0 at the end */

/* In the units of the program, never less than it is. */
int tti_walk_width(tti_face *face, int size, const char *text, int length);
/* How many bytes fit into this width, at least one letter. They end after a space if there is
 * one. */
int tti_walk_fitting(tti_face *face, int size, const char *text, int length, int width);

#endif
