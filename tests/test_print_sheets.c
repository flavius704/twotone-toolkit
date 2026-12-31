/* Which page stands where on the paper. Only numbers, so no window and no printer. */
#include "check.h"
#include "print_sheets.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

/* A4 with one page a side, as the window starts. */
static tti_sheets plain(void)
{
    tti_sheets sheets;

    memset(&sheets, 0, sizeof sheets);
    tti_ranges_all(&sheets.pages);
    sheets.a_side = 1;
    sheets.percent = 100;
    sheets.paper_width = 210000;
    sheets.paper_height = 297000;
    sheets.margins[TTI_EDGE_LEFT] = 20000;
    sheets.margins[TTI_EDGE_RIGHT] = 10000;
    sheets.margins[TTI_EDGE_ABOVE] = 15000;
    sheets.margins[TTI_EDGE_BELOW] = 15000;
    return sheets;
}

/* The pages of this many, as text: "1 3 5". */
static const char *pages_of(const tti_sheets *sheets, int count)
{
    static char text[400];
    size_t used = 0;
    int page;

    text[0] = '\0';
    for (int i = 0; used < sizeof text - 12 && (page = tti_sheets_page(sheets, count, i)) != 0; i++)
        used += (size_t)snprintf(text + used, sizeof text - used, i ? " %d" : "%d", page);
    return text;
}

static void check_pages(const char *written, int which, int count, const char *expected)
{
    tti_sheets sheets = plain();
    char words[200];
    int pages = 0;

    CHECK(tti_ranges_read(&sheets.pages, written, words, sizeof words));
    sheets.which = which;
    if (strcmp(pages_of(&sheets, count), expected) != 0)
        fprintf(stderr, "\"%s\" gives %s\n", written, pages_of(&sheets, count));
    CHECK(strcmp(pages_of(&sheets, count), expected) == 0);
    while (tti_sheets_page(&sheets, count, pages) != 0)
        pages++;
    CHECK(tti_sheets_pages(&sheets, count) == pages);
}

static void check_ranges(void)
{
    check_pages("1-3, 5, 9-", TTI_PAGES_ALL, 11, "1 2 3 5 9 10 11");
    check_pages("5,1-3", TTI_PAGES_ALL, 11, "1 2 3 5");
    check_pages("2-4;3-6 , 7", TTI_PAGES_ALL, 20, "2 3 4 5 6 7");
    check_pages("-3", TTI_PAGES_ALL, 20, "1 2 3");
    check_pages(" 4 - 5 ,", TTI_PAGES_ALL, 20, "4 5");
    check_pages("8, 6, 4, 5-7", TTI_PAGES_ALL, 20, "4 5 6 7 8");
    check_pages("7-", TTI_PAGES_ALL, 5, "");
    check_pages("99999999999999999999", TTI_PAGES_ALL, 5, "");
    check_pages("1-", TTI_PAGES_ODD, 6, "1 3 5");
    check_pages("1-", TTI_PAGES_EVEN, 7, "2 4 6");
    check_pages("2-3, 6, 8-11", TTI_PAGES_ODD, 20, "3 9 11");
    check_pages("2-3, 5, 8-11", TTI_PAGES_EVEN, 20, "2 8 10");
}

static void check_wrong(const char *written, const char *expected)
{
    tti_ranges ranges;
    char words[200] = "";

    CHECK(!tti_ranges_read(&ranges, written, words, sizeof words));
    if (strcmp(words, expected) != 0)
        fprintf(stderr, "\"%s\" says: %s\n", written, words);
    CHECK(strcmp(words, expected) == 0);
}

