#include "print_sheets.h"
#include "item.h"
#include "printers.h"

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

const int tti_a_sides[TTI_A_SIDES] = {1, 2, 4, 6, 9, 16};

enum { BETWEEN = 5000 };     /* pages that share a side */
enum { AREA_LEAST = 10000 }; /* always left between the margins */

static int larger(int a, int b) { return a > b ? a : b; }
static int smaller(int a, int b) { return a < b ? a : b; }

/* ---- Which pages ---- */

void tti_ranges_all(tti_ranges *ranges)
{
    ranges->count = 1;
    ranges->from[0] = 1;
    ranges->to[0] = INT_MAX;
}

static const char *skip_spaces(const char *text) { return text + strspn(text, " \t"); }

/* A number, or 0 if there is none or if it is 0. *text is behind it. */
static int read_number(const char **text)
{
    int number = 0;

    for (; **text >= '0' && **text <= '9'; ++*text)
        if (number <= (INT_MAX - 9) / 10)
            number = 10 * number + (**text - '0');
        else
            number = INT_MAX;
    return number;
}

/* Keeps them sorted, and joins those that touch each other. 0 if there are too many. */
static int add_range(tti_ranges *ranges, int from, int to)
{
    int first = 0;
    int last;

    while (first < ranges->count && ranges->to[first] < from - 1)
        first++;
    for (last = first; last < ranges->count && ranges->from[last] - 1 <= to; last++) {
        from = smaller(from, ranges->from[last]);
        to = larger(to, ranges->to[last]);
    }
    if (first == last && ranges->count == TTI_RANGES_MOST)
        return 0;
    memmove(&ranges->from[first + 1], &ranges->from[last],
            (size_t)(ranges->count - last) * sizeof *ranges->from);
    memmove(&ranges->to[first + 1], &ranges->to[last],
            (size_t)(ranges->count - last) * sizeof *ranges->to);
    ranges->from[first] = from;
    ranges->to[first] = to;
    ranges->count += 1 - (last - first);
    return 1;
}

/* One part between two commas. */
static int read_range(tti_ranges *ranges, const char *text, int length, char *words, size_t size)
{
    enum { SHOWN = 20 };
    const char *at = text;
    const char *end = text + length;
    int has_first = *at >= '0' && *at <= '9';
    int has_last = 1;
    int from = has_first ? read_number(&at) : 1;
    int to = from;

    at = skip_spaces(at);
    if (at < end && *at == '-') {
        at = skip_spaces(at + 1);
        has_last = at < end && *at >= '0' && *at <= '9';
        to = has_last ? read_number(&at) : INT_MAX;
        at = skip_spaces(at);
    } else {
        has_last = has_first;
    }
    /* Behind the end there can only be spaces that at has skipped. */
    if (at < end || (!has_first && !has_last)) {
        snprintf(words, size, "\"%.*s%s\" is no page", smaller(length, SHOWN), text,
                 length > SHOWN ? "..." : "");
        tti_text_repair(words); /* it can be cut off in the middle of a letter */
        return 0;
    }
    if (from == 0 || to == 0) {
        snprintf(words, size, "The first page is 1, not 0");
        return 0;
    }
    if (to < from) {
        snprintf(words, size, "%d-%d is the wrong way round: write %d-%d", from, to, to, from);
        return 0;
    }
    if (add_range(ranges, from, to))
        return 1;
    snprintf(words, size, "These are too many parts");
    return 0;
}

int tti_ranges_read(tti_ranges *ranges, const char *text, char *words, size_t size)
{
    ranges->count = 0;
    while (*(text = skip_spaces(text)) != '\0') {
        int length = (int)strcspn(text, ",;");
        const char *next = text + length;
        while (length > 0 && (text[length - 1] == ' ' || text[length - 1] == '\t'))
            length--;
        if (length > 0 && !read_range(ranges, text, length, words, size))
            return 0;
        text = next + (*next != '\0');
    }
    if (ranges->count == 0)
        snprintf(words, size, "Which pages? Such as 1-3, 5, 9-");
    return ranges->count > 0;
}

/* How many of these pages are up to this one. */
static int pages_up_to(int which, int page)
{
    return which == TTI_PAGES_ALL ? page : which == TTI_PAGES_EVEN ? page / 2 : page / 2 + page % 2;
}

static int pages_between(int which, int from, int to)
{
    return to < from ? 0 : pages_up_to(which, to) - pages_up_to(which, from - 1);
}

