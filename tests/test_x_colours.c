/* Pictures on X displays with another number of colours. The number of bits is the
 * argument: 24, 16 or 8. */
#include "check.h"
#include "image.h"
#include "twotone.h"
#include "window.h"

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <stdlib.h>

static tt_event event;

static void settle(void)
{
    while (tt_wait(&event, 150) > 0)
        ;
}

/* The highest bits of a colour, as they are in the mask. */
static unsigned long kept(unsigned long mask, unsigned colour)
{
    int bits = 0;
    int below = 0;

    while (!(mask >> below & 1))
        below++;
    while (mask >> (below + bits) & 1)
        bits++;
    return (unsigned long)(colour >> (8 - bits)) << below;
}

static void check_colours(void)
{
    enum { WIDTH = 64, HEIGHT = 40 };
    static uint32_t pixels[WIDTH * HEIGHT];
    Display *outside = XOpenDisplay(NULL);
    Visual *visual = DefaultVisual(outside, DefaultScreen(outside));
    int window = tt_window("Colours", TT_COLOURS_FULL);
    int picture = tt_picture(window);
    int width;
    int height;
    int wrong = 0;
    tti_rect place;
    Window root;
    Window parent;
    Window *children;
    unsigned count;
    XImage *image;

    for (int i = 0; i < WIDTH * HEIGHT; i++)
        pixels[i] = (uint32_t)(i * 3 % 256) << 16 | (uint32_t)(i * 5 % 256) << 8 |
                    (uint32_t)(i * 7 % 256);
    tt_set_size(picture, 100, 80);
    CHECK(tt_show(window) == 0);
    settle();
    CHECK(tt_picture_size(picture, &width, &height) == 0);
    CHECK(tt_set_picture(picture, TT_PICTURE_RGB, WIDTH, HEIGHT, WIDTH * 4, pixels) == 0);
    settle();
    place = tti_image_place(&tti_items[tti_item_find(picture)]);
    XQueryTree(outside, DefaultRootWindow(outside), &root, &parent, &children, &count);
    CHECK(count > 0);
    XSync(outside, False);
    image = XGetImage(outside, children[count - 1], place.x + (width - WIDTH) / 2,
                      place.y + (height - HEIGHT) / 2, WIDTH, HEIGHT, AllPlanes, ZPixmap);
    CHECK(image != NULL);
    for (int i = 0; image != NULL && i < WIDTH * HEIGHT; i++)
        wrong += (XGetPixel(image, i % WIDTH, i / WIDTH) &
                  (visual->red_mask | visual->green_mask | visual->blue_mask)) !=
                 (kept(visual->red_mask, pixels[i] >> 16 & 0xFF) |
                  kept(visual->green_mask, pixels[i] >> 8 & 0xFF) |
                  kept(visual->blue_mask, pixels[i] & 0xFF));
    CHECK(wrong == 0);
    if (image != NULL)
        XDestroyImage(image);
    XFree(children);
    XCloseDisplay(outside);
}

int main(int count, char **arguments)
{
    int bits = count > 1 ? atoi(arguments[1]) : 24;

    CHECK(tt_init(TT_API_1) == 0);
    if (bits > 8) {
        check_colours();
    } else {
        int window = tt_window("Two", TT_COLOURS_2);
        CHECK(tt_window("Full", TT_COLOURS_FULL) == TT_ERROR_COLOURS);
        CHECK(window > 0 && tt_show(window) == 0);
        settle();
    }
    tt_quit();
    return check_failures != 0;
}