static void check_wrong_ranges(void)
{
    char many[TTI_RANGES_MOST * 5 + 10] = "";
    char words[200];
    tti_ranges ranges;
    size_t used = 0;

    check_wrong("", "Which pages? Such as 1-3, 5, 9-");
    check_wrong(" , ", "Which pages? Such as 1-3, 5, 9-");
    check_wrong("1, x", "\"x\" is no page");
    check_wrong("-", "\"-\" is no page");
    check_wrong("1-2-3", "\"1-2-3\" is no page");
    check_wrong("3 4", "\"3 4\" is no page");
    check_wrong("0-3", "The first page is 1, not 0");
    check_wrong("9-3", "9-3 is the wrong way round: write 3-9");
    check_wrong("abcdefghijklmnopqrstuvwxyz", "\"abcdefghijklmnopqrst...\" is no page");
    for (int i = 0; i < TTI_RANGES_MOST; i++)
        used += (size_t)snprintf(many + used, sizeof many - used, "%d,", 2 * i + 1);
    CHECK(tti_ranges_read(&ranges, many, words, sizeof words) && ranges.count == TTI_RANGES_MOST);
    snprintf(many + used, sizeof many - used, "2");
    CHECK(tti_ranges_read(&ranges, many, words, sizeof words)); /* joins two */
    CHECK(ranges.count == TTI_RANGES_MOST - 1);
    snprintf(many + used, sizeof many - used, "999");
    CHECK(!tti_ranges_read(&ranges, many, words, sizeof words));
}

static void check_sides(void)
{
    tti_sheets sheets = plain();
    static const int both[] = {4, -1, 2, 3, 0, 1};

    CHECK(tti_sheets_sides(&sheets, 5) == 5 && tti_sheets_sheets(&sheets, 5) == 5);
    CHECK(tti_sheets_side_at(&sheets, 5, 0) == 0);
    sheets.is_reversed = 1;
    CHECK(tti_sheets_places(&sheets, 5) == 5);
    CHECK(tti_sheets_side_at(&sheets, 5, 0) == 4 && tti_sheets_side_at(&sheets, 5, 4) == 0);
    sheets.has_both_sides = 1;
    CHECK(tti_sheets_sheets(&sheets, 5) == 3 && tti_sheets_places(&sheets, 5) == 6);
    for (int i = 0; i < 6; i++)
        CHECK(tti_sheets_side_at(&sheets, 5, i) == both[i]);
    CHECK(tti_sheets_places(&sheets, 1) == 1 && tti_sheets_side_at(&sheets, 1, 0) == 0);
    sheets.a_side = 4;
    CHECK(tti_sheets_sides(&sheets, 9) == 3 && tti_sheets_sheets(&sheets, 9) == 2);
    CHECK(tti_sheets_sides(&sheets, 0) == 0 && tti_sheets_sheets(&sheets, 0) == 0);
}

/* The box of the line around a page, as {left, above, right, below} on the side. */
typedef struct {
    int left, above, right, below;
} frame;

static frame frame_of(const tti_sheets *sheets, int number)
{
    tti_drawing drawing = {0};
    tti_drawn box = {.what = 0};
    size_t at = 0;

    tti_sheets_add_frame(sheets, number, &drawing);
    CHECK(tti_drawing_next(&drawing, &at, &box) && box.what == TTI_DRAWN_UNITS);
    CHECK(tti_drawing_next(&drawing, &at, &box) && box.what == TTI_DRAWN_BOX);
    tti_drawing_free(&drawing);
    return (frame){box.numbers[0], box.numbers[1], box.numbers[0] + box.numbers[2],
                   box.numbers[1] + box.numbers[3]};
}

