#include "print_tabs.h"
#include "field.h"
#include "item.h"

#include <stdio.h>
#include <string.h>

static const char COLLATED[] = "separate-documents-collated-copies";
static const char UNCOLLATED[] = "separate-documents-uncollated-copies";

static int larger(int a, int b) { return a > b ? a : b; }
static int smaller(int a, int b) { return a < b ? a : b; }

/* ---- For all tabs ---- */

void tti_print_label(int grid, const char *text)
{
    enum { WIDTH = 104 }; /* the widest of all tabs, so that nothing jumps from one to another */

    tt_set_size(tt_label(grid, text), WIDTH, 0);
}

int tti_print_grid(int page) { return tt_grid(tt_scroll(page, ""), 2); }

void tti_print_space(int grid) { tt_weight(tt_label(grid, ""), 1, 0); }

int tti_print_narrow(int grid, int columns)
{
    int narrow = tt_grid(grid, columns + 1);

    tt_weight(narrow, 1, 0);
    return narrow;
}

void tti_print_fill_choice(int list, const tti_print_facts *facts, const char *key)
{
    const tti_option *option = tti_option_of(facts->now, key);

    tt_clear(list);
    for (int i = 0; option != NULL && i < option->count; i++) {
        const tti_offer *offer = &facts->now->offers[option->first + i];
        tt_add(list, offer->label);
        if (strcmp(offer->value, option->usual) == 0)
            tt_set_cell(list, i, 1, "usual");
    }
    tt_set_enabled(list, option != NULL && option->count > 0);
}

void tti_print_show_choice(int list, const tti_print_facts *facts, const char *key,
                           const char *value)
{
    const tti_option *option = tti_option_of(facts->now, key);
    int number = -1;

    for (int i = 0; option != NULL && i < option->count; i++)
        if (strcmp(facts->now->offers[option->first + i].value, value) == 0)
            number = i;
    tt_set_value(list, number);
}

const char *tti_print_chosen(const tti_print_facts *facts, const char *key, int number)
{
    const tti_option *option = tti_option_of(facts->now, key);

    if (option == NULL || number < 0 || number >= option->count)
        return NULL;
    return facts->now->offers[option->first + number].value;
}

void tti_print_read_field(int field, char *text, size_t size)
{
    if (tt_text(field, text, (int)size) >= (int)size)
        tt_set_text(field, text);
}

void tti_print_show_field(int field, const char *text)
{
    char old[1000] = "";

    tt_text(field, old, sizeof old);
    if (strcmp(old, text) != 0)
        tt_set_text(field, text);
}

int tti_print_choose(const tti_print_facts *facts, const char *key, const char *value)
{
    int error = value == NULL ? 0 : tti_wish_choose(facts->wishes, facts->now, key, value);

    return error < 0 ? error : 1;
}

/* ---- General ---- */

static void make_general(tti_print_tabs *tabs, int pages)
{
    int grid = tti_print_grid(tt_page(pages, "General"));
    int row;

    tti_print_label(grid, "Pages");
    row = tti_print_narrow(grid, 1);
    tabs->what = tt_options(row, 2);
    tabs->these = tt_field(row, "");
    tt_add(tabs->what, "All");
    tt_add(tabs->what, "Current page");
    tt_add(tabs->what, "Selected text");
    tt_add(tabs->what, "These");
    tt_set_entry_item(tabs->what, TTI_WHAT_THESE, tabs->these);
    tt_set_hint(tabs->these, "1-3, 5, 9-");
    tti_print_space(row);
    tti_print_label(grid, "Of these");
    row = tti_print_narrow(grid, 1);
    tabs->which = tt_dropdown(row);
    tt_add(tabs->which, "All pages");
    tt_add(tabs->which, "Odd pages: 1, 3, 5");
    tt_add(tabs->which, "Even pages: 2, 4, 6");
    tti_print_space(row);
    tti_print_label(grid, "Copies");
    row = tti_print_narrow(grid, 1);
    tabs->copies = tt_number(row, 0);
    tti_print_space(row);
    tti_print_label(grid, "");
    tabs->is_sorted = tt_check(grid, "Sort copies: 1 2 3, 1 2 3");
    tti_print_label(grid, "");
    tabs->is_reversed = tt_check(grid, "Last page first");
}

