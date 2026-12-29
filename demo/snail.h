/* A snail in a labyrinth, drawn by the program itself in the size that is needed. */
#ifndef SNAIL_H
#define SNAIL_H

#include <stdint.h>

/* 0xRRGGBB for each pixel. */
void snail_in_colours(uint32_t *pixels, int width, int height);
/* One bit for each pixel, 1 is black, the highest bit at the left. */
void snail_in_black(unsigned char *bits, int stride, int width, int height);

#endif