/* As large as it says, with the margins that it says. */
static void check_one(void)
{
    tti_sheets sheets = plain();
    tti_placed placed = tti_sheets_place(&sheets, 0);
    int width, height;
    frame at;

    CHECK(placed.width == 180000 && placed.height == 267000 && placed.shown_width == 180000);
    CHECK(placed.x == 20000 && placed.y == 15000);
    at = frame_of(&sheets, 0);
    CHECK(at.left == 19000 && at.above == 14000 && at.right == 201000 && at.below == 283000);
    sheets.percent = 200;
    placed = tti_sheets_place(&sheets, 0);
    CHECK(placed.width == 90000 && placed.shown_width == 180000 && placed.x == 20000);
    sheets.percent = 100;
    sheets.is_landscape = 1;
    placed = tti_sheets_place(&sheets, 0);
    CHECK(placed.width == 267000 && placed.height == 180000);
    tti_sheets_side_size(&sheets, &width, &height);
    CHECK(width == 297000 && height == 210000);
    sheets.is_landscape = 0;
    sheets.needs[TTI_EDGE_BELOW] = 17000;
    sheets.needs[TTI_EDGE_ABOVE] = 4000;
    CHECK(tti_sheets_margin_least(&sheets, TTI_EDGE_BELOW) == 17000);
    CHECK(tti_sheets_place(&sheets, 0).height == 265000);
    sheets.is_upside_down = 1;
    CHECK(tti_sheets_margin_least(&sheets, TTI_EDGE_ABOVE) == 17000);
    CHECK(tti_sheets_margin_least(&sheets, TTI_EDGE_BELOW) == 4000);
    CHECK(tti_sheets_place(&sheets, 0).y == 17000);
    sheets.is_landscape = 1;
    CHECK(tti_sheets_margin_least(&sheets, TTI_EDGE_LEFT) == 17000);
    CHECK(tti_sheets_margin_least(&sheets, TTI_EDGE_RIGHT) == 17000);
    CHECK(tti_sheets_margin_least(&sheets, TTI_EDGE_ABOVE) == 0);
}

static int shown_height(const tti_placed *placed)
{
    return (int)((int64_t)placed->shown_width * placed->height / placed->width);
}

static int is_apart(const tti_placed *a, const tti_placed *b)
{
    return a->x + a->shown_width <= b->x || b->x + b->shown_width <= a->x ||
           a->y + shown_height(a) <= b->y || b->y + shown_height(b) <= a->y;
}

/* Each around its page and at most a millimetre away, where the printer can still print, and none
 * across another one. */
static void check_frames(const tti_sheets *sheets)
{
    enum { MOST = 1000 };
    frame all[TTI_A_SIDE_MOST];
    int width, height;

    tti_sheets_side_size(sheets, &width, &height);
    for (int i = 0; i < sheets->a_side; i++) {
        tti_placed page = tti_sheets_place(sheets, i);
        const frame *f = &all[i];
        int right = page.x + page.shown_width, below = page.y + shown_height(&page);
        all[i] = frame_of(sheets, i);
        CHECK(f->left <= page.x && f->left >= page.x - MOST);
        CHECK(f->above <= page.y && f->above >= page.y - MOST);
        CHECK(f->right >= right && f->right <= right + MOST);
        CHECK(f->below >= below && f->below <= below + MOST);
        CHECK(f->left >= tti_sheets_margin_least(sheets, TTI_EDGE_LEFT));
        CHECK(f->above >= tti_sheets_margin_least(sheets, TTI_EDGE_ABOVE));
        CHECK(f->right <= width - tti_sheets_margin_least(sheets, TTI_EDGE_RIGHT));
        CHECK(f->below <= height - tti_sheets_margin_least(sheets, TTI_EDGE_BELOW));
        for (int j = 0; j < i; j++)
            CHECK(f->right <= all[j].left || all[j].right <= f->left ||
                  f->below <= all[j].above || all[j].below <= f->above);
    }
}

/* Whatever is chosen: on the paper, outside of what the printer cannot reach, and none of them
 * on another. */
static void check_any(const tti_sheets *sheets)
{
    int width, height;
    tti_placed all[TTI_A_SIDE_MOST];

    tti_sheets_side_size(sheets, &width, &height);
    for (int i = 0; i < sheets->a_side; i++) {
        const tti_placed *p = &all[i];
        all[i] = tti_sheets_place(sheets, i);
        CHECK(p->width > 0 && p->height > 0 && p->shown_width > 0);
        CHECK(p->x >= tti_sheets_margin_least(sheets, TTI_EDGE_LEFT));
        CHECK(p->y >= tti_sheets_margin_least(sheets, TTI_EDGE_ABOVE));
        CHECK(p->x + p->shown_width <= width - tti_sheets_margin_least(sheets, TTI_EDGE_RIGHT));
        CHECK(p->y + shown_height(p) <= height - tti_sheets_margin_least(sheets, TTI_EDGE_BELOW));
        for (int j = 0; j < i; j++)
            CHECK(is_apart(p, &all[j]));
    }
}