static void fill_general(const tti_print_tabs *tabs, const tti_print_facts *facts)
{
    const tti_option *copies = tti_option_of(facts->now, "copies");

    tt_set_range(tabs->copies, 1, copies == NULL ? 1 : larger(copies->most, 1), 1);
    tt_set_enabled(tabs->copies, copies != NULL);
    tt_set_enabled(tabs->is_sorted, tti_is_offered(facts->now, "multiple-document-handling",
                                                   COLLATED) &&
                                        tti_is_offered(facts->now, "multiple-document-handling",
                                                       UNCOLLATED));
}

static void show_general(const tti_print_tabs *tabs, const tti_print_facts *facts)
{
    const tti_wishes *wishes = facts->wishes;
    int copies;

    tt_set_entry_enabled(tabs->what, TTI_WHAT_CURRENT, facts->current > 0);
    tt_set_entry_enabled(tabs->what, TTI_WHAT_SELECTION, facts->has_selection);
    /* If there is no current page any more, all of them are printed. */
    tt_set_value(tabs->what, wishes->what == TTI_WHAT_CURRENT && facts->current <= 0
                                 ? TTI_WHAT_ALL
                                 : wishes->what);
    tti_print_show_field(tabs->these, wishes->these);
    tt_set_valid(tabs->these, !facts->are_pages_wrong);
    tt_set_value(tabs->which, wishes->which);
    if (!tti_number_read(tti_wish_or_usual(wishes, facts->now, "copies"), 0, &copies))
        copies = 1;
    tt_set_value(tabs->copies, copies);
    tt_set_value(tabs->is_sorted, strcmp(tti_wish_or_usual(wishes, facts->now,
                                                           "multiple-document-handling"),
                                         UNCOLLATED) != 0);
    /* While nobody knows which one is the last, it cannot come first. */
    tt_set_enabled(tabs->is_reversed, facts->count != TTI_PRINT_NOT_KNOWN);
    tt_set_value(tabs->is_reversed, facts->sheets->is_reversed);
}

static int general_event(const tti_print_tabs *tabs, int item, int value,
                         const tti_print_facts *facts)
{
    tti_wishes *wishes = facts->wishes;
    char number[TTI_NUMBER_SIZE];

    if (item == tabs->what) {
        wishes->what = value;
    } else if (item == tabs->these) {
        tti_print_read_field(item, wishes->these, sizeof wishes->these);
        wishes->what = TTI_WHAT_THESE; /* whoever writes there means it */
    } else if (item == tabs->which) {
        wishes->which = value;
    } else if (item == tabs->copies) {
        tti_number_write(value, 0, number);
        return tti_print_choose(facts, "copies", number);
    } else if (item == tabs->is_sorted) {
        return tti_print_choose(facts, "multiple-document-handling", value ? COLLATED : UNCOLLATED);
    } else if (item == tabs->is_reversed) {
        wishes->is_reversed = value;
    } else {
        return 0;
    }
    return 1;
}

/* ---- Paper ---- */

static int length_places(void) { return tti_has_inches() ? 2 : 1; }

static int length_number(int grid)
{
    int number = tt_number(grid, length_places());

    tt_set_number_buttons(number, 0);
    return number;
}

static void make_margins(tti_print_tabs *tabs, int grid)
{
    static const struct {
        const char *text;
        int edge;
    } all[] = {{"Top", TTI_EDGE_ABOVE}, {"Bottom", TTI_EDGE_BELOW},
               {"Left", TTI_EDGE_LEFT}, {"Right", TTI_EDGE_RIGHT}};
    int row;

    tti_print_label(grid, tti_has_inches() ? "Margins, in" : "Margins, mm");
    row = tti_print_narrow(grid, 4);
    for (int i = 0; i < TTI_EDGES; i++) {
        tt_label(row, all[i].text);
        tabs->margins[all[i].edge] = length_number(row);
        if (i % 2 == 1)
            tti_print_space(row);
    }
    tti_print_label(grid, "");
    tabs->needs = tt_label(grid, "");
}

