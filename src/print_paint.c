#include "print_paint.h"
#include "twotone.h"

#include <stdlib.h>

/* All places on the painting are counted in 256ths of a pixel. Nothing is further away than
 * FAR, so that the product of two distances fits into 64 bits. */
enum { PIXEL = 256, FAR = 1 << 29 };
/* Each row of pixels is looked at in so many places. */
enum { LOOKS = 4, FULL = LOOKS * PIXEL };
enum { UNITS_PER_INCH = 96, INCH = 25400, INCHES = 100 };

typedef struct {
    int64_t x, y;
} point;

/* A side of a shape. It goes down, or up if winding is -1. */
typedef struct {
    point top, bottom;
    int winding;
} side;

typedef struct {
    int64_t x;
    int winding;
} crossing;

typedef struct {
    const tti_print_painting *on;
    const tti_placed *placed;
    int64_t left, right, above, below; /* nothing is painted outside of this */

    int64_t units, length; /* so many units of the program are so long here */

    side *sides; /* of the shape that comes next */
    crossing *crossings; /* as many */
    int count, room;
    int cover[TTI_PRINT_PAINT_MOST]; /* how much of each pixel of a row is in it: 0 to FULL */
    int is_failed;

    /* The letter that is being followed. */
    point start, at;    /* where its shape began, and where the pen is */
    int64_t base_x, base_y, size;
    int line;
} painter;

static int64_t between(int64_t least, int64_t value, int64_t most)
{
    return value < least ? least : value > most ? most : value;
}

static int64_t shorten(int64_t value) { return between(-FAR, value, FAR); }

/* From thousandths of a millimetre. */
static int64_t of_paper(const painter *p, int64_t length)
{
    return tti_ratio(length, (int64_t)p->on->width * PIXEL, p->on->shown_width);
}

/* From the units of the program. */
static int64_t of_units(const painter *p, int64_t length)
{
    return shorten(tti_ratio(length, p->length, p->units));
}

static point point_of(const painter *p, int64_t x, int64_t y)
{
    return (point){shorten(p->left + of_units(p, x)), shorten(p->above + of_units(p, y))};
}

/* ---- Shapes ---- */

static int make_room(painter *p)
{
    int room = 2 * p->room + 64;
    side *sides;
    crossing *crossings;

    if (p->count < p->room)
        return 1;
    sides = realloc(p->sides, (size_t)room * sizeof *sides);
    if (sides != NULL)
        p->sides = sides;
    crossings = realloc(p->crossings, (size_t)room * sizeof *crossings);
    if (crossings != NULL)
        p->crossings = crossings;
    if (sides == NULL || crossings == NULL) {
        p->is_failed = 1;
        return 0;
    }
    p->room = room;
    return 1;
}

static void add_side(painter *p, point from, point to)
{
    if (from.y == to.y || !make_room(p))
        return;
    p->sides[p->count++] = from.y < to.y ? (side){from, to, 1} : (side){to, from, -1};
}

/* The other way round, it is a hole in another one. */
static void add_box(painter *p, point from, point to, int is_hole)
{
    add_side(p, is_hole ? (point){from.x, to.y} : from, is_hole ? from : (point){from.x, to.y});
    add_side(p, is_hole ? (point){to.x, from.y} : to, is_hole ? to : (point){to.x, from.y});
}

/* What is between two crossings, in this row. */
static void cover_between(painter *p, int64_t from, int64_t to)
{
    int first, last;

    from = between(p->left, from, p->right);
    to = between(p->left, to, p->right);
    if (from >= to)
        return;
    first = (int)(from / PIXEL);
    last = (int)(to / PIXEL);
    if (first == last) {
        p->cover[first] += (int)(to - from);
        return;
    }
    p->cover[first] += PIXEL - (int)(from % PIXEL);
    for (int i = first + 1; i < last; i++)
        p->cover[i] += PIXEL;
    if (last < p->on->width)
        p->cover[last] += (int)(to % PIXEL);
}

/* Goes along the shape at this height. What lies inside of anything belongs to it, unless a
 * hole takes it away again. */
static void look_along(painter *p, int64_t y)
{
    int count = 0;
    int winding = 0;

    for (int i = 0; i < p->count; i++) {
        const side *s = &p->sides[i];
        crossing found = {0, s->winding};
        int at = count;
        if (y < s->top.y || y >= s->bottom.y)
            continue;
        found.x = s->top.x + (s->bottom.x - s->top.x) * (y - s->top.y) / (s->bottom.y - s->top.y);
        for (; at > 0 && p->crossings[at - 1].x > found.x; at--)
            p->crossings[at] = p->crossings[at - 1];
        p->crossings[at] = found;
        count++;
    }
    for (int i = 0; i + 1 < count; i++) {
        winding += p->crossings[i].winding;
        if (winding != 0)
            cover_between(p, p->crossings[i].x, p->crossings[i + 1].x);
    }
}