static void check_all(void)
{
    static const int counts[] = {1, 2, 4, 6, 9, 16};

    srand(1);
    for (int i = 0; i < 20000 && check_failures == 0; i++) {
        tti_sheets sheets = plain();
        sheets.a_side = counts[rand() % 6];
        sheets.order = rand() % TTI_ORDERS;
        sheets.is_landscape = rand() % 2;
        sheets.is_upside_down = rand() % 2;
        sheets.is_fitted = rand() % 2;
        sheets.percent = TTI_PERCENT_LEAST + rand() % (TTI_PERCENT_MOST - TTI_PERCENT_LEAST + 1);
        sheets.paper_width = 70000 + rand() % 400000;
        sheets.paper_height = 70000 + rand() % 400000;
        for (int edge = 0; edge < TTI_EDGES; edge++) {
            sheets.margins[edge] = rand() % 300000;
            sheets.needs[edge] = rand() % 20000;
        }
        check_any(&sheets);
        check_frames(&sheets);
    }
}

/* Is this page left of that one, or above it? */
static void check_order(int order, int a_side, int is_landscape, const char *expected)
{
    tti_sheets sheets = plain();
    tti_placed first, second;
    const char *where;

    sheets.a_side = a_side;
    sheets.order = order;
    sheets.is_landscape = is_landscape;
    first = tti_sheets_place(&sheets, 0);
    second = tti_sheets_place(&sheets, 1);
    where = first.y < second.y ? "below" : first.x < second.x ? "right" : "left";
    CHECK(strcmp(where, expected) == 0);
}

static void check_orders(void)
{
    tti_sheets sheets = plain();

    check_order(TTI_ORDER_RIGHT, 4, 0, "right");
    check_order(TTI_ORDER_DOWN, 4, 0, "below");
    check_order(TTI_ORDER_LEFT, 4, 0, "left");
    check_order(TTI_ORDER_DOWN_LEFT, 4, 0, "below");
    check_order(TTI_ORDER_RIGHT, 2, 0, "right"); /* on a sheet that lies across */
    check_order(TTI_ORDER_RIGHT, 2, 1, "below"); /* wide pages, on one that stands */
    check_order(TTI_ORDER_LEFT, 2, 0, "left");
    sheets.a_side = 2;
    CHECK(tti_sheets_is_wide(&sheets));
    sheets.is_landscape = 1;
    CHECK(!tti_sheets_is_wide(&sheets));
    sheets.a_side = 9;
    CHECK(tti_sheets_is_wide(&sheets));
}

/* The same pages, however many share a side: only one alone can be made larger. */
static void check_area(void)
{
    tti_sheets sheets = plain();
    int width, height;

    sheets.a_side = 6;
    sheets.percent = 300;
    tti_sheets_area(&sheets, &width, &height);
    CHECK(width == 180000 && height == 267000);
    sheets.a_side = 1;
    sheets.is_fitted = 1;
    tti_sheets_area(&sheets, &width, &height);
    CHECK(width == 180000 && height == 267000);
    CHECK(tti_sheets_place(&sheets, 0).shown_width > 180000);
    sheets.margins[TTI_EDGE_LEFT] = INT_MAX;
    tti_sheets_area(&sheets, &width, &height);
    CHECK(width == 210000 - 100000 - 10000);
}

int main(void)
{
    check_ranges();
    check_wrong_ranges();
    check_sides();
    check_one();
    check_orders();
    check_area();
    check_all();
    return CHECK_RESULT();
}
