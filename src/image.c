#include "image.h"
#include "input.h"
#include "layout.h"
#include "look.h"
#include "paint.h"
#include "twotone.h"
#include "window.h"

#include <stdlib.h>
#include <string.h>

tti_image *tti_image_new(void) { return calloc(1, sizeof(tti_image)); }

static void forget(tti_image *image)
{
    free(image->bits);
    free(image->pixels);
    image->bits = NULL;
    image->pixels = NULL;
    image->format = image->width = image->height = 0;
}

void tti_image_free(tti_image *image)
{
    if (image == NULL)
        return;
    forget(image);
    free(image);
}

static unsigned char turned(unsigned char byte)
{
    int result = 0;

    for (int bit = 0; bit < 8; bit++)
        if (byte >> bit & 1)
            result |= 0x80 >> bit;
    return (unsigned char)result;
}

/* In files the highest bit is at the left, in our pictures the lowest. */
static void copy_bits(tti_image *image, int stride, const unsigned char *from)
{
    unsigned char table[256];

    for (int i = 0; i < 256; i++)
        table[i] = turned((unsigned char)i);
    for (int y = 0; y < image->height; y++)
        for (int x = 0; x < image->stride; x++)
            image->bits[(size_t)y * (size_t)image->stride + (size_t)x] =
                table[from[(size_t)y * (size_t)stride + (size_t)x]];
}

static void copy_pixels(tti_image *image, int stride, const unsigned char *from)
{
    size_t row = (size_t)image->width * sizeof *image->pixels;

    for (int y = 0; y < image->height; y++)
        memcpy(image->pixels + (size_t)y * (size_t)image->width,
               from + (size_t)y * (size_t)stride, row);
}

int tti_image_set(tti_image *image, int format, int width, int height, int stride,
                  const void *pixels)
{
    if (format == 0) {
        forget(image);
        return 0;
    }
    /* A film brings the same size again and again. */
    if (format != image->format || width != image->width || height != image->height) {
        size_t row = format == TT_PICTURE_BITS ? ((size_t)width + 7) / 8
                                               : (size_t)width * sizeof *image->pixels;
        void *memory = malloc(row * (size_t)height);
        if (memory == NULL)
            return TT_ERROR_MEMORY;
        forget(image);
        image->format = format;
        image->width = width;
        image->height = height;
        if (format == TT_PICTURE_BITS) {
            image->bits = memory;
            image->stride = (int)row;
        } else {
            image->pixels = memory;
        }
    }
    if (format == TT_PICTURE_BITS)
        copy_bits(image, stride, pixels);
    else
        copy_pixels(image, stride, pixels);
    return 0;
}

/* ---- Where it is ---- */

tti_rect tti_image_place(const tti_item *item)
{
    tti_rect rect = tti_layout_body(item);
    int scale = tti_windows[item->window].picture.scale;

    return (tti_rect){rect.x * scale, rect.y * scale, rect.width * scale, rect.height * scale};
}

/* The whole picture, in the middle of its place. It can be larger. */
static tti_rect whole(const tti_item *item)
{
    tti_rect place = tti_image_place(item);
    const tti_image *image = item->image;

    return (tti_rect){place.x + (place.width - image->width) / 2,
                      place.y + (place.height - image->height) / 2, image->width, image->height};
}

void tti_image_draw(tti_picture *picture, const tti_item *item, int state)
{
    tti_rect before = picture->clip;
    tti_rect at;

    (void)state;
    if (tti_layout_frame(item) > 0)
        tti_frame(picture, item->rect, tti_layout_frame(item), TTI_INK);
    if (item->image->format != TT_PICTURE_BITS)
        return;
    at = whole(item);
    picture->clip = tti_rect_common(before, tti_image_place(item));
    tti_bits(picture, at.x, at.y, item->image->bits, item->image->stride, at.width, at.height);
    picture->clip = before;
}

void tti_images_placed(int window)
{
    for (int i = tti_item_after(tti_windows[window].item); i >= 0; i = tti_item_after(i)) {
        tti_image *image = tti_items[i].image;
        tti_rect place;
        if (image == NULL)
            continue;
        place = tti_image_place(&tti_items[i]);
        if (place.width != image->told_width || place.height != image->told_height) {
            image->told_width = place.width;
            image->told_height = place.height;
            tti_input_tell(TT_EVENT_SIZE, i);
        }
    }
}

int tti_window_coloured(int window, int after, tti_rect part, tti_coloured *coloured)
{
    const tti_window *w = &tti_windows[window];
    int i = after < 0 ? w->item : after;

    if (w->pictures == 0)
        return -1;
    while ((i = tti_item_after_open(i)) >= 0) {
        const tti_image *image = tti_items[i].image;
        tti_rect at;
        tti_rect seen;
        if (image == NULL || image->pixels == NULL)
            continue;
        at = whole(&tti_items[i]);
        seen = tti_rect_common(at, tti_image_place(&tti_items[i]));
        seen = tti_rect_common(seen, tti_picture_pixels(&w->picture, tti_items[i].view));
        seen = tti_rect_common(seen, part);
        if (seen.width <= 0 || seen.height <= 0)
            continue;
        coloured->rect = seen;
        coloured->stride = image->width;
        coloured->pixels = image->pixels + (size_t)(seen.y - at.y) * (size_t)image->width +
                           (size_t)(seen.x - at.x);
        return i;
    }
    return -1;
}