static uint32_t mix(uint32_t old, int32_t colour, int cover)
{
    uint32_t mixed = 0;

    for (int shift = 0; shift <= 16; shift += 8) {
        int from = (int)(old >> shift & 0xFF);
        int to = (int)(colour >> shift & 0xFF);
        mixed |= (uint32_t)(from + (to - from) * cover / FULL) << shift;
    }
    return mixed;
}

/* The shape is complete. The next one can begin. */
static void fill(painter *p, int32_t colour)
{
    int64_t top = FAR;
    int64_t bottom = -FAR;

    for (int i = 0; i < p->count; i++) {
        top = p->sides[i].top.y < top ? p->sides[i].top.y : top;
        bottom = p->sides[i].bottom.y > bottom ? p->sides[i].bottom.y : bottom;
    }
    top = between(p->above, top, p->below);
    bottom = between(p->above, bottom, p->below);
    for (int row = (int)(top / PIXEL); row * PIXEL < bottom; row++) {
        uint32_t *pixels = p->on->pixels + (size_t)row * (size_t)p->on->width;
        for (int i = 0; i < LOOKS; i++) {
            int64_t y = row * PIXEL + (2 * i + 1) * PIXEL / (2 * LOOKS);
            if (y >= top && y < bottom)
                look_along(p, y);
        }
        for (int i = (int)(p->left / PIXEL); i < p->on->width && i * PIXEL < p->right; i++) {
            if (p->cover[i] > 0)
                pixels[i] = mix(pixels[i], colour, p->cover[i]);
            p->cover[i] = 0;
        }
    }
    p->count = 0;
}

/* ---- Text ---- */

/* The pen gives thirds of the units of the font, and y goes up. */
static point letter_point(const painter *p, long x, long y)
{
    return (point){shorten(p->base_x + tti_ratio(x, p->size, 3 * (int64_t)p->line)),
                   shorten(p->base_y - tti_ratio(y, p->size, 3 * (int64_t)p->line))};
}

static void go_to(painter *p, point to)
{
    add_side(p, p->at, to);
    p->at = to;
}

/* A shape is closed, also if the font does not do it. */
static void pen_move(void *to, long x, long y)
{
    painter *p = to;

    add_side(p, p->at, p->start);
    p->start = p->at = letter_point(p, x, y);
}

static void pen_line(void *to, long x, long y)
{
    painter *p = to;

    go_to(p, letter_point(p, x, y));
}

static int64_t distance(point a, point b) { return llabs(a.x - b.x) + llabs(a.y - b.y); }

/* As many short lines as its length needs. */
static void pen_curve(void *to, long x1, long y1, long x2, long y2, long x, long y)
{
    enum { STEPS_LEAST = 3, STEPS_MOST = 40, STEP = 2 * PIXEL };
    painter *p = to;
    point a = p->at;
    point b = letter_point(p, x1, y1);
    point c = letter_point(p, x2, y2);
    point d = letter_point(p, x, y);
    int64_t n = between(STEPS_LEAST, (distance(a, b) + distance(b, c) + distance(c, d)) / STEP,
                        STEPS_MOST);

    for (int64_t i = 1; i <= n; i++) {
        int64_t j = n - i;
        int64_t wa = j * j * j, wb = 3 * j * j * i, wc = 3 * j * i * i, wd = i * i * i;
        go_to(p, (point){(wa * a.x + wb * b.x + wc * c.x + wd * d.x) / (n * n * n),
                         (wa * a.y + wb * b.y + wc * c.y + wd * d.y) / (n * n * n)});
    }
}

static void paint_text(painter *p, const tti_drawn *drawn, tti_face *face)
{
    const int32_t *n = drawn->numbers;
    const tti_pen pen = {pen_move, pen_line, pen_curve, p};
    tti_walk walk = tti_walk_start(face, (const char *)drawn->bytes, (int)drawn->length);
    point corner = point_of(p, n[3], n[4]);

    p->size = of_units(p, n[1]);
    p->line = face->line;
    p->base_y = corner.y + tti_ratio(p->size, face->ascent, face->line);
    if (corner.y - p->size > p->below || corner.y + 2 * p->size < p->above)
        return;
    while (tti_walk_next(&walk)) {
        p->base_x = corner.x + tti_ratio(walk.at, p->size, face->line);
        if (p->base_x > p->right + p->size)
            return;
        if (walk.code == '\t' ||
            p->base_x + tti_ratio(walk.advance, p->size, face->line) < p->left - p->size)
            continue;
        p->start = p->at = (point){0, 0};
        tti_face_draw(face, walk.shape, &pen);
        add_side(p, p->at, p->start);
        fill(p, n[2]);
    }
}

