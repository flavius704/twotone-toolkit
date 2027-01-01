#include "layout.h"
#include "field.h"
#include "input.h"
#include "look.h"
#include "tabs.h"
#include "rows.h"
#include "paint.h"
#include "twotone.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Three times SIZE_MOST still fits in a picture. The contents of a scrolled area
 * can be higher than any window. */
enum { SIZE_MOST = 10000, ROOM_MOST = TTI_FAR };

/* Everything is worked out across first and then down, by the same functions:
 * only when a label has its width, it is known how many lines it needs. */
enum { ACROSS, DOWN };

/* The least width of a label with more than one word. */
static int is_opening; /* the first size of a window, not its least */
static int label_width;
static int out_of_memory;
static int is_narrow; /* optional items are left out, and texts beside a symbol */

static int greater(int a, int b) { return a > b ? a : b; }
static int lesser(int a, int b) { return a < b ? a : b; }
static int limited(int64_t size) { return size > ROOM_MOST ? ROOM_MOST : (int)size; }

static int text_width(const tti_font *font, const char *text)
{
    return limited(tti_text_width(font, text));
}

/* What stands behind an option has its place from there. */
static int has_no_cell(const tti_item *item)
{
    return tti_item_is_menu(item->kind) || item->stands_behind != 0;
}

/* An optional item may have no place now, and one that the program hides has none. */
static int is_absent(const tti_item *item)
{
    return has_no_cell(item) || item->hidden || (item->optional && is_narrow);
}

/* Fills the grid row by row, in the order the items were made. A window or a panel is a
 * grid with one column. An item that reaches over several rows leaves no room below
 * itself. */
static void fill_grid(int grid)
{
    int columns = tti_items[grid].columns;
    int free_from[TTI_COLUMNS_MOST] = {0}; /* the first free row of each column */
    int column = 0;
    int row = 0;

    tti_items[grid].rows = tti_items[grid].own_sizes = 0;
    for (int i = tti_items[grid].first; i >= 0; i = tti_items[i].next) {
        tti_item *item = &tti_items[i];
        int width = item->span_columns < columns ? item->span_columns : columns;
        int fits = 0;
        if (has_no_cell(item))
            continue;
        /* An item that is absent keeps its cell, or all others would move up. */
        tti_items[grid].own_sizes |= item->weighted | item->optional;
        while (!fits) {
            if (column + width > columns) {
                column = 0;
                row++;
            }
            fits = 1;
            for (int c = column; c < column + width; c++)
                if (free_from[c] > row)
                    fits = 0;
            if (!fits)
                column++;
        }
        item->column = column;
        item->row = row;
        for (int c = column; c < column + width; c++)
            free_from[c] = row + item->span_rows;
        tti_items[grid].rows = greater(tti_items[grid].rows, row + item->span_rows);
        column += width;
    }
}

/* ---- Rows and columns ---- */

typedef struct {
    int need, weight;
    int used;  /* something is in it, and only in it */
    int start; /* from the corner of the grid */
} track;

/* In a grid, all cells have the same size, until tt_weight() was used for one of
 * its items. Everything else is one column, and its rows are as high as they
 * have to be. */
static int is_even(int index)
{
    return tti_items[index].kind == TTI_GRID && !tti_items[index].own_sizes;
}

/* Does this item want what is left over of the height, if nobody decided? */
static int stretches(int index)
{
    switch (tti_items[index].kind) {
    case TTI_PANEL:
    case TTI_SCROLL:
    case TTI_AREA:
    case TTI_LOG:
    case TTI_LIST:
    case TTI_TABLE:
    case TTI_PICTURE:
    case TTI_PAGES: return 1;
    case TTI_GRID:
        for (int i = tti_items[index].first; i >= 0; i = tti_items[i].next)
            if (tti_items[i].weighted && tti_items[i].weight_rows > 0 &&
                !has_no_cell(&tti_items[i]) && !tti_items[i].hidden)
                return 1;
        return is_even(index);
    default: return 0;
    }
}

static int count_of(int grid, int axis)
{
    return axis == ACROSS ? tti_items[grid].columns : tti_items[grid].rows;
}

static int first_of(const tti_item *item, int axis)
{
    return axis == ACROSS ? item->column : item->row;
}

/* How many tracks an item covers. */
static int span_of(int grid, const tti_item *item, int axis)
{
    int columns = tti_items[grid].columns;

    if (axis == DOWN)
        return item->span_rows;
    return item->span_columns < columns ? item->span_columns : columns;
}

static int need_of(const tti_item *item, int axis)
{
    return axis == ACROSS ? item->need_width : item->need_height;
}

static int weight_of(int grid, int index, int axis)
{
    if (tti_items[grid].own_sizes)
        return axis == ACROSS ? tti_items[index].weight_columns : tti_items[index].weight_rows;
    return axis == DOWN && stretches(index);
}

/* The widest item decides for all. The gaps between the cells it covers belong
 * to the item. */
static void need_even(int grid, int axis, track *tracks)
{
    int need = 0;

    for (int i = tti_items[grid].first; i >= 0; i = tti_items[i].next) {
        int span = span_of(grid, &tti_items[i], axis);
        if (has_no_cell(&tti_items[i]))
            continue;
        need = greater(need, (need_of(&tti_items[i], axis) - TTI_GAP * (span - 1) + span - 1) /
                                 span);
    }
    for (int t = 0; t < count_of(grid, axis); t++)
        tracks[t].need = need;
}

/* Every track is as large as its own items demand. What an item needs beyond the
 * tracks it covers goes to the last one of them that has a weight. */
