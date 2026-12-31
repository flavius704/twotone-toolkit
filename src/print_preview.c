#include "print_preview.h"
#include "item.h"
#include "print_paint.h"
#include "window.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { INK = 0x000000, PAPER = 0xFFFFFF };
enum { AROUND = 14, LINE = 2, SHADOW = 4 }; /* logical units */

static int smaller(int a, int b) { return a < b ? a : b; }
static int larger(int a, int b) { return a > b ? a : b; }

/* ---- Which side ---- */

/* The page at this place of the side, or 0. */
static int page_at(const tti_print_preview *preview, int place, int slot)
{
    const tti_sheets *sheets = &preview->sheets;
    int side = place;

    if (preview->count >= 0)
        side = tti_sheets_side_at(sheets, tti_sheets_sides(sheets, preview->count), place);
    if (side < 0 || slot >= sheets->a_side || side > INT_MAX / TTI_A_SIDE_MOST - 1)
        return 0;
    return tti_sheets_page(sheets, preview->count, side * sheets->a_side + slot);
}

/* How many sides there are, or -1 if nobody knows. */
static int places_of(const tti_print_preview *preview)
{
    return preview->count < 0 ? -1
                              : tti_sheets_places(&preview->sheets,
                                                  tti_sheets_sides(&preview->sheets,
                                                                   preview->count));
}

static void show_place(const tti_print_preview *preview)
{
    int places = places_of(preview);
    char text[60];

    if (places == 0)
        snprintf(text, sizeof text, "No page");
    else if (places > 0)
        snprintf(text, sizeof text, "Side %d of %d", preview->place + 1, places);
    else
        snprintf(text, sizeof text, "Side %d", preview->place + 1);
    tt_set_text(preview->label, text);
    tt_set_enabled(preview->back, preview->place > 0);
    tt_set_enabled(preview->forward, places < 0 ? page_at(preview, preview->place + 1, 0) != 0
                                                : preview->place + 1 < places);
}

static void start(tti_print_preview *preview)
{
    preview->slot = 0;
    preview->is_ready = 0;
    show_place(preview);
}

void tti_preview_set(tti_print_preview *preview, const tti_sheets *sheets, int count)
{
    int places;

    if (preview->count == count && memcmp(&preview->sheets, sheets, sizeof *sheets) == 0)
        return;
    preview->sheets = *sheets;
    preview->count = count;
    places = places_of(preview);
    if (places >= 0)
        preview->place = larger(0, smaller(preview->place, places - 1));
    /* The old side stays until the program has counted its pages: that is only a moment. */
    if (count != TTI_PRINT_NOT_SAID)
        start(preview);
}

/* ---- What it looks like ---- */

static int scale_of(const tti_print_preview *preview)
{
    return tti_windows[tti_items[tti_item_find(preview->picture)].window].picture.scale;
}

/* Where a page is on the paper, from here to there, in pixels of the picture. */
typedef struct {
    int left, above, right, below;
} area;

static area area_of(const tti_print_preview *preview, tti_placed page)
{
    tti_placed whole = tti_sheets_whole(&preview->sheets);
    int64_t height = (int64_t)page.shown_width * page.height / page.width;
    int64_t width = preview->width;

    return (area){(int)(page.x * width / whole.width), (int)(page.y * width / whole.width),
                  (int)((page.x + page.shown_width) * width / whole.width),
                  (int)((page.y + height) * width / whole.width)};
}

/* The dashed line around it. If the paper stands on its head, everything on it does. */
static void draw_margins(const tti_print_preview *preview, uint32_t *all, int x, int y, area at)
{
    enum { DASH = 4 };
    int scale = scale_of(preview);

    if (preview->sheets.is_upside_down)
        at = (area){preview->width - at.right, preview->height - at.below,
                    preview->width - at.left, preview->height - at.above};
    at.right = smaller(at.right, preview->width);
    at.below = smaller(at.below, preview->height);
    for (int row = at.above; row < at.below; row++)
        for (int column = at.left; column < at.right; column++) {
            int is_across = row < at.above + scale || row >= at.below - scale;
            int is_down = column < at.left + scale || column >= at.right - scale;
            if ((is_across && (column - at.left) / (DASH * scale) % 2 == 0) ||
                (is_down && (row - at.above) / (DASH * scale) % 2 == 0))
                all[(size_t)(y + row) * (size_t)preview->room_width + (size_t)(x + column)] = INK;
        }
}

