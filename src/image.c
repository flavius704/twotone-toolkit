#include "image.h"
#include "colours.h"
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

/* In files the highest bit is at the left, in our pictures the lowest. In a photograph, 1
 * is dark, and ours is ink: that can be the lighter one. */
static void copy_bits(tti_image *image, int stride, const unsigned char *from)
{
    int others = image->format == TT_PICTURE_PHOTO && tti_scheme_is_light() ? 0xFF : 0;
    unsigned char table[256];

    for (int i = 0; i < 256; i++)
        table[i] = turned((unsigned char)(i ^ others));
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

int tti_image_acceptable(int format, int width, int height, int stride, const void *pixels)
{
    return pixels != NULL && format >= TT_PICTURE_BITS && format <= TT_PICTURE_PHOTO &&
           width >= 1 && height >= 1 && width <= TTI_PICTURE_SIDE_MOST &&
           height <= TTI_PICTURE_SIDE_MOST &&
           stride >= (format == TT_PICTURE_RGB ? width * 4 : (width + 7) / 8);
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
        size_t row = format == TT_PICTURE_RGB ? (size_t)width * sizeof *image->pixels
                                              : ((size_t)width + 7) / 8;
        void *memory = malloc(row * (size_t)height);
        if (memory == NULL)
            return TT_ERROR_MEMORY;
        forget(image);
        image->format = format;
        image->width = width;
        image->height = height;
        if (format == TT_PICTURE_RGB) {
            image->pixels = memory;
        } else {
            image->bits = memory;
            image->stride = (int)row;
        }
    }
    if (format == TT_PICTURE_RGB)
        copy_pixels(image, stride, pixels);
    else
        copy_bits(image, stride, pixels);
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
    if (tti_layout_fills_screen(item)) /* little light beside it */
        tti_fill(picture, item->rect, tti_scheme_is_light() ? TTI_PAPER : TTI_INK);
    if (item->image->bits != NULL) {
        at = whole(item);
        picture->clip = tti_rect_common(before, tti_image_place(item));
        tti_bits(picture, at.x, at.y, item->image->bits, item->image->stride, at.width, at.height);
        picture->clip = before;
    }
    if (item->first >= 0)
        tti_fill(picture, tti_layout_over(item), TTI_PAPER);
}

void tti_images_placed(int window)
{
    for (int i = tti_item_after(tti_windows[window].item); i >= 0; i = tti_item_after(i)) {
        tti_image *image = tti_items[i].image;
        tti_rect place;
        if (image == NULL || tti_input_is_left_out(i)) /* it has no place now */
            continue;
        place = tti_image_place(&tti_items[i]);
        if (place.width != image->told_width || place.height != image->told_height) {
            image->told_width = place.width;
            image->told_height = place.height;
            tti_input_tell(TT_EVENT_SIZE, i);
        }
    }
}

/* What is left of it around the middle: above, at the left, at the right, and below. */
static tti_rect around(tti_rect all, tti_rect middle, int piece)
{
    int right;
    int below;

    middle = tti_rect_common(all, middle);
    if (middle.width <= 0 || middle.height <= 0)
        return piece == 0 ? all : (tti_rect){0, 0, 0, 0};
    right = middle.x + middle.width;
    below = middle.y + middle.height;
    switch (piece) {
    case 0: return (tti_rect){all.x, all.y, all.width, middle.y - all.y};
    case 1: return (tti_rect){all.x, middle.y, middle.x - all.x, middle.height};
    case 2: return (tti_rect){right, middle.y, all.x + all.width - right, middle.height};
    case 3: return (tti_rect){all.x, below, all.width, all.y + all.height - below};
    default: return (tti_rect){0, 0, 0, 0};
    }
}

int tti_image_seen(const tti_item *item, int piece, tti_rect part, tti_coloured *coloured)
{
    const tti_picture *picture = &tti_windows[item->window].picture;
    const tti_image *image = item->image;
    tti_rect at = whole(item);
    tti_rect seen = tti_rect_common(at, tti_image_place(item));

    seen = tti_rect_common(seen, tti_picture_pixels(picture, item->view));
    seen = tti_rect_common(seen, part);
    seen = around(seen, tti_picture_pixels(picture, tti_layout_over(item)), piece);
    coloured->rect = seen;
    coloured->stride = image->width;
    if (seen.width <= 0 || seen.height <= 0)
        return 0;
    coloured->pixels = image->pixels + (size_t)(seen.y - at.y) * (size_t)image->width +
                       (size_t)(seen.x - at.x);
    return 1;
}