static void need_own(int grid, int axis, track *tracks)
{
    for (int i = tti_items[grid].first; i >= 0; i = tti_items[i].next) {
        const tti_item *item = &tti_items[i];
        int last = first_of(item, axis) + span_of(grid, item, axis) - 1;
        if (is_absent(item))
            continue;
        tracks[last].used |= last == first_of(item, axis);
        tracks[last].weight = greater(tracks[last].weight, weight_of(grid, i, axis));
        if (last == first_of(item, axis))
            tracks[last].need = greater(tracks[last].need, need_of(item, axis));
    }
    /* Where only absent items are, there is not even a gap. */
    for (int i = tti_items[grid].first; i >= 0; i = tti_items[i].next) {
        const tti_item *item = &tti_items[i];
        int first = first_of(item, axis);
        if (has_no_cell(item) || !is_absent(item))
            continue;
        for (int t = first; t < first + span_of(grid, item, axis); t++)
            if (!tracks[t].used)
                tracks[t].need = -TTI_GAP;
    }
    for (int i = tti_items[grid].first; i >= 0; i = tti_items[i].next) {
        const tti_item *item = &tti_items[i];
        int first = first_of(item, axis);
        int last = first + span_of(grid, item, axis) - 1;
        int missing = need_of(item, axis) - TTI_GAP * (last - first);
        int taker = last;
        if (is_absent(item))
            continue;
        for (int t = first; t <= last; t++)
            missing -= tracks[t].need;
        while (taker > first && tracks[taker].weight == 0)
            taker--;
        if (tracks[taker].weight == 0)
            taker = last;
        if (last > first && missing > 0)
            tracks[taker].need += missing;
    }
}

/* What each column or row needs, or NULL. The caller frees it. */
static track *tracks_of(int grid, int axis)
{
    track *tracks = calloc((size_t)count_of(grid, axis) + 1, sizeof *tracks);

    if (tracks == NULL) {
        out_of_memory = 1;
        return NULL;
    }
    if (is_even(grid))
        need_even(grid, axis, tracks);
    else
        need_own(grid, axis, tracks);
    return tracks;
}

/* ---- What everything needs ---- */

/* What a frame, a title and so on take at both ends. */
static int only_item(int index);
static int is_bare(const tti_item *item);
static int is_filled(const tti_item *window);
static int screen_picture(const tti_item *window);

static int holds_bare(const tti_item *item)
{
    int only = only_item((int)(item - tti_items));

    return only >= 0 && is_bare(&tti_items[only]);
}

/* Pages with tabs for documents that are all that a window holds. */
static int fills_window(const tti_item *item)
{
    return item->kind == TTI_PAGES && is_filled(&tti_items[item->parent]);
}

static void edges_of(const tti_item *item, int axis, int *before, int *after)
{
    int is_framed = item->kind == TTI_PANEL || item->kind == TTI_SCROLL;

    *before = *after = 0;
    if (is_framed) {
        *before = TTI_BORDER + TTI_MARGIN;
        *after = TTI_MARGIN + TTI_BORDER + TTI_WINDOW_SHADOW;
    }
    if (item->kind == TTI_SCROLL && is_bare(item))
        *before = *after = TTI_MARGIN;
    if ((item->kind == TTI_PANEL && holds_bare(item)) || item->kind == TTI_PAGES) {
        *before = TTI_BORDER;
        *after = TTI_BORDER + TTI_WINDOW_SHADOW;
    }
    if (fills_window(item)) { /* only the line below the tabs is left */
        *before = axis == DOWN && tti_tabs_height((int)(item - tti_items)) > 0 ? TTI_BORDER : 0;
        *after = 0;
    }
    if (item->kind == TTI_PAGE && !holds_bare(item))
        *before = *after = TTI_MARGIN; /* each page has its own */
    if (is_framed && axis == DOWN && item->text[0] != '\0')
        *before += TTI_TITLE_HEIGHT + TTI_BORDER;
    if (item->kind == TTI_PAGES && axis == DOWN)
        *before += tti_tabs_height((int)(item - tti_items));
    if (item->kind == TTI_SCROLL && axis == ACROSS && item->has_bar)
        *after += TTI_SCROLL_WIDTH;
    if (item->kind == TTI_WINDOW)
        *before = *after = is_filled(item) || screen_picture(item) >= 0 ? 0 : TTI_MARGIN;
}

static void measure(int index, int axis);

static int need_inside(int index, int axis)
{
    int64_t sum = 0;
    int count;
    track *tracks;

    if (axis == ACROSS)
        fill_grid(index);
    for (int i = tti_items[index].first; i >= 0; i = tti_items[i].next)
        measure(i, axis);
    count = count_of(index, axis);
    if (tti_items[index].rows == 0 || (tracks = tracks_of(index, axis)) == NULL)
        return 0;
    for (int t = 0; t < count; t++)
        sum += tracks[t].need + (t > 0 ? TTI_GAP : 0);
    free(tracks);
    return sum < 0 ? 0 : limited(sum); /* if all of it is absent, not even the gaps count */
}

/* All pages get the room of the largest one, so that nothing moves when another
 * one is opened. */
static int need_pages(int pages, int axis)
{
    int need = 0;

    for (int i = tti_items[pages].first; i >= 0; i = tti_items[i].next) {
        measure(i, axis);
        need = greater(need, need_of(&tti_items[i], axis));
    }
    if (axis == DOWN)
        return need;
    /* Tabs for documents begin at the edge, others are moved in a little. */
    return greater(need, tti_tabs_need(pages) +
                             (tti_items[pages].tabs != 0 ? -TTI_MARGIN : TTI_MARGIN));
}

/* ---- Options ---- */

/* The space between two columns of options is twice the usual one: the text of one
 * must not seem to belong to the circle of the next. */
enum { OPTION_GAP = 2 * TTI_GAP };