static void make_paper(tti_print_tabs *tabs, int pages)
{
    int grid = tti_print_grid(tt_page(pages, "Paper"));
    int row;

    tti_print_label(grid, "Paper");
    tabs->paper = tt_dropdown(grid);
    tt_weight(tabs->paper, 1, 0);
    tti_print_label(grid, tti_has_inches() ? "Own size, in" : "Own size, mm");
    row = tti_print_narrow(grid, 3);
    tabs->own_size[0] = length_number(row);
    tt_label(row, "x");
    tabs->own_size[1] = length_number(row);
    tti_print_space(row);
    tti_print_label(grid, "Tray");
    tabs->tray = tt_dropdown(grid);
    tti_print_label(grid, "Type");
    tabs->type = tt_dropdown(grid);
    tti_print_label(grid, "Direction");
    tabs->direction = tt_options(grid, 2);
    tt_add(tabs->direction, "Portrait");
    tt_add(tabs->direction, "Landscape");
    tti_print_label(grid, "");
    tabs->is_upside_down = tt_check(grid, "Upside down");
    make_margins(tabs, grid);
}

/* All sizes, and at the end the one of the user's own, if that is possible. */
static void fill_paper(const tti_print_tabs *tabs, const tti_print_facts *facts)
{
    int least[2], most[2];
    int count;
    const tti_paper *all = tti_papers_of(facts->now, &count);
    int step = tti_length_step();

    tt_clear(tabs->paper);
    for (int i = 0; i < count; i++) {
        char text[200];
        tti_paper_say(&all[i], text, sizeof text);
        tt_add(tabs->paper, text);
        if (facts->now != NULL && i == facts->now->usual_paper)
            tt_set_cell(tabs->paper, i, 1, "usual");
    }
    if (tti_own_paper(facts->now, least, most)) {
        tt_add(tabs->paper, "Own size");
        tt_set_entry_line(tabs->paper, count, 1);
        for (int i = 0; i < 2; i++)
            tt_set_range(tabs->own_size[i], (least[i] + step - 1) / step, most[i] / step, 10);
    }
    tti_print_fill_choice(tabs->tray, facts, "media-source");
    tti_print_fill_choice(tabs->type, facts, "media-type");
}

/* "This printer needs at least 4,2 mm." */
static void say_needs(const tti_sheets *sheets, char *text, size_t size)
{
    char lengths[TTI_EDGES][40];
    int least[TTI_EDGES];
    int are_same = 1;

    for (int edge = 0; edge < TTI_EDGES; edge++) {
        least[edge] = tti_sheets_margin_least(sheets, edge);
        are_same = are_same && least[edge] == least[0];
        tti_length_say(least[edge], lengths[edge], sizeof lengths[edge]);
    }
    if (are_same && least[0] == 0)
        snprintf(text, size, "%s", "");
    else if (are_same)
        snprintf(text, size, "This printer needs at least %s.", lengths[0]);
    else
        snprintf(text, size, "This printer needs at least %s at the top, %s at the bottom, "
                             "%s at the left and %s at the right.",
                 lengths[TTI_EDGE_ABOVE], lengths[TTI_EDGE_BELOW], lengths[TTI_EDGE_LEFT],
                 lengths[TTI_EDGE_RIGHT]);
}

static void show_paper(const tti_print_tabs *tabs, const tti_print_facts *facts)
{
    const tti_wishes *wishes = facts->wishes;
    const tti_sheets *sheets = facts->sheets;
    int number = tti_wishes_paper_number(wishes, facts->now);
    int step = tti_length_step();
    char text[300];

    tt_set_value(tabs->paper, number < 0 ? tt_count(tabs->paper) - 1 : number);
    for (int i = 0; i < 2; i++) {
        int length = i == 0 ? sheets->paper_width : sheets->paper_height;
        tt_set_enabled(tabs->own_size[i], number < 0);
        tt_set_value(tabs->own_size[i], (length + step / 2) / step);
    }
    tti_print_show_choice(tabs->tray, facts, "media-source",
                          tti_wish_or_usual(wishes, facts->now, "media-source"));
    tti_print_show_choice(tabs->type, facts, "media-type",
                          tti_wish_or_usual(wishes, facts->now, "media-type"));
    tt_set_value(tabs->direction, wishes->is_landscape);
    tt_set_value(tabs->is_upside_down, wishes->is_upside_down);
    for (int edge = 0; edge < TTI_EDGES; edge++) {
        int least = (tti_sheets_margin_least(sheets, edge) + step - 1) / step;
        int most = larger(tti_sheets_margin_most(sheets, edge) / step, least);
        tt_set_range(tabs->margins[edge], least, most, 10);
        tt_set_value(tabs->margins[edge],
                     smaller(larger((wishes->margins[edge] + step / 2) / step, least), most));
    }
    say_needs(sheets, text, sizeof text);
    tt_set_text(tabs->needs, text);
}