/* ---- Lines and boxes ---- */

/* Never thinner than a pixel, or it would hardly be seen. */
static int64_t line_width(const painter *p, int32_t width)
{
    int64_t wide = of_units(p, width);

    return wide < PIXEL ? PIXEL : wide;
}

/* Rounded down. */
static int64_t square_root(int64_t number)
{
    int64_t root = 0;

    for (int64_t bit = (int64_t)1 << 31; bit > 0; bit /= 2)
        if ((root + bit) * (root + bit) <= number)
            root += bit;
    return root;
}

/* Round, more or less, and the same way round as the line itself. */
static void add_end(painter *p, point middle, int64_t radius)
{
    static const int around[8][2] = {{1000, 0}, {707, 707}, {0, 1000}, {-707, 707},
                                     {-1000, 0}, {-707, -707}, {0, -1000}, {707, -707}};
    point last = {middle.x + radius * around[7][0] / 1000, middle.y + radius * around[7][1] / 1000};

    for (int i = 0; i < 8; i++) {
        point next = {middle.x + radius * around[i][0] / 1000,
                      middle.y + radius * around[i][1] / 1000};
        add_side(p, last, next);
        last = next;
    }
}

static void paint_line(painter *p, const tti_drawn *drawn)
{
    const int32_t *n = drawn->numbers;
    point from = point_of(p, n[0], n[1]);
    point to = point_of(p, n[2], n[3]);
    int64_t half = line_width(p, n[4]) / 2;
    int64_t length = square_root((to.x - from.x) * (to.x - from.x) +
                                 (to.y - from.y) * (to.y - from.y));

    if (length > 0) {
        int64_t x = tti_ratio(to.y - from.y, half, length); /* across the line */
        int64_t y = tti_ratio(from.x - to.x, half, length);
        point corners[4] = {{from.x + x, from.y + y}, {to.x + x, to.y + y},
                            {to.x - x, to.y - y}, {from.x - x, from.y - y}};
        for (int i = 0; i < 4; i++)
            add_side(p, corners[i], corners[(i + 1) % 4]);
    }
    add_end(p, from, half);
    add_end(p, to, half);
    fill(p, n[5]);
}

static void paint_box(painter *p, const tti_drawn *drawn)
{
    const int32_t *n = drawn->numbers;
    point from = point_of(p, n[0], n[1]);
    point to = point_of(p, (int64_t)n[0] + n[2], (int64_t)n[1] + n[3]);
    int64_t line = n[4] < 0 ? 0 : line_width(p, n[4]);

    add_box(p, from, to, 0);
    if (n[4] >= 0 && 2 * line < to.x - from.x && 2 * line < to.y - from.y)
        add_box(p, (point){from.x + line, from.y + line}, (point){to.x - line, to.y - line}, 1);
    fill(p, n[5]);
}

/* ---- Pictures ---- */

/* The part of a picture that one pixel of ours shows. */
typedef struct {
    int first, last, step;
} part;

/* Many pixels of a large picture are one of ours. Looking at some of them is enough. */
static part part_of(int number, int count, int pixels)
{
    enum { LOOKED_AT = 8 };
    part found;

    found.first = (int)((int64_t)number * pixels / count);
    found.last = (int)(((int64_t)number + 1) * pixels / count);
    if (found.last <= found.first)
        found.last = found.first + 1;
    found.step = (found.last - found.first + LOOKED_AT - 1) / LOOKED_AT;
    return found;
}

