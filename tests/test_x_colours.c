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

/* Which numbers of the display are in the newest window? At most this many. */
static int numbers_in(Display *outside, unsigned long *numbers, int most)
{
    Window root;
    Window parent;
    Window *children;
    unsigned count;
    XWindowAttributes about;
    XImage *image;
    int found = 0;

    XSync(outside, False);
    XQueryTree(outside, DefaultRootWindow(outside), &root, &parent, &children, &count);
    CHECK(count > 0 && XGetWindowAttributes(outside, children[count - 1], &about));
    image = XGetImage(outside, children[count - 1], 0, 0, (unsigned)about.width,
                      (unsigned)about.height, AllPlanes, ZPixmap);
    CHECK(image != NULL);
    for (int i = 0; image != NULL && i < about.width * about.height; i++) {
        unsigned long number = XGetPixel(image, i % about.width, i / about.width);
        int at = 0;
        while (at < found && numbers[at] != number)
            at++;
        if (at == found && found < most)
            numbers[found++] = number;
    }
    if (image != NULL)
        XDestroyImage(image);
    XFree(children);
    return found;
}

/* Is it this colour, as near as the display can show it? */
static int is_like(Display *outside, unsigned long number, uint32_t colour)
{
    XColor there = {0};
    int near = 0x1000;

    there.pixel = number;
    XQueryColor(outside, DefaultColormap(outside, DefaultScreen(outside)), &there);
    return abs(there.red - (int)(colour >> 16 & 0xFF) * 0x101) < near &&
           abs(there.green - (int)(colour >> 8 & 0xFF) * 0x101) < near &&
           abs(there.blue - (int)(colour & 0xFF) * 0x101) < near;
}

/* What the user has chosen, and a red button where the display has enough colours. */
static void check_scheme(int bits)
{
    static const uint32_t red = 0xC00000;
    static const uint32_t blue = 0x000060;
    Display *outside = XOpenDisplay(NULL);
    unsigned long numbers[9];
    int window;
    int count;
    int seen[4] = {0};

    setenv("TT_COLOURS", "green on black", 1);
    CHECK(tt_init(TT_API_1) == 0);
    window = tt_window("Scheme", bits > 8 ? TT_COLOURS_FULL : TT_COLOURS_2);
    tt_button(window, "Green");
    CHECK(tt_set_colours(tt_button(window, "Red"), (int)red, (int)blue) ==
          (bits > 8 ? 0 : TT_ERROR_COLOURS));
    CHECK(tt_show(window) == 0);
    settle();
    count = numbers_in(outside, numbers, 9);
    CHECK(count == (bits > 8 ? 4 : 2));
    for (int i = 0; i < count; i++) {
        seen[0] += is_like(outside, numbers[i], 0x33FF33);
        seen[1] += is_like(outside, numbers[i], 0x000000);
        seen[2] += is_like(outside, numbers[i], red);
        seen[3] += is_like(outside, numbers[i], blue);
    }
    CHECK(seen[0] >= 1 && seen[1] >= 1);
    CHECK(bits <= 8 || (seen[2] == 1 && seen[3] == 1));
    tt_quit();
    XCloseDisplay(outside);
}

/* With 16 bits these two are the same, and all is black on white. Then a photograph must
 * not be turned round for a light ink. */
static void check_no_difference(void)
{
    static const unsigned char dark[] = {0xFF};
    int window;
    int picture;

    setenv("TT_COLOURS", "#070307 on black", 1);
    CHECK(tt_init(TT_API_1) == 0);
    window = tt_window("Photograph", TT_COLOURS_2);
    picture = tt_picture(window);
    CHECK(tt_set_picture(picture, TT_PICTURE_PHOTO, 8, 1, 1, dark) == 0);
    CHECK(tti_items[tti_item_find(picture)].image->bits[0] == 0xFF);
    tt_quit();
}

int main(int count, char **arguments)
{
    int bits = count > 1 ? atoi(arguments[1]) : 24;

    check_scheme(bits);
    if (bits == 16)
        check_no_difference();
    unsetenv("TT_COLOURS");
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
