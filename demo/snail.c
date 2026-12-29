#include "snail.h"

#include <string.h>

/* The scene is 440 wide and 250 high, counted in sixteenths. */
enum { ONE = 16, WIDTH = 440 * ONE, HEIGHT = 250 * ONE };

enum { SKY, LEFT_WALL, RIGHT_WALL, END, FLOOR, SHELL, SPIRAL, BODY, EYE, LINE };

/* The end of the way, far behind the snail. */
enum { FAR_LEFT = 170 * ONE, FAR_RIGHT = 270 * ONE, FAR_TOP = 89 * ONE, FAR_BOTTOM = 162 * ONE };
enum { SHELL_X = 199 * ONE, SHELL_Y = 148 * ONE, SHELL_SIZE = 53 * ONE, TURN = 9 * ONE };

static int is_within(int x, int y, int distance) /* of 0, 0 */
{
    return x * x + y * y <= distance * distance;
}

/* Is it nearer to the line between two points than this? */
static int is_near(int x, int y, const int *line, int distance)
{
    int along_x = (line[2] - line[0]) * ONE;
    int along_y = (line[3] - line[1]) * ONE;
    int length = (along_x * (along_x / ONE) + along_y * (along_y / ONE)) / ONE;
    int at;

    x -= line[0] * ONE;
    y -= line[1] * ONE;
    at = (x * (along_x / ONE) + y * (along_y / ONE)) / ONE;
    at = at < 0 ? 0 : at > length ? length : at;
    return is_within(x - at * (along_x / ONE) / (length / ONE),
                     y - at * (along_y / ONE) / (length / ONE), distance);
}

/* Half circles, first above and then below, each one larger than the last. */
static int is_spiral(int x, int y)
{
    int from = y < 0 ? 0 : TURN;

    x -= from;
    for (int size = TURN + from; size < SHELL_SIZE - TURN / 2; size += 2 * TURN)
        if (is_within(x, y, size + ONE) && !is_within(x, y, size - 2 * ONE))
            return 1;
    return 0;
}

static int is_body(int x, int y, int thinner)
{
    static const int parts[][5] = {{135, 210, 268, 210, 11}, {268, 210, 288, 192, 12},
                                   {288, 192, 292, 152, 13}, {287, 145, 271, 118, 4},
                                   {298, 145, 312, 118, 4}};

    for (int i = 0; i < 5; i++)
        if (is_near(x, y, parts[i], parts[i][4] * ONE - thinner))
            return 1;
    return 0;
}

static int behind(int x, int y)
{
    int side = x < FAR_LEFT ? x : x > FAR_RIGHT ? WIDTH - x : -1;
    int top;

    if (side < 0)
        return y < FAR_TOP ? SKY : y < FAR_BOTTOM ? END : FLOOR;
    top = side * (FAR_TOP / ONE) / (FAR_LEFT / ONE);
    if (y < top)
        return SKY;
    if (y > HEIGHT - side * ((HEIGHT - FAR_BOTTOM) / ONE) / (FAR_LEFT / ONE))
        return FLOOR;
    return y < top + 2 * ONE ? LINE : x < FAR_LEFT ? LEFT_WALL : RIGHT_WALL;
}

static int what_is_at(int x, int y)
{
    if (is_within(x - 270 * ONE, y - 114 * ONE, 5 * ONE) ||
        is_within(x - 313 * ONE, y - 114 * ONE, 5 * ONE))
        return EYE;
    if (is_within(x - 270 * ONE, y - 114 * ONE, 8 * ONE) ||
        is_within(x - 313 * ONE, y - 114 * ONE, 8 * ONE))
        return BODY;
    if (is_within(x - SHELL_X, y - SHELL_Y, SHELL_SIZE)) {
        if (!is_within(x - SHELL_X, y - SHELL_Y, SHELL_SIZE - 2 * ONE))
            return LINE;
        return is_spiral(x - SHELL_X, y - SHELL_Y) ? SPIRAL : SHELL;
    }
    if (is_body(x, y, 2 * ONE))
        return BODY;
    return is_body(x, y, 0) ? LINE : behind(x, y);
}

/* From one colour to another one. */
static uint32_t between(uint32_t from, uint32_t to, int part, int all)
{
    uint32_t result = 0;

    part = part < 0 ? 0 : part > all ? all : part;
    for (int shift = 0; shift <= 16; shift += 8) {
        int a = (int)(from >> shift & 0xFF);
        int b = (int)(to >> shift & 0xFF);
        result |= (uint32_t)(a + (b - a) * part / all) << shift;
    }
    return result;
}

static uint32_t colour_at(int x, int y)
{
    int from_light = (x - SHELL_X + y - SHELL_Y + SHELL_SIZE) / 2;

    switch (what_is_at(x, y)) {
    case SKY: return between(0x1B2A55, 0x6E5088, y, FAR_TOP);
    case LEFT_WALL: return between(0x55802F, 0x12301C, x, FAR_LEFT);
    case RIGHT_WALL: return between(0x1C4027, 0x7FA045, x - FAR_RIGHT, FAR_LEFT);
    case END: return 0x0A1610;
    case FLOOR: return between(0x4A3A28, 0xA98A5C, y - FAR_BOTTOM, HEIGHT - FAR_BOTTOM);
    case SHELL: return between(0xF2B77A, 0x8A3D1C, from_light, SHELL_SIZE);
    case SPIRAL: return 0x55220F;
    case BODY: return between(0xEEDDB4, 0xB8A06F, y - 110 * ONE, 110 * ONE);
    case EYE: return 0x1C1208;
    default: return 0x33230F;
    }
}

/* x and y in pixels: the patterns are made of whole ones. */
static int is_black_at(int what, int x, int y)
{
    switch (what) {
    case LEFT_WALL: return !(x % 4 < 2 && y % 4 < 2 && (x / 4 + y / 4) % 2 == 0);
    case RIGHT_WALL:
    case SHELL: return (x + y) % 2;
    case FLOOR: return x % 6 < 2 && y % 6 < 2;
    case END:
    case SPIRAL:
    case EYE:
    case LINE: return 1;
    default: return 0;
    }
}

/* The scene fills the picture. What is too much is cut off on both sides. */
typedef struct {
    int size, left, top;
} view;

static view view_of(int width, int height)
{
    view v;

    v.size = width * 250 > height * 440 ? WIDTH / width : HEIGHT / height;
    v.size = v.size < 1 ? 1 : v.size;
    v.left = (WIDTH - width * v.size) / 2;
    v.top = (HEIGHT - height * v.size) / 2;
    return v;
}

void snail_in_colours(uint32_t *pixels, int width, int height)
{
    view v = view_of(width, height);

    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++)
            *pixels++ = colour_at(v.left + x * v.size, v.top + y * v.size);
}

void snail_in_black(unsigned char *bits, int stride, int width, int height)
{
    view v = view_of(width, height);

    memset(bits, 0, (size_t)stride * (size_t)height);
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++)
            if (is_black_at(what_is_at(v.left + x * v.size, v.top + y * v.size), x, y))
                bits[y * stride + x / 8] |= (unsigned char)(0x80 >> x % 8);
}