/* The option with an item behind it, or -1. Its entry can have been removed. */
static int option_with_item(const tti_item *item)
{
    return item->beside == 0 ? -1 : lesser(item->beside_entry, item->entries->count - 1);
}

static const tti_item *item_beside(const tti_item *item)
{
    return &tti_items[tti_item_find(item->beside)];
}

/* Only the circle and the text. */
static int option_alone(const tti_item *item, int number)
{
    return limited(TTI_CHECK_BOX + TTI_CHECK_GAP +
                   text_width(&tti_font_normal, tti_entries_text(item->entries, number, 0)));
}

static int option_with_all(const tti_item *item, int number)
{
    int width = option_alone(item, number);

    return number != option_with_item(item)
               ? width
               : limited((int64_t)width + TTI_GAP + item_beside(item)->need_width);
}

/* If all stand in one row, each is as wide as it is. Otherwise they are in columns, which are
 * all as wide as the widest option. */
static int is_one_row(const tti_item *item) { return item->entries->count <= item->columns; }

static int column_width(const tti_item *item)
{
    int width = TTI_CHECK_BOX + TTI_CHECK_GAP + item->entries->headings[0].widest;
    int number = option_with_item(item);

    /* At the end of a row, there is nobody whom the item behind the option could disturb. */
    if (number >= 0 && number % item->columns < item->columns - 1 &&
        number < item->entries->count - 1)
        width = greater(width, option_with_all(item, number));
    return width;
}

/* How far it is from the first one in its row, if none is wider than this. */
static int64_t option_start(const tti_item *item, int number, int most)
{
    int64_t start = 0;

    if (!is_one_row(item))
        return number % item->columns *
               ((int64_t)lesser(column_width(item), most) + OPTION_GAP);
    for (int i = 0; i < number; i++)
        start += (int64_t)lesser(option_with_all(item, i), most) + OPTION_GAP;
    return start;
}

/* The width of all, if there is enough room. */
static int need_options_across(const tti_item *item)
{
    int count = item->entries->count;
    int number = option_with_item(item);
    int64_t need;

    if (is_one_row(item))
        return limited(option_start(item, count, ROOM_MOST) - OPTION_GAP);
    need = item->columns * ((int64_t)column_width(item) + OPTION_GAP) - OPTION_GAP;
    if (number >= 0) {
        int64_t end = option_start(item, number, ROOM_MOST) + option_with_all(item, number);
        need = need < end ? end : need;
    }
    return limited(need);
}

/* How much higher the row with the item is. */
static int option_extra(const tti_item *item)
{
    return item->beside == 0 ? 0 : greater(item_beside(item)->need_height - TTI_CHECK_HEIGHT, 0);
}

static int need_options(const tti_item *item, int axis)
{
    int64_t rows = ((int64_t)item->entries->count + item->columns - 1) / item->columns;

    if (rows == 0)
        return item->beside == 0 ? 0 : need_of(item_beside(item), axis);
    if (axis == ACROSS)
        return need_options_across(item);
    return limited(rows * (TTI_CHECK_HEIGHT + TTI_GAP) - TTI_GAP + option_extra(item));
}

tti_rect tti_layout_option(const tti_item *item, int number)
{
    int count = item->entries->count;
    int columns = count < item->columns ? count : item->columns;
    int width = is_one_row(item) || number == option_with_item(item) ? option_alone(item, number)
                                                                     : column_width(item);
    int most = ROOM_MOST;
    int64_t row = number / item->columns;
    int64_t y = item->rect.y + row * (TTI_CHECK_HEIGHT + TTI_GAP);

    if (item->rect.width < item->need_width) /* less than there should be: the same for all */
        most = greater((item->rect.width + OPTION_GAP) / columns - OPTION_GAP, 0);
    if (item->beside != 0 && row >= option_with_item(item) / item->columns)
        y += row == option_with_item(item) / item->columns ? option_extra(item) / 2
                                                           : option_extra(item);
    return tti_rect_sane((tti_rect){limited(item->rect.x + option_start(item, number, most)),
                                    limited(y), lesser(width, most), TTI_CHECK_HEIGHT});
}

static int button_width(const tti_item *item)
{
    int text = text_width(item->font, item->text);

    if (item->symbol == TT_SYMBOL_NONE)
        return greater(TTI_BUTTON_WIDTH_LEAST, limited(text + 2 * TTI_BUTTON_PADDING));
    if (is_narrow || item->symbol_place == TT_SYMBOL_ALONE || item->text[0] == '\0')
        return TTI_BUTTON_HEIGHT; /* a square, unless the text has a very large font */
    return limited(tti_symbol_width(item->symbol) + TTI_SYMBOL_GAP + text + 2 * TTI_BUTTON_PADDING);
}