/* The last entry begins with the size that there was before, as far as that is possible. */
static void choose_own_size(const tti_print_facts *facts)
{
    int least[2], most[2];

    tti_own_paper(facts->now, least, most);
    facts->wishes->own_width = smaller(larger(facts->sheets->paper_width, least[0]), most[0]);
    facts->wishes->own_height = smaller(larger(facts->sheets->paper_height, least[1]), most[1]);
}

static int choose_paper(int number, const tti_print_facts *facts)
{
    int count;
    const tti_paper *all = tti_papers_of(facts->now, &count);
    int error;

    if (number >= count) {
        choose_own_size(facts);
        return 1;
    }
    facts->wishes->own_width = facts->wishes->own_height = 0;
    /* The usual one is no wish, as with tti_wish_choose(): who only tried another paper has
     * changed nothing. */
    error = tti_wish_set(facts->wishes, "media",
                         facts->now != NULL && number == facts->now->usual_paper
                             ? NULL : all[number].name);
    return error < 0 ? error : 1;
}

static int paper_event(const tti_print_tabs *tabs, int item, int value,
                       const tti_print_facts *facts)
{
    tti_wishes *wishes = facts->wishes;

    if (item == tabs->paper)
        return choose_paper(value, facts);
    if (item == tabs->tray)
        return tti_print_choose(facts, "media-source",
                                tti_print_chosen(facts, "media-source", value));
    if (item == tabs->type)
        return tti_print_choose(facts, "media-type", tti_print_chosen(facts, "media-type", value));
    for (int edge = 0; edge < TTI_EDGES; edge++)
        if (item == tabs->margins[edge]) {
            wishes->margins[edge] = value * tti_length_step();
            return 1;
        }
    if (item == tabs->own_size[0])
        wishes->own_width = value * tti_length_step();
    else if (item == tabs->own_size[1])
        wishes->own_height = value * tti_length_step();
    else if (item == tabs->direction)
        wishes->is_landscape = value;
    else if (item == tabs->is_upside_down)
        wishes->is_upside_down = value;
    else
        return 0;
    return 1;
}

/* ---- Layout ---- */

static void make_layout(tti_print_tabs *tabs, int pages)
{
    int grid = tti_print_grid(tt_page(pages, "Layout"));
    int row;

    tti_print_label(grid, "Both sides");
    tabs->turn = tt_options(grid, 1);
    tt_add(tabs->turn, "No, one side only");
    tt_add(tabs->turn, "Yes, turn like a book");
    tt_add(tabs->turn, "Yes, turn like a calendar");
    tti_print_label(grid, "Pages a sheet");
    tabs->a_side = tt_options(grid, TTI_A_SIDES);
    for (int i = 0; i < TTI_A_SIDES; i++) {
        char number[TTI_NUMBER_SIZE];
        tti_number_write(tti_a_sides[i], 0, number);
        tt_add(tabs->a_side, number);
    }
    tti_print_label(grid, "Order");
    tabs->order = tt_dropdown(grid);
    tt_weight(tabs->order, 1, 0);
    tt_add(tabs->order, "Left to right, then down");
    tt_add(tabs->order, "Down, then left to right");
    tt_add(tabs->order, "Right to left, then down");
    tt_add(tabs->order, "Down, then right to left");
    tti_print_label(grid, "");
    tabs->has_frames = tt_check(grid, "Frame around each page");
    tti_print_label(grid, "Size");
    row = tti_print_narrow(grid, 1);
    tabs->size = tt_options(row, 2);
    tabs->percent = tt_number(row, 0);
    tt_add(tabs->size, "As it is");
    tt_add(tabs->size, "Fit the paper");
    tt_add(tabs->size, "Other");
    tt_set_entry_item(tabs->size, TTI_SIZE_OTHER, tabs->percent);
    tt_set_number_buttons(tabs->percent, 0);
    tt_set_unit(tabs->percent, "%");
    tt_set_range(tabs->percent, TTI_PERCENT_LEAST, TTI_PERCENT_MOST, 5);
    tti_print_space(row);
}