static void fill(const tti_print_preview *preview, uint32_t *all, area at, uint32_t colour)
{
    for (int y = at.above; y < at.below; y++)
        for (int x = at.left; x < at.right; x++)
            all[(size_t)y * (size_t)preview->room_width + (size_t)x] = colour;
}

/* The ground, the paper with its shadow, and what is on it. */
static void draw_all(const tti_print_preview *preview, uint32_t *all)
{
    int scale = scale_of(preview);
    int width = preview->width, height = preview->height;
    int x = (preview->room_width - width - SHADOW * scale) / 2;
    int y = (preview->room_height - height - SHADOW * scale) / 2;
    size_t count = (size_t)width * (size_t)height;
    int line = LINE * scale, shadow = SHADOW * scale;

    for (int row = 0; row < preview->room_height; row++)
        for (int column = 0; column < preview->room_width; column++)
            all[(size_t)row * (size_t)preview->room_width + (size_t)column] =
                (row / scale + column / scale) % 2 == 0 ? INK : PAPER;
    fill(preview, all, (area){x - line + shadow, y - line + shadow, x + width + line + shadow,
                              y + height + line + shadow}, INK);
    fill(preview, all, (area){x - line, y - line, x + width + line, y + height + line}, INK);
    for (size_t i = 0; i < count; i++) {
        size_t from = preview->sheets.is_upside_down ? count - 1 - i : i;
        size_t to = ((size_t)y + i / (size_t)width) * (size_t)preview->room_width + (size_t)x +
                    i % (size_t)width;
        all[to] = preview->pixels[from];
    }
    for (int slot = 0; slot < preview->sheets.a_side; slot++)
        draw_margins(preview, all, x, y,
                     area_of(preview, tti_sheets_place(&preview->sheets, slot)));
}

/* For a window with two colours: 1 is the darker one. */
static void show_bits(const tti_print_preview *preview, const uint32_t *all)
{
    enum { MIDDLE = 128 * 3 };
    int stride = (preview->room_width + 7) / 8;
    unsigned char *bits = calloc((size_t)stride, (size_t)preview->room_height);

    if (bits == NULL)
        return;
    for (int y = 0; y < preview->room_height; y++)
        for (int x = 0; x < preview->room_width; x++, all++)
            if ((*all >> 16) + (*all >> 8 & 255) + (*all & 255) < MIDDLE)
                bits[(size_t)y * (size_t)stride + (size_t)x / 8] |= (unsigned char)(128 >> x % 8);
    tt_set_picture(preview->picture, TT_PICTURE_PHOTO, preview->room_width, preview->room_height,
                   stride, bits);
    free(bits);
}

/* Without memory, the old picture stays. That does no harm: it is only for looking. */
static void show(const tti_print_preview *preview)
{
    uint32_t *all = malloc((size_t)preview->room_width * (size_t)preview->room_height *
                           sizeof *all);

    if (all == NULL)
        return;
    draw_all(preview, all);
    if (preview->is_colourful)
        tt_set_picture(preview->picture, TT_PICTURE_RGB, preview->room_width,
                       preview->room_height, preview->room_width * (int)sizeof *all, all);
    else
        show_bits(preview, all);
    free(all);
}

static void clear_paper(tti_print_preview *preview)
{
    for (size_t i = 0; i < (size_t)preview->width * (size_t)preview->height; i++)
        preview->pixels[i] = PAPER;
}

