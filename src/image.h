/* A place for a picture that the program gives. It is shown as it is.
 *
 * A picture with one bit per pixel is drawn into the picture of the window, like
 * everything else. One in colours is not: the picture of the window has two colours, and
 * is empty there. The carrier puts the colours in when it sends that part. So a window
 * needs memory for colours only where there are some. */
#ifndef TTI_IMAGE_H
#define TTI_IMAGE_H

#include "carrier.h"
#include "item.h"

typedef struct tti_image {
    int format; /* TT_PICTURE_..., or 0: no picture */
    int width, height;
    unsigned char *bits; /* like those of tti_picture; or NULL */
    int stride;
    uint32_t *pixels;    /* a row directly after the other; or NULL */
    int told_width, told_height; /* what the program knows about its place */
} tti_image;

tti_image *tti_image_new(void); /* NULL if there is no memory */
void tti_image_free(tti_image *image); /* NULL is allowed */
/* Is this a picture at all, in one of the formats TT_PICTURE_...? */
int tti_image_acceptable(int format, int width, int height, int stride, const void *pixels);
/* What the program gives is checked already. 0, or an error; then nothing has changed. */
int tti_image_set(tti_image *image, int format, int width, int height, int stride,
                  const void *pixels);

/* The place in the window, in pixels. */
tti_rect tti_image_place(const tti_item *item);
void tti_image_draw(tti_picture *picture, const tti_item *item, int state);
/* What can be seen of a picture in colours, in this part of the window. Around an item that
 * lies on it, there are up to TTI_IMAGE_PIECES of it. 0 if there is nothing of this one. */
enum { TTI_IMAGE_PIECES = 4 };
int tti_image_seen(const tti_item *item, int piece, tti_rect part, tti_coloured *coloured);
/* The items have got their places: tells the program which sizes are others now. */
void tti_images_placed(int window);

#endif
