/* The side of the paper that is seen in the print window, and the arrows below it that turn the
 * sheets over. It says which page it needs, and somebody else has the program draw it. */
#ifndef TTI_PRINT_PREVIEW_H
#define TTI_PRINT_PREVIEW_H

#include "print_sheets.h"
#include "twotone.h"

#include <stdint.h>

typedef struct {
    int all, picture, back, forward, label; /* handles */
    int is_colourful;
    tti_sheets sheets;
    int count;    /* of pages, or TTI_PRINT_NOT_SAID and so on */
    int place;    /* of the side that is seen: 0, 1 ... */
    int slot;     /* the place on it for the next page */
    int is_ready; /* nothing is missing there */

    int room_width, room_height; /* of the picture, in real pixels */
    int width, height;           /* of the paper in it */
    uint32_t *pixels;            /* of the paper */
} tti_print_preview;

/* 0, or an error. What it holds is freed with tti_preview_free() in any case. */
int tti_preview_make(tti_print_preview *preview, int parent);
void tti_preview_free(tti_print_preview *preview);
void tti_preview_enable(tti_print_preview *preview, int is_enabled);

/* What there is to see. If it is the same as before, nothing happens. */
void tti_preview_set(tti_print_preview *preview, const tti_sheets *sheets, int count);
/* The page that it needs now, or 0. */
int tti_preview_page(tti_print_preview *preview);
/* Here it is. */
void tti_preview_take(tti_print_preview *preview, const tti_drawing *drawing,
                      const tti_faces *faces);
void tti_preview_event(tti_print_preview *preview, const tt_event *event);

#endif