/* The largest paper that has room there. 0 if there is no room, or no memory. */
static int fit_paper(tti_print_preview *preview)
{
    tti_placed whole = tti_sheets_whole(&preview->sheets);
    int scale = scale_of(preview);
    int edges = (2 * AROUND + SHADOW) * scale;
    int room_width, room_height, width, height;
    uint32_t *pixels;

    if (tt_picture_size(preview->picture, &room_width, &room_height) != 0 ||
        room_width <= edges || room_height <= edges)
        return 0;
    width = smaller(room_width - edges, TTI_PRINT_PAINT_MOST);
    height = smaller(room_height - edges, TTI_PRINT_PAINT_MOST);
    width = larger(1, smaller(width, (int)((int64_t)height * whole.width / whole.height)));
    height = larger(1, smaller(height, (int)((int64_t)width * whole.height / whole.width)));
    if (preview->pixels != NULL && room_width == preview->room_width &&
        room_height == preview->room_height && width == preview->width &&
        height == preview->height)
        return 1;
    pixels = malloc((size_t)width * (size_t)height * sizeof *pixels);
    if (pixels == NULL)
        return 0;
    free(preview->pixels);
    preview->pixels = pixels;
    preview->width = width;
    preview->height = height;
    preview->room_width = room_width;
    preview->room_height = room_height;
    start(preview);
    clear_paper(preview);
    show(preview);
    return 1;
}

int tti_preview_page(tti_print_preview *preview)
{
    int page;

    /* In a narrow window it is not there. */
    if (preview->count == TTI_PRINT_NOT_SAID ||
        tti_items[tti_item_find(preview->picture)].view.width <= 0 || !fit_paper(preview) ||
        preview->is_ready)
        return 0;
    page = page_at(preview, preview->place, preview->slot);
    if (page != 0)
        return page;
    preview->is_ready = 1;
    if (preview->slot == 0) {
        clear_paper(preview);
        show(preview);
    }
    return 0;
}

void tti_preview_take(tti_print_preview *preview, const tti_drawing *drawing,
                      const tti_faces *faces)
{
    const tti_sheets *sheets = &preview->sheets;
    tti_placed placed = tti_sheets_place(sheets, preview->slot);
    tti_placed whole = tti_sheets_whole(sheets);
    tti_print_painting on = {preview->pixels, preview->width, preview->height, whole.width,
                             preview->is_colourful};

    /* Not earlier: until the program has drawn something, the last side is better than none. */
    if (preview->slot == 0)
        clear_paper(preview);
    tti_print_paint(&on, drawing, faces, &placed);
    if (sheets->has_frames) {
        tti_drawing frame = {0};
        tti_sheets_add_frame(sheets, preview->slot, &frame);
        tti_print_paint(&on, &frame, faces, &whole);
        tti_drawing_free(&frame);
    }
    preview->slot++;
    show(preview);
}

/* ---- The items ---- */

void tti_preview_event(tti_print_preview *preview, const tt_event *event)
{
    if (event->type != TT_EVENT_PRESS ||
        (event->item != preview->back && event->item != preview->forward))
        return;
    preview->place += event->item == preview->back ? -1 : 1;
    start(preview);
}

void tti_preview_enable(tti_print_preview *preview, int is_enabled)
{
    if (is_enabled) {
        show_place(preview);
        return;
    }
    tt_set_enabled(preview->back, 0);
    tt_set_enabled(preview->forward, 0);
}

int tti_preview_make(tti_print_preview *preview, int parent)
{
    enum { WIDTH = 290, HEIGHT = 300, ARROW = 40 };
    int below;

    preview->count = TTI_PRINT_NOT_SAID;
    preview->all = tt_grid(parent, 1);
    preview->picture = tt_picture(preview->all);
    below = tt_grid(preview->all, 3);
    preview->back = tt_button(below, "<");
    preview->label = tt_label(below, "");
    preview->forward = tt_button(below, ">");
    if (preview->forward < 0)
        return preview->forward; /* if the last one is there, all are */
    tt_set_size(preview->picture, WIDTH, HEIGHT);
    tt_weight(preview->picture, 1, 1);
    tt_set_size(preview->back, ARROW, 0);
    tt_set_size(preview->forward, ARROW, 0);
    tt_weight(preview->label, 1, 0);
    tti_items[tti_item_find(preview->label)].centred = 1;
    preview->is_colourful =
        tti_windows[tti_items[tti_item_find(parent)].window].colours == TT_COLOURS_FULL;
    return tt_set_optional(preview->all, 1);
}

void tti_preview_free(tti_print_preview *preview)
{
    free(preview->pixels);
    preview->pixels = NULL;
}