static int need_leaf(const tti_item *item, int axis)
{
    switch (item->kind) {
    case TTI_BUTTON:
        if (axis == DOWN)
            return greater(TTI_BUTTON_HEIGHT,
                           item->font->height + 2 * TTI_BUTTON_PADDING_ABOVE);
        return button_width(item);
    case TTI_DISPLAY:
        return axis == DOWN ? TTI_DISPLAY_HEIGHT
                            : TTI_DISPLAY_LETTERS * tti_font_large.width +
                                  2 * TTI_DISPLAY_PADDING;
    case TTI_LINE: return TTI_BORDER;
    case TTI_CHECK:
        return axis == DOWN ? TTI_CHECK_HEIGHT
                            : limited(TTI_CHECK_BOX + TTI_CHECK_GAP +
                                      text_width(&tti_font_normal, item->text));
    case TTI_OPTIONS: return need_options(item, axis);
    case TTI_DROPDOWN:
        if (axis == DOWN)
            return TTI_FIELD_HEIGHT;
        return greater(TTI_DROPDOWN_WIDTH_LEAST,
                       limited(item->entries->headings[0].widest + TTI_FIELD_END +
                               2 * TTI_FIELD_PADDING +
                               2 * TTI_BORDER));
    case TTI_SLIDER: return axis == DOWN ? TTI_FIELD_HEIGHT : TTI_SLIDER_WIDTH;
    case TTI_PROGRESS: return axis == DOWN ? TTI_PROGRESS_HEIGHT : TTI_SLIDER_WIDTH;
    case TTI_FIELD: return axis == DOWN ? TTI_FIELD_HEIGHT : TTI_FIELD_WIDTH;
    case TTI_NUMBER:
        return axis == DOWN ? TTI_FIELD_HEIGHT
                            : TTI_NUMBER_WIDTH + (item->is_plain ? 0 : 2 * (TTI_SMALL_BUTTON +
                                                                            TTI_SMALL_GAP));
    case TTI_AREA:
        return axis == DOWN ? TTI_AREA_LINES_LEAST * TTI_AREA_LINE + 2 * TTI_AREA_ABOVE +
                                  (item->has_bar_below ? TTI_SCROLL_WIDTH : 0) +
                                  2 * TTI_BORDER
                            : TTI_FIELD_WIDTH + TTI_SCROLL_WIDTH;
    case TTI_LOG:
        if (axis == DOWN)
            return (is_opening ? TTI_LOG_LINES : TTI_AREA_LINES_LEAST) * TTI_LOG_LINE +
                   2 * TTI_AREA_ABOVE + 2 * tti_layout_frame(item);
        return (is_opening ? TTI_LOG_WIDTH : TTI_FIELD_WIDTH) + TTI_SCROLL_WIDTH;
    case TTI_LIST:
    case TTI_TABLE: return tti_rows_need(item, axis == DOWN, is_opening);
    case TTI_PICTURE:
        return (axis == DOWN ? TTI_PICTURE_HEIGHT : TTI_PICTURE_WIDTH) +
               2 * tti_layout_frame(item);
    case TTI_LABEL:
        if (axis == DOWN)
            return limited(tti_label_height(item->font, item->text, item->rect.width,
                                            item->centred));
        return tti_label_width(item->font, item->text,
                               item->centred ? TTI_LABEL_WIDTH_MOST : label_width);
    case TTI_SIGN: return TTI_BUTTON_HEIGHT;
    default: return 0;
    }
}

/* How much of what is in a scrolled area has to be seen, if there is so much. A program can be
 * content with less, but not with so little that nobody can use it. */
static int least_seen(const tti_item *item, int edges)
{
    int wish = item->wish_height - edges;

    if (item->wish_height == 0 || wish > TTI_SCROLL_LEAST)
        return TTI_SCROLL_LEAST;
    return greater(wish, TTI_SCROLL_LEAST / 2);
}

/* How far an item on a picture stays away from the edges of it. */
static int margin_over(int axis)
{
    return axis == ACROSS ? TTI_GAP : TTI_OVER_ABOVE + TTI_GAP;
}

/* What lies on a picture has to fit on it, or the user could not reach all of it. */
static int need_picture(const tti_item *picture, int axis)
{
    int need = need_leaf(picture, axis);

    if (picture->first < 0)
        return need;
    measure(picture->first, axis);
    if (tti_items[picture->first].hidden)
        return need;
    return greater(need, limited((int64_t)need_of(&tti_items[picture->first], axis) +
                                 TTI_GAP + margin_over(axis) + 2 * tti_layout_frame(picture)));
}

/* Items lie in each other, but only TTI_DEPTH_MOST deep. */
static void measure(int index, int axis)
{
    tti_item *item = &tti_items[index];
    int before;
    int after;
    int need;

    if (item->kind == TTI_SCROLL && axis == ACROSS)
        item->has_bar = 1; /* until it is known that all fits */
    if (item->kind == TTI_OPTIONS && item->beside != 0)
        measure(tti_item_find(item->beside), axis);
    if (item->kind == TTI_PAGES)
        need = need_pages(index, axis);
    else if (tti_item_holds_items(item->kind))
        need = need_inside(index, axis);
    else if (item->kind == TTI_PICTURE)
        need = need_picture(item, axis);
    else
        need = need_leaf(item, axis);
    edges_of(item, axis, &before, &after);
    if (item->kind == TTI_SCROLL && axis == DOWN) {
        item->content = need;
        need = lesser(need, least_seen(item, before + after));
    }
    need = limited((int64_t)need + before + after);
    if (axis == ACROSS && (item->kind == TTI_PANEL || item->kind == TTI_SCROLL) &&
        item->text[0] != '\0')
        need = greater(need, limited((int64_t)tti_title_width(item->text) + 2 * TTI_BORDER +
                                     TTI_WINDOW_SHADOW));
    if (item->kind != TTI_WINDOW)
        need = greater(need, axis == ACROSS ? item->wish_width : item->wish_height);
    if (axis == ACROSS)
        item->need_width = need;
    else
        item->need_height = need;
}

/* ---- Where everything goes ---- */

/* The start of each track, and one more for the end. */
static void start_tracks(int grid, int axis, track *tracks, int length)
{
    int count = count_of(grid, axis);
    int even = is_even(grid);
    int64_t rest = length + TTI_GAP;
    int64_t weights = 0;
    int64_t at = 0;

    for (int t = 0; t < count; t++) {
        rest -= tracks[t].need + TTI_GAP;
        weights += tracks[t].weight;
    }
    for (int t = 0; t <= count; t++) {
        /* A pixel that is left over goes to one of the cells, so that both
         * edges of the grid stay straight. */
        tracks[t].start =
            even ? (int)((int64_t)t * (length + TTI_GAP) / count) : limited(at);
        if (t == count)
            break;
        at += tracks[t].need + TTI_GAP;
        if (tracks[t].weight > 0) {
            /* Less than nothing is left if the server made the window smaller
             * than it should be. */
            int64_t share = rest * tracks[t].weight / weights;
            if (share < -tracks[t].need)
                share = -tracks[t].need;
            at += share;
            rest -= share;
            weights -= tracks[t].weight;
        }
    }
}

