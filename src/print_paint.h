/* A drawing as pixels, as small as the preview of a page needs it. It is the same drawing that
 * goes into the PDF, so what is seen and what is printed cannot differ. */
#ifndef TTI_PRINT_PAINT_H
#define TTI_PRINT_PAINT_H

#include "pdf.h"

#include <stdint.h>

typedef struct {
    uint32_t *pixels;  /* 0xRRGGBB, row after row */
    int width, height; /* 1 to TTI_PRINT_PAINT_MOST */
    int shown_width;   /* so many thousandths of a millimetre are the whole width */
    int is_colourful;  /* 0: the pixels of pictures are black or white, nothing between */
} tti_print_painting;
enum { TTI_PRINT_PAINT_MOST = 4096 };

/* 0, or TT_ERROR_MEMORY. */
int tti_print_paint(const tti_print_painting *on, const tti_drawing *drawing,
                    const tti_faces *faces, const tti_placed *placed);

#endif
