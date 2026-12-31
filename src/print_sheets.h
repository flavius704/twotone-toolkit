/* Which page of the program stands where on which side of the paper. Only numbers: nothing in
 * here knows a window, a printer or a file.
 *
 * A side is one side of a sheet. All lengths are thousandths of a millimetre, and y goes down. */
#ifndef TTI_PRINT_SHEETS_H
#define TTI_PRINT_SHEETS_H

#include "pdf.h"

#include <stddef.h>

enum { TTI_EDGE_LEFT, TTI_EDGE_RIGHT, TTI_EDGE_ABOVE, TTI_EDGE_BELOW, TTI_EDGES };
enum { TTI_PAGES_ALL, TTI_PAGES_ODD, TTI_PAGES_EVEN };
/* In which order several pages stand on a side. */
enum { TTI_ORDER_RIGHT, TTI_ORDER_DOWN, TTI_ORDER_LEFT, TTI_ORDER_DOWN_LEFT, TTI_ORDERS };
enum { TTI_A_SIDE_MOST = 16, TTI_PERCENT_LEAST = 10, TTI_PERCENT_MOST = 400 };

/* Page numbers that the user has written. They are sorted, and none comes twice. */
enum { TTI_RANGES_MOST = 100 };
typedef struct {
    int from[TTI_RANGES_MOST], to[TTI_RANGES_MOST];
    int count;
} tti_ranges;

typedef struct {
    tti_ranges pages;
    int which;          /* of these: TTI_PAGES_ALL and so on */
    int is_reversed;    /* the last sheet comes first */
    int has_both_sides;
    int a_side;         /* how many pages: 1, 2, 4, 6, 9 or 16 */
    int order;
    int has_frames;
    int is_fitted;      /* as large as the paper allows; only with one page a side */
    int percent;        /* the same */
    int is_landscape, is_upside_down;
    int margins[TTI_EDGES]; /* as the reader sees the side */
    int paper_width, paper_height;
    int needs[TTI_EDGES];   /* of the printer, as the paper lies in it */
} tti_sheets;

/* 1, 2, 4, 6, 9 or 16 pages. */
enum { TTI_A_SIDES = 6 };
extern const int tti_a_sides[TTI_A_SIDES];

/* "1-3, 5, 9-". 1, or 0 and says why it cannot be. */
int tti_ranges_read(tti_ranges *ranges, const char *text, char *words, size_t size);
void tti_ranges_all(tti_ranges *ranges);

/* How many pages the program has, as long as it has not said it, and if it does not know. */
enum { TTI_PRINT_NOT_SAID = -2, TTI_PRINT_NOT_KNOWN = -1 };

/* The number of the page that is printed as this one, from 0 on. 0: there are not so many.
 * count is how many pages the program has, or -1. */
int tti_sheets_page(const tti_sheets *sheets, int count, int number);
/* How many are printed, on how many sides and sheets. count is not -1. */
int tti_sheets_pages(const tti_sheets *sheets, int count);
int tti_sheets_sides(const tti_sheets *sheets, int count);
int tti_sheets_sheets(const tti_sheets *sheets, int count);
/* The side that comes out as this one, from 0 on, or -1: that one stays empty. sides is how many
 * there are. If the last sheet comes first, there is also an empty one behind the last side, so
 * that both sides of a sheet stay together: tti_sheets_places() counts it. */
int tti_sheets_places(const tti_sheets *sheets, int sides);
int tti_sheets_side_at(const tti_sheets *sheets, int sides, int place);

/* Is the side wider than it is high? Two and six pages stand better on a side that lies across
 * to them. */
int tti_sheets_is_wide(const tti_sheets *sheets);
void tti_sheets_side_size(const tti_sheets *sheets, int *width, int *height);
/* What the printer needs there, and the most that leaves something in the middle. */
int tti_sheets_margin_least(const tti_sheets *sheets, int edge);
int tti_sheets_margin_most(const tti_sheets *sheets, int edge);
/* The room that the program has on a page. */
void tti_sheets_area(const tti_sheets *sheets, int *width, int *height);
/* Where that is on the side, for the first, second ... page there. */
tti_placed tti_sheets_place(const tti_sheets *sheets, int number);
/* A line around that page: a little outside, where the printer can still print it. A drawing for
 * the whole side: tti_sheets_whole() is where it belongs. */
void tti_sheets_add_frame(const tti_sheets *sheets, int number, tti_drawing *drawing);
tti_placed tti_sheets_whole(const tti_sheets *sheets);

#endif