static void put(int index, int axis, int start, int length);

/* The item behind an option, with what is left of the room for it. */
static void put_beside(const tti_item *options, int axis)
{
    int number = option_with_item(options);
    int item = tti_item_find(options->beside);
    int need = need_of(&tti_items[item], axis);
    tti_rect rect = options->rect;

    if (number >= 0) {
        tti_rect option = tti_layout_option(options, number);
        rect.x = option.x + option.width + TTI_GAP;
        rect.y = option.y + (option.height - need) / 2;
    }
    if (axis == ACROSS)
        put(item, axis, rect.x,
            lesser(need, options->rect.x + options->rect.width - rect.x));
    else
        put(item, axis, rect.y, need);
}

static int has_one_height(int kind)
{
    return kind == TTI_CHECK || kind == TTI_OPTIONS || kind == TTI_DROPDOWN ||
           kind == TTI_SLIDER || kind == TTI_PROGRESS || kind == TTI_FIELD ||
           kind == TTI_NUMBER || kind == TTI_SIGN;
}

static void put_inside(int index, int axis, int start, int length)
{
    track *tracks;
    int even = is_even(index);
    int sole = tti_items[index].kind != TTI_GRID && axis == ACROSS;

    if (tti_items[index].rows == 0 || (tracks = tracks_of(index, axis)) == NULL)
        return;
    if (sole)
        tracks[0].weight = 1; /* the only column has all of the width */
    start_tracks(index, axis, tracks, length);
    for (int i = tti_items[index].first; i >= 0; i = tti_items[i].next) {
        const tti_item *item = &tti_items[i];
        int first = first_of(item, axis);
        int end = first + span_of(index, item, axis);
        int from = tracks[first].start;
        int size = tracks[end].start - from - TTI_GAP;
        int need = need_of(item, axis);
        if (has_no_cell(item))
            continue;
        /* Beside something higher, a button keeps its height. Others always do. */
        if (axis == DOWN && size > need &&
            (has_one_height(item->kind) || (!even && tracks[end - 1].weight == 0 &&
                                            !tti_item_holds_items(item->kind)))) {
            from += (size - need) / 2;
            size = need;
        }
        put(i, axis, limited((int64_t)start + from), size);
    }
    free(tracks);
}

/* If all of the content fits without a bar, there is none. */
static void put_scroll(int index, int start, int length)
{
    tti_item *item = &tti_items[index];
    int hidden;

    if (item->has_bar && item->content <= length) {
        int before;
        int after;
        item->has_bar = 0;
        edges_of(item, ACROSS, &before, &after);
        put_inside(index, ACROSS, item->rect.x + before, item->rect.width - before - after);
        for (int i = item->first; i >= 0; i = tti_items[i].next)
            measure(i, DOWN);
        item->content = length;
    }
    item->seen = length;
    hidden = item->has_bar ? item->content - length : 0;
    if (item->offset > hidden)
        item->offset = hidden;
    put_inside(index, DOWN, start - item->offset, greater(item->content, length));
}

/* What lies on a picture is no larger than it needs: the picture is what counts. */
static void put_over(const tti_item *picture, int axis)
{
    tti_rect body = tti_layout_body(picture);
    int start = axis == ACROSS ? body.x : body.y;
    int length = axis == ACROSS ? body.width : body.height;
    int room = length - TTI_GAP - margin_over(axis);
    int size = greater(lesser(need_of(&tti_items[picture->first], axis), room), 0);

    if (axis == ACROSS)
        put(picture->first, axis, start + (length - size) / 2, size);
    else
        put(picture->first, axis, start + length - margin_over(axis) - size, size);
}

tti_rect tti_layout_over(const tti_item *picture)
{
    if (picture->first < 0 || tti_items[picture->first].hidden)
        return (tti_rect){0, 0, 0, 0};
    return tti_rect_common(tti_rect_grown(tti_items[picture->first].rect, TTI_GAP),
                           tti_layout_body(picture));
}

static void put(int index, int axis, int start, int length)
{
    tti_item *item = &tti_items[index];
    int before;
    int after;

    length = greater(length, 0);
    if (axis == ACROSS) {
        item->rect.x = start;
        item->rect.width = length;
    } else {
        item->rect.y = start;
        item->rect.height = length;
    }
    item->rect = tti_rect_sane(item->rect);
    edges_of(item, axis, &before, &after);
    start += before;
    length = greater(length - before - after, 0);
    if (item->kind == TTI_PAGES) {
        for (int i = item->first; i >= 0; i = tti_items[i].next)
            put(i, axis, start, length);
        if (axis == ACROSS)
            tti_tabs_fit(index);
    }
    else if (item->kind == TTI_SCROLL && axis == DOWN)
        put_scroll(index, start, length);
    else if (tti_item_holds_items(item->kind))
        put_inside(index, axis, start, length);
    else if (item->kind == TTI_PICTURE && item->first >= 0)
        put_over(item, axis);
    else if (item->kind == TTI_OPTIONS && item->beside != 0)
        put_beside(item, axis);
    else if (item->field != NULL && axis == DOWN)
        tti_field_fit(index);
    else if (tti_rows_are(index) && axis == DOWN)
        tti_rows_fit(index);
}