static void show_layout(const tti_print_tabs *tabs, const tti_print_facts *facts)
{
    const tti_wishes *wishes = facts->wishes;

    int can_be_book = tti_wishes_can_turn(wishes, facts->now, TTI_TURN_BOOK);
    int can_be_calendar = tti_wishes_can_turn(wishes, facts->now, TTI_TURN_CALENDAR);

    tt_set_enabled(tabs->turn, can_be_book || can_be_calendar);
    tt_set_entry_enabled(tabs->turn, TTI_TURN_BOOK - TTI_TURN_NONE, can_be_book);
    tt_set_entry_enabled(tabs->turn, TTI_TURN_CALENDAR - TTI_TURN_NONE, can_be_calendar);
    tt_set_value(tabs->turn, tti_wishes_turn(wishes, facts->now) - TTI_TURN_NONE);
    for (int i = 0; i < TTI_A_SIDES; i++)
        if (tti_a_sides[i] == wishes->a_side)
            tt_set_value(tabs->a_side, i);
    tt_set_enabled(tabs->order, wishes->a_side > 1);
    tt_set_value(tabs->order, wishes->order);
    tt_set_value(tabs->has_frames, wishes->has_frames);
    /* Several pages on a side are always as large as they fit there. */
    tt_set_enabled(tabs->size, wishes->a_side == 1);
    tt_set_enabled(tabs->percent, wishes->a_side == 1);
    tt_set_value(tabs->size, wishes->size);
    tt_set_value(tabs->percent, wishes->percent);
}

/* Here too the usual one is no wish. */
static void choose_turn(int turn, const tti_print_facts *facts)
{
    facts->wishes->turn = TTI_TURN_USUAL;
    if (tti_wishes_turn(facts->wishes, facts->now) != turn)
        facts->wishes->turn = turn;
}

static int layout_event(const tti_print_tabs *tabs, int item, int value,
                        const tti_print_facts *facts)
{
    tti_wishes *wishes = facts->wishes;

    if (item == tabs->turn) {
        choose_turn(TTI_TURN_NONE + value, facts);
    } else if (item == tabs->a_side) {
        wishes->a_side = tti_a_sides[value];
    } else if (item == tabs->order) {
        wishes->order = value;
    } else if (item == tabs->has_frames) {
        wishes->has_frames = value;
    } else if (item == tabs->size) {
        wishes->size = value;
    } else if (item == tabs->percent) {
        wishes->percent = value;
        wishes->size = TTI_SIZE_OTHER;
    } else {
        return 0;
    }
    return 1;
}

/* ---- All three ---- */

int tti_print_tabs_make(tti_print_tabs *tabs, int pages)
{
    make_general(tabs, pages);
    make_paper(tabs, pages);
    make_layout(tabs, pages);
    return tabs->percent < 0 ? tabs->percent : 0; /* if the last one is there, all are */
}

void tti_print_tabs_fill(const tti_print_tabs *tabs, const tti_print_facts *facts)
{
    fill_general(tabs, facts);
    fill_paper(tabs, facts);
}

void tti_print_tabs_show(const tti_print_tabs *tabs, const tti_print_facts *facts)
{
    show_general(tabs, facts);
    show_paper(tabs, facts);
    show_layout(tabs, facts);
}

int tti_print_tabs_event(const tti_print_tabs *tabs, const tt_event *event,
                         const tti_print_facts *facts)
{
    int value = 0; /* a field has none */
    int result;

    if (event->type != TT_EVENT_CHANGE)
        return 0;
    tt_value(event->item, &value);
    if (value < 0)
        return 0;
    result = general_event(tabs, event->item, value, facts);
    if (result == 0)
        result = paper_event(tabs, event->item, value, facts);
    if (result == 0)
        result = layout_event(tabs, event->item, value, facts);
    return result;
}
