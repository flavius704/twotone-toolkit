/* The first three tabs of the print window: General, Paper and Layout. They show what the user
 * wants, and change it. What they share with the other two is here as well. */
#ifndef TTI_PRINT_TABS_H
#define TTI_PRINT_TABS_H

#include "print_wishes.h"
#include "twotone.h"

/* What the tabs show. */
typedef struct {
    tti_wishes *wishes;
    const tti_abilities *now; /* NULL: a PDF file, or the printer has not said it yet */
    const tti_sheets *sheets; /* what follows from the wishes */
    int count, current;       /* of the pages, as the program says it */
    int has_selection;        /* the program can print only what is selected */
    int are_pages_wrong;      /* what the user has written there */
} tti_print_facts;

typedef struct {
    /* Handles: */
    int what, these, which, copies, is_sorted, is_reversed;
    int paper, own_size[2], tray, type, direction, is_upside_down, margins[TTI_EDGES], needs;
    int turn, a_side, order, has_frames, size, percent;
} tti_print_tabs;

/* 0, or an error. */
int tti_print_tabs_make(tti_print_tabs *tabs, int pages);
/* After there is another printer: everything that can be chosen. Then show it. */
void tti_print_tabs_fill(const tti_print_tabs *tabs, const tti_print_facts *facts);
void tti_print_tabs_show(const tti_print_tabs *tabs, const tti_print_facts *facts);
/* 1: the user wants something else now. 0, or an error. */
int tti_print_tabs_event(const tti_print_tabs *tabs, const tt_event *event,
                         const tti_print_facts *facts);

/* Two columns for a page: a text, and what belongs to it. In a low window they scroll. */
int tti_print_grid(int page);
void tti_print_label(int grid, const char *text);
/* A grid in the right column, whose items stay as small as they are. After a row of them,
 * tti_print_space() takes the rest. */
int tti_print_narrow(int grid, int columns);
void tti_print_space(int grid);
/* A list of what the printer offers under this name. */
void tti_print_fill_choice(int list, const tti_print_facts *facts, const char *key);
void tti_print_show_choice(int list, const tti_print_facts *facts, const char *key,
                           const char *value);
/* What the printer calls it, or NULL. */
const char *tti_print_chosen(const tti_print_facts *facts, const char *key, int number);
/* 1: this is wanted now, if it is not NULL. Or an error. */
int tti_print_choose(const tti_print_facts *facts, const char *key, const char *value);
/* Reads a field that holds up to size - 1 bytes. What is more goes away there, too. */
void tti_print_read_field(int field, char *text, size_t size);
/* Leaves the cursor of the user alone if nothing changes. */
void tti_print_show_field(int field, const char *text);

#endif