/* What stands behind an option goes away together with it. */
static int is_hidden(const tti_item *item)
{
    if (item->hidden)
        return 1;
    if (item->stands_behind != 0)
        item = &tti_items[tti_item_find(item->stands_behind)];
    return is_absent(item);
}

/* The part of the window where an item can be seen. */
static void show(int index, tti_rect view)
{
    tti_item *item = &tti_items[index];
    int number = 0;

    item->view = view;
    if (item->kind == TTI_PANEL || item->kind == TTI_SCROLL || item->kind == TTI_PAGES)
        view = tti_rect_common(view, tti_layout_inside(item));
    if (item->kind == TTI_PICTURE)
        view = tti_rect_common(view, tti_layout_body(item));
    for (int i = item->first; i >= 0; i = tti_items[i].next) {
        int hidden = (item->kind == TTI_PAGES && number++ != item->value) ||
                     is_hidden(&tti_items[i]);
        show(i, hidden ? (tti_rect){0, 0, 0, 0} : view);
    }
}

tti_rect tti_layout_inside(const tti_item *item)
{
    tti_rect rect = item->rect;
    int above = TTI_BORDER;

    if (item->kind == TTI_SCROLL && is_bare(item)) {
        rect.width -= item->has_bar ? TTI_SCROLL_WIDTH : 0;
        return tti_rect_sane(rect);
    }
    if (fills_window(item)) {
        above = tti_tabs_height((int)(item - tti_items));
        above += above > 0 ? TTI_BORDER : 0;
        return tti_rect_sane((tti_rect){rect.x, rect.y + above, rect.width, rect.height - above});
    }
    if (item->kind == TTI_PAGES)
        above += tti_tabs_height((int)(item - tti_items));
    else if (item->text[0] != '\0')
        above += TTI_TITLE_HEIGHT + TTI_BORDER;
    rect.x += TTI_BORDER;
    rect.y += above;
    rect.width -= 2 * TTI_BORDER + TTI_WINDOW_SHADOW;
    rect.height -= above + TTI_BORDER + TTI_WINDOW_SHADOW;
    if (item->kind == TTI_SCROLL && item->has_bar)
        rect.width -= TTI_SCROLL_WIDTH;
    return tti_rect_sane(rect);
}

tti_rect tti_layout_scroll_bar(const tti_item *item)
{
    tti_rect rect = item->kind == TTI_DROPDOWN ? tti_layout_popup(item)
                    : item->kind == TTI_SCROLL ? tti_layout_inside(item)
                                               : tti_layout_body(item);

    rect.x += rect.width;
    rect.width = item->has_bar ? TTI_SCROLL_WIDTH : 0;
    rect.height += item->has_bar_below ? TTI_SCROLL_WIDTH : 0;
    return rect;
}

tti_rect tti_layout_bar_below(const tti_item *item)
{
    tti_rect rect = tti_layout_body(item);

    rect.y += rect.height;
    rect.height = item->has_bar_below ? TTI_SCROLL_WIDTH : 0;
    return rect;
}

/* The item that is all there is to be seen in another one, or -1. */
static int only_item(int index)
{
    int only = -1;

    for (int i = tti_items[index].first; i >= 0; i = tti_items[i].next) {
        if (has_no_cell(&tti_items[i]) || tti_items[i].hidden)
            continue;
        if (only >= 0)
            return -1;
        only = i;
    }
    return only;
}

/* A table, a log or a picture that is all that a panel holds. It fills the panel, and has
 * no frame of its own. On a page of document tabs, a text area and a list, too. A scrolled
 * area without a title does the same on every page. */
static int is_bare(const tti_item *item)
{
    const tti_item *around = &tti_items[item->parent];
    int is_document = around->kind == TTI_PAGE && tti_items[around->parent].tabs != 0;

    if (tti_layout_fills_screen(item))
        return 1;
    if (only_item(item->parent) != (int)(item - tti_items))
        return 0;
    if (item->kind == TTI_SCROLL)
        return around->kind == TTI_PAGE && item->text[0] == '\0';
    if (around->kind != TTI_PANEL && !is_document)
        return 0;
    return item->kind == TTI_TABLE || item->kind == TTI_LOG || item->kind == TTI_PICTURE ||
           (is_document && (item->kind == TTI_AREA || item->kind == TTI_LIST));
}

/* The picture that is all there is to be seen in a window in fullscreen, or -1. */
static int screen_picture(const tti_item *window)
{
    int only = (int)(window - tti_items);

    if (!tti_windows[window->window].is_fullscreen || tti_layout_has_menus(only) ||
        tti_windows[window->window].has_bottom_line)
        return -1;
    while (only >= 0 && (tti_items[only].kind == TTI_WINDOW || tti_items[only].kind == TTI_GRID))
        only = only_item(only);
    return only >= 0 && tti_items[only].kind == TTI_PICTURE ? only : -1;
}

int tti_layout_fills_screen(const tti_item *item)
{
    return item->kind == TTI_PICTURE &&
           screen_picture(&tti_items[tti_windows[item->window].item]) == (int)(item - tti_items);
}

static int is_filled(const tti_item *window)
{
    int only = window->kind == TTI_WINDOW ? only_item((int)(window - tti_items)) : -1;

    return only >= 0 && tti_items[only].kind == TTI_PAGES && tti_items[only].tabs != 0;
}

int tti_layout_fills_window(const tti_item *pages) { return fills_window(pages); }

int tti_layout_frame(const tti_item *item) { return is_bare(item) ? 0 : TTI_BORDER; }

tti_rect tti_layout_body(const tti_item *item)
{
    tti_rect rect = tti_rect_grown(item->rect, -tti_layout_frame(item));

    if (item->has_bar)
        rect.width -= TTI_SCROLL_WIDTH;
    if (item->has_bar_below)
        rect.height -= TTI_SCROLL_WIDTH;
    return tti_rect_sane(rect);
}