/* Black or white, so that many of them together look grey. */
static int is_dithered_dark(int x, int y, int cover)
{
    static const int order[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

    return cover * 32 > FULL * (2 * order[y % 4][x % 4] + 1);
}

static void paint_pixel(const painter *p, const tti_drawn *drawn, int x, int y, part across,
                        part down)
{
    const int32_t *n = drawn->numbers;
    uint32_t *pixel = p->on->pixels + (size_t)y * (size_t)p->on->width + x;
    int is_bits = n[6] >= 0;
    int64_t row = is_bits ? ((int64_t)n[4] + 7) / 8 : 3 * (int64_t)n[4];
    int sums[3] = {0, 0, 0};
    int count = 0;
    int cover;

    for (int i = down.first; i < down.last; i += down.step) {
        for (int j = across.first; j < across.last; j += across.step) {
            const unsigned char *from = drawn->bytes + i * row + (is_bits ? j / 8 : 3 * j);
            for (int k = 0; k < (is_bits ? 1 : 3); k++)
                sums[k] += is_bits ? *from >> (7 - j % 8) & 1 : from[k];
            count++;
        }
    }
    if (!is_bits) {
        *pixel = (uint32_t)(sums[0] / count) << 16 | (uint32_t)(sums[1] / count) << 8 |
                 (uint32_t)(sums[2] / count);
        return;
    }
    cover = sums[0] * FULL / count;
    if (!p->on->is_colourful)
        cover = is_dithered_dark(x, y, cover) ? FULL : 0;
    *pixel = mix(*pixel, n[6], cover);
}

static int whole(int64_t length)
{
    return (int)((length + FAR * (int64_t)2) / PIXEL) - 2 * (FAR / PIXEL);
}

static void paint_picture(const painter *p, const tti_drawn *drawn)
{
    const int32_t *n = drawn->numbers;
    point from = point_of(p, n[0], n[1]);
    point to = point_of(p, (int64_t)n[0] + n[2], (int64_t)n[1] + n[3]);
    int left = whole(from.x + PIXEL / 2);
    int top = whole(from.y + PIXEL / 2);
    int width = whole(to.x + PIXEL / 2) - left;
    int height = whole(to.y + PIXEL / 2) - top;

    if (from.x >= to.x || from.y >= to.y) /* it is nothing on paper, too */
        return;
    width = width < 1 ? 1 : width;
    height = height < 1 ? 1 : height;
    for (int y = (int)between(p->above / PIXEL, top, p->on->height);
         y < top + height && y < p->on->height && y * PIXEL < p->below; y++)
        for (int x = (int)between(p->left / PIXEL, left, p->on->width);
             x < left + width && x < p->on->width && x * PIXEL < p->right; x++)
            paint_pixel(p, drawn, x, y, part_of(x - left, width, n[4]),
                        part_of(y - top, height, n[5]));
}

/* ---- */

/* The same rules as in the PDF: nothing gets distorted. */
static void set_units(painter *p, int32_t width, int32_t height)
{
    const tti_placed *placed = p->placed;
    int64_t shown_height = tti_ratio(placed->height, placed->shown_width, placed->width);

    if (width <= 0 || height <= 0) {
        p->units = (int64_t)UNITS_PER_INCH * INCHES;
        p->length = shorten(of_paper(p, tti_ratio((int64_t)INCH * INCHES, placed->shown_width,
                                                  placed->width)));
    } else if ((int64_t)placed->width * height <= (int64_t)placed->height * width) {
        p->units = width;
        p->length = shorten(of_paper(p, placed->shown_width));
    } else {
        p->units = height;
        p->length = shorten(of_paper(p, shown_height));
    }
}

static void set_place(painter *p)
{
    const tti_placed *placed = p->placed;
    int64_t shown_height = tti_ratio(placed->height, placed->shown_width, placed->width);
    int64_t width = (int64_t)p->on->width * PIXEL;
    int64_t height = (int64_t)p->on->height * PIXEL;

    p->left = between(0, of_paper(p, placed->x), width);
    p->above = between(0, of_paper(p, placed->y), height);
    p->right = between(p->left, of_paper(p, (int64_t)placed->x + placed->shown_width), width);
    p->below = between(p->above, of_paper(p, placed->y + shown_height), height);
}

int tti_print_paint(const tti_print_painting *on, const tti_drawing *drawing,
                    const tti_faces *faces, const tti_placed *placed)
{
    painter *p = calloc(1, sizeof *p);
    size_t at = 0;
    tti_drawn drawn;
    int is_failed;

    if (p == NULL)
        return TT_ERROR_MEMORY;
    p->on = on;
    p->placed = placed;
    set_place(p);
    set_units(p, 0, 0);
    while (!p->is_failed && tti_drawing_next(drawing, &at, &drawn)) {
        switch (drawn.what) {
        case TTI_DRAWN_UNITS: set_units(p, drawn.numbers[0], drawn.numbers[1]); break;
        case TTI_DRAWN_TEXT: paint_text(p, &drawn, faces->all[drawn.numbers[0]]); break;
        case TTI_DRAWN_LINE: paint_line(p, &drawn); break;
        case TTI_DRAWN_BOX: paint_box(p, &drawn); break;
        case TTI_DRAWN_PICTURE: paint_picture(p, &drawn); break;
        default: break;
        }
    }
    is_failed = p->is_failed || drawing->is_failed;
    free(p->sides);
    free(p->crossings);
    free(p);
    return is_failed ? TT_ERROR_MEMORY : 0;
}