int tti_sheets_page(const tti_sheets *sheets, int count, int number)
{
    const tti_ranges *ranges = &sheets->pages;
    int which = sheets->which;

    for (int i = 0; i < ranges->count; i++) {
        int from = ranges->from[i];
        int to = count < 0 ? ranges->to[i] : smaller(ranges->to[i], count);
        int here = pages_between(which, from, to);
        if (number < here) {
            if (which == TTI_PAGES_ALL)
                return from + number;
            from += from % 2 != (which == TTI_PAGES_ODD);
            return from + 2 * number;
        }
        number -= here;
    }
    return 0;
}

int tti_sheets_pages(const tti_sheets *sheets, int count)
{
    const tti_ranges *ranges = &sheets->pages;
    int pages = 0;

    for (int i = 0; i < ranges->count; i++)
        pages += pages_between(sheets->which, ranges->from[i], smaller(ranges->to[i], count));
    return pages;
}

static int divide_up(int a, int b) { return a / b + (a % b != 0); }

int tti_sheets_sides(const tti_sheets *sheets, int count)
{
    return divide_up(tti_sheets_pages(sheets, count), sheets->a_side);
}

int tti_sheets_sheets(const tti_sheets *sheets, int count)
{
    return divide_up(tti_sheets_sides(sheets, count), sheets->has_both_sides ? 2 : 1);
}

int tti_sheets_places(const tti_sheets *sheets, int sides)
{
    return sheets->is_reversed && sheets->has_both_sides && sides > 1 && sides < INT_MAX
               ? sides + sides % 2
               : sides;
}

int tti_sheets_side_at(const tti_sheets *sheets, int sides, int place)
{
    int places = tti_sheets_places(sheets, sides);
    int side = place;

    if (sheets->is_reversed && sheets->has_both_sides && sides > 1)
        side = places - 2 - place / 2 * 2 + place % 2; /* the front stays the front */
    else if (sheets->is_reversed)
        side = places - 1 - place;
    return side < sides ? side : -1;
}

/* ---- Where they stand ---- */

/* How many beside each other and how many below each other, on a side that is not turned. */
static void grid_of(const tti_sheets *sheets, int *columns, int *rows)
{
    int down = 1;
    int across;

    while ((down + 1) * (down + 1) <= sheets->a_side)
        down++;
    across = sheets->a_side / down;
    /* 2 and 6: the longer row goes along the longer edge. */
    *columns = tti_sheets_is_wide(sheets) ? across : down;
    *rows = tti_sheets_is_wide(sheets) ? down : across;
}

int tti_sheets_is_wide(const tti_sheets *sheets)
{
    int is_turned = sheets->a_side == 2 || sheets->a_side == 6;

    return (sheets->is_landscape != 0) != is_turned;
}

static void turn(int is_turned, int width, int height, int *turned_width, int *turned_height)
{
    *turned_width = is_turned ? height : width;
    *turned_height = is_turned ? width : height;
}

void tti_sheets_side_size(const tti_sheets *sheets, int *width, int *height)
{
    turn(tti_sheets_is_wide(sheets), sheets->paper_width, sheets->paper_height, width, height);
}

static int is_beside(int edge) { return edge == TTI_EDGE_LEFT || edge == TTI_EDGE_RIGHT; }

/* A side that lies across can come out turned to the left or to the right: that is up to the
 * printer. So the larger one of both counts. */
int tti_sheets_margin_least(const tti_sheets *sheets, int edge)
{
    const int *needs = sheets->needs;

    if (tti_sheets_is_wide(sheets))
        return is_beside(edge) ? larger(needs[TTI_EDGE_ABOVE], needs[TTI_EDGE_BELOW])
                               : larger(needs[TTI_EDGE_LEFT], needs[TTI_EDGE_RIGHT]);
    return needs[sheets->is_upside_down ? edge ^ 1 : edge]; /* the one opposite */
}

int tti_sheets_margin_most(const tti_sheets *sheets, int edge)
{
    int width, height;

    tti_sheets_side_size(sheets, &width, &height);
    return larger(tti_sheets_margin_least(sheets, edge),
                  ((is_beside(edge) ? width : height) - AREA_LEAST) / 2);
}

typedef struct {
    int x, y, width, height;
} place;