tti_rect tti_layout_popup(const tti_item *list)
{
    int bar = list->has_bar ? TTI_SCROLL_WIDTH : 0;

    return tti_rect_sane((tti_rect){TTI_BORDER, TTI_BORDER,
                                    list->open_width - 2 * TTI_BORDER - bar, list->seen});
}

tti_rect tti_layout_row(const tti_item *list, int number)
{
    tti_rect rect = tti_layout_popup(list);

    rect.y += number * TTI_ROW_HEIGHT - list->offset;
    rect.height = TTI_ROW_HEIGHT;
    return rect;
}

int tti_layout_has_menus(int window_item)
{
    for (int i = tti_items[window_item].first; i >= 0; i = tti_items[i].next)
        if (tti_items[i].kind == TTI_MENU_TITLE)
            return 1;
    return 0;
}

static int title_width(int menu)
{
    return text_width(&tti_font_bold, tti_items[menu].text) + 2 * TTI_MENU_PADDING;
}

/* The least size at which all is seen, except what lies in scrolled areas. */
static void need_window(int window_item, int *width, int *height)
{
    int64_t bar = 2 * TTI_MENU_BAR_START;
    int is_empty = tti_items[window_item].rows == 0;

    for (int i = tti_items[window_item].first; i >= 0; i = tti_items[i].next)
        if (tti_items[i].kind == TTI_MENU_TITLE)
            bar += title_width(i);
    *width = is_empty ? TTI_EMPTY_WIDTH : tti_items[window_item].need_width;
    *height = is_empty ? TTI_EMPTY_HEIGHT : tti_items[window_item].need_height;
    if (tti_layout_has_menus(window_item)) {
        *width = greater(*width, limited(bar));
        *height += TTI_MENU_BAR_HEIGHT + TTI_BORDER;
    }
    if (tti_windows[tti_items[window_item].window].has_bottom_line)
        *height += TTI_HELP_HEIGHT + TTI_BORDER;
    *width = *width > SIZE_MOST ? SIZE_MOST : *width;
    *height = *height > SIZE_MOST ? SIZE_MOST : *height;
}

/* Finds out if the optional items, and the texts beside symbols, are there in so much room.
 * The width has been measured already, and is measured again if that changes something. */
static void make_room(int window_item, int width)
{
    is_narrow = 0;
    if (!tti_windows[tti_items[window_item].window].can_be_narrow)
        return;
    measure(window_item, ACROSS);
    if (tti_items[window_item].need_width > width) {
        is_narrow = 1;
        measure(window_item, ACROSS);
    }
}

int tti_layout_need(int window_item, int inside_width, int comfortable, int *width, int *height)
{
    out_of_memory = 0;
    is_opening = comfortable;
    is_narrow = !comfortable;
    label_width = comfortable ? TTI_LABEL_WIDTH_MOST : TTI_LABEL_WIDTH_LEAST;
    measure(window_item, ACROSS);
    need_window(window_item, width, height);
    inside_width = greater(*width, inside_width);
    if (!comfortable)
        make_room(window_item, inside_width);
    put(window_item, ACROSS, 0, inside_width);
    measure(window_item, DOWN);
    need_window(window_item, &inside_width, height);
    return out_of_memory ? TT_ERROR_MEMORY : 0;
}

int tti_layout_place(int window_item, tti_rect inside)
{
    tti_rect rect = tti_rect_sane(inside);
    int title_x = rect.x + TTI_MENU_BAR_START;
    int title_y = rect.y;

    out_of_memory = 0;
    if (tti_layout_has_menus(window_item)) {
        rect.y += TTI_MENU_BAR_HEIGHT + TTI_BORDER;
        rect.height -= TTI_MENU_BAR_HEIGHT + TTI_BORDER;
    }
    if (tti_windows[tti_items[window_item].window].has_bottom_line)
        rect.height -= TTI_HELP_HEIGHT + TTI_BORDER;
    make_room(window_item, rect.width);
    tti_windows[tti_items[window_item].window].is_narrow = is_narrow;
    put(window_item, ACROSS, rect.x, rect.width);
    measure(window_item, DOWN);
    put(window_item, DOWN, rect.y, rect.height);
    show(window_item, rect);
    for (int i = tti_items[window_item].first; i >= 0; i = tti_items[i].next) {
        if (tti_items[i].kind != TTI_MENU_TITLE)
            continue;
        tti_items[i].rect = tti_items[i].view = tti_rect_sane(
            (tti_rect){title_x, title_y, title_width(i), TTI_MENU_BAR_HEIGHT});
        title_x = limited((int64_t)title_x + title_width(i));
    }
    return out_of_memory ? TT_ERROR_MEMORY : 0;
}

/* Counts what has a frame, in this item and the grids in it; -1 if there is
 * something else, too. */
static int count_framed(int index)
{
    int framed = 0;

    for (int i = tti_items[index].first; i >= 0; i = tti_items[i].next) {
        int kind = tti_items[i].kind;
        int inside = kind == TTI_GRID ? count_framed(i) : 1;
        if (tti_item_is_menu(kind) || tti_items[i].hidden)
            continue;
        if (inside < 0 ||
            (kind != TTI_GRID && kind != TTI_PANEL && kind != TTI_SCROLL && kind != TTI_PAGES))
            return -1;
        framed += inside;
    }
    return framed;
}

int tti_layout_on_ground(int window_item)
{
    return count_framed(window_item) > 0 && !is_filled(&tti_items[window_item]);
}

/* As wide as the field that it belongs to, unless the server gave it less. */
static void open_list(tti_item *list, int given, int *width, int *height)
{
    int count = list->entries->count;

    list->content = count * TTI_ROW_HEIGHT;
    list->has_bar = count > TTI_ROWS_MOST;
    list->seen = list->has_bar ? TTI_ROWS_MOST * TTI_ROW_HEIGHT : list->content;
    if (list->offset > list->content - list->seen)
        list->offset = list->content - list->seen;
    *width = greater(list->rect.width, 2 * TTI_BORDER + 1) + TTI_WINDOW_SHADOW;
    *height = list->seen + 2 * TTI_BORDER + TTI_WINDOW_SHADOW;
    list->open_width = (given > 0 ? lesser(given, *width) : *width) - TTI_WINDOW_SHADOW;
}

int tti_layout_menu_indent(int menu)
{
    for (int i = tti_items[menu].first; i >= 0; i = tti_items[i].next)
        if (tti_items[i].ticks)
            return TTI_TICK_ROOM;
    return 0;
}

void tti_layout_menu(int menu, int given, int *width, int *height)
{
    char shortcut[TTI_SHORTCUT_SIZE];
    int widest = 0;
    int widest_shortcut = 0;
    int y = TTI_BORDER;

    if (tti_items[menu].kind == TTI_DROPDOWN) {
        open_list(&tti_items[menu], given, width, height);
        return;
    }
    for (int i = tti_items[menu].first; i >= 0; i = tti_items[i].next) {
        tti_shortcut_text(&tti_items[i], shortcut);
        widest = greater(widest, text_width(&tti_font_bold, tti_items[i].text));
        widest_shortcut = greater(widest_shortcut, text_width(&tti_font_normal, shortcut));
        if (tti_items[i].kind == TTI_SUBMENU)
            widest = greater(widest, limited((int64_t)text_width(&tti_font_bold,
                                                                 tti_items[i].text) +
                                             TTI_MENU_ARROW_ROOM));
    }
    if (widest_shortcut > 0)
        widest = limited((int64_t)widest + TTI_MENU_SHORTCUT_GAP + widest_shortcut);
    /* Not only the server's business: some do not make a menu narrower, and on X the screen
     * can be two monitors. */
    widest = lesser(limited((int64_t)widest + tti_layout_menu_indent(menu)),
                    TTI_MENU_LETTERS_MOST * tti_font_bold.width);
    *width = limited(widest + 2 * TTI_MENU_PADDING + 2 * TTI_BORDER + TTI_WINDOW_SHADOW);
    /* The rows end where the menu does, so that their texts end with dots there. */
    if (given > 0 && given < *width)
        widest -= *width - given;
    for (int i = tti_items[menu].first; i >= 0; i = tti_items[i].next) {
        int row = tti_items[i].kind == TTI_MENU_LINE ? TTI_BORDER : TTI_MENU_ENTRY_HEIGHT;
        tti_items[i].rect = (tti_rect){TTI_BORDER, y, widest + 2 * TTI_MENU_PADDING, row};
        y = limited(y + row);
    }
    *height = limited(y + TTI_BORDER + TTI_WINDOW_SHADOW);
}

static void append(char *text, const char *more)
{
    size_t length = strlen(text);

    strncat(text, more, TTI_SHORTCUT_SIZE - 1 - length);
}

void tti_shortcut_text(const tti_item *item, char *text)
{
    static const struct {
        int key;
        const char *name;
    } names[] = {
        {' ', "Space"}, {TT_KEY_BACKSPACE, "Backspace"}, {TT_KEY_TAB, "Tab"},
        {TT_KEY_ENTER, "Enter"}, {TT_KEY_ESCAPE, "Esc"}, {TT_KEY_DELETE, "Del"},
        {TT_KEY_LEFT, "Left"}, {TT_KEY_RIGHT, "Right"}, {TT_KEY_UP, "Up"},
        {TT_KEY_DOWN, "Down"}, {TT_KEY_HOME, "Home"}, {TT_KEY_END, "End"},
        {TT_KEY_PAGE_UP, "PgUp"}, {TT_KEY_PAGE_DOWN, "PgDn"}, {TT_KEY_INSERT, "Ins"},
    };
    int key = item->keys[0].key;
    int modifiers = item->keys[0].modifiers;
    char letter[5] = "";

    text[0] = '\0';
    if (key == 0)
        return;
    if (modifiers & TT_CTRL)
        append(text, "Ctrl+");
    if (modifiers & TT_ALT)
        append(text, "Alt+");
    if (modifiers & TT_SHIFT)
        append(text, "Shift+");
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
        if (names[i].key == key) {
            append(text, names[i].name);
            return;
        }
    }
    if (key >= TT_KEY_F1 && key < TT_KEY_F1 + 12) {
        int number = key - TT_KEY_F1 + 1;
        letter[0] = 'F';
        letter[1] = (char)('0' + (number >= 10 ? 1 : number));
        letter[2] = number >= 10 ? (char)('0' + number - 10) : '\0';
        append(text, letter);
        return;
    }
    key = tti_key_upper_case(key);
    if (key < 0x80) {
        letter[0] = (char)key;
    } else if (key < 0x800) {
        letter[0] = (char)(0xC0 | key >> 6);
        letter[1] = (char)(0x80 | (key & 0x3F));
    } else if (key < 0x10000) {
        letter[0] = (char)(0xE0 | key >> 12);
        letter[1] = (char)(0x80 | (key >> 6 & 0x3F));
        letter[2] = (char)(0x80 | (key & 0x3F));
    } else {
        letter[0] = (char)(0xF0 | key >> 18);
        letter[1] = (char)(0x80 | (key >> 12 & 0x3F));
        letter[2] = (char)(0x80 | (key >> 6 & 0x3F));
        letter[3] = (char)(0x80 | (key & 0x3F));
    }
    append(text, letter);
}