/* A side without what is at its edges. */
static place inside(const tti_sheets *sheets, int with_margins)
{
    int edges[TTI_EDGES];
    int width, height;

    tti_sheets_side_size(sheets, &width, &height);
    for (int i = 0; i < TTI_EDGES; i++) {
        edges[i] = tti_sheets_margin_least(sheets, i);
        if (with_margins)
            edges[i] = smaller(larger(edges[i], sheets->margins[i]),
                               tti_sheets_margin_most(sheets, i));
    }
    return (place){edges[TTI_EDGE_LEFT], edges[TTI_EDGE_ABOVE],
                   larger(TTI_ROOM_LEAST, width - edges[TTI_EDGE_LEFT] - edges[TTI_EDGE_RIGHT]),
                   larger(TTI_ROOM_LEAST, height - edges[TTI_EDGE_ABOVE] - edges[TTI_EDGE_BELOW])};
}

/* A page has the room that it would have alone, however many share a side: so a text has the
 * same pages then. In per cent, everything gets larger and there is less room for it. */
void tti_sheets_area(const tti_sheets *sheets, int *width, int *height)
{
    tti_sheets alone = *sheets;
    place room;

    alone.a_side = 1;
    room = inside(&alone, 1);
    *width = room.width;
    *height = room.height;
    if (sheets->a_side == 1 && !sheets->is_fitted) {
        /* A little too wide and not quite as high: so it never ends below the margin. */
        *width = divide_up(room.width * 100, sheets->percent);
        *height = larger(1, room.height * 100 / sheets->percent);
    }
}

/* On very small paper, the pages come closer to each other. */
static int gap_in(int length) { return smaller(BETWEEN, length / 20); }

/* The largest size in there, in the middle. */
static tti_placed fit(int width, int height, place room)
{
    /* Always rounded down, or it would not fit. */
    int shown_width = smaller(room.width, (int)((int64_t)room.height * width / height));
    int shown_height = (int)((int64_t)shown_width * height / width);

    return (tti_placed){width, height, room.x + (room.width - shown_width) / 2,
                        room.y + (room.height - shown_height) / 2, larger(1, shown_width)};
}

tti_placed tti_sheets_place(const tti_sheets *sheets, int number)
{
    int width, height, columns, rows, column, row, across, down;
    int is_down = sheets->order == TTI_ORDER_DOWN || sheets->order == TTI_ORDER_DOWN_LEFT;
    place room;

    tti_sheets_area(sheets, &width, &height);
    if (sheets->a_side == 1 && sheets->is_fitted)
        return fit(width, height, inside(sheets, 0));
    room = inside(sheets, 1);
    if (sheets->a_side == 1)
        return (tti_placed){width, height, room.x, room.y, room.width};
    grid_of(sheets, &columns, &rows);
    column = is_down ? number / rows : number % columns;
    row = is_down ? number % rows : number / columns;
    if (sheets->order == TTI_ORDER_LEFT || sheets->order == TTI_ORDER_DOWN_LEFT)
        column = columns - 1 - column;
    across = gap_in(room.width);
    down = gap_in(room.height);
    room.width = (room.width - (columns - 1) * across) / columns;
    room.height = (room.height - (rows - 1) * down) / rows;
    room.x += column * (room.width + across);
    room.y += row * (room.height + down);
    return fit(width, height, room);
}

tti_placed tti_sheets_whole(const tti_sheets *sheets)
{
    int width, height;

    tti_sheets_side_size(sheets, &width, &height);
    return (tti_placed){width, height, 0, 0, width};
}

void tti_sheets_add_frame(const tti_sheets *sheets, int number, tti_drawing *drawing)
{
    enum { LINE = 150, AROUND = 1000 };
    tti_placed page = tti_sheets_place(sheets, number);
    tti_placed whole = tti_sheets_whole(sheets);
    place room = inside(sheets, 0);
    place used = inside(sheets, 1);
    int height = (int)((int64_t)page.shown_width * page.height / page.width);
    /* Two pages beside each other each get their line, also where they stand close. */
    int around = sheets->a_side == 1 ? AROUND
                                     : smaller(AROUND, smaller(gap_in(used.width),
                                                               gap_in(used.height)) / 3);
    int left = larger(page.x - around, room.x);
    int above = larger(page.y - around, room.y);
    int right = smaller(page.x + page.shown_width + around, room.x + room.width);
    int below = smaller(page.y + height + around, room.y + room.height);

    tti_drawing_add(drawing, &(tti_drawn){.what = TTI_DRAWN_UNITS,
                                          .numbers = {whole.width, whole.height}});
    tti_drawing_add(drawing, &(tti_drawn){.what = TTI_DRAWN_BOX,
                                          .numbers = {left, above, right - left, below - above,
                                                      LINE, 0}});
}
