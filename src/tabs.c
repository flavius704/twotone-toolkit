#include "tabs.h"
#include "input.h"
#include "item.h"
#include "layout.h"
#include "look.h"
#include "paint.h"
#include "twotone.h"

static int lesser(int a, int b) { return a < b ? a : b; }

int tti_tabs_height(int pages)
{
    const tti_item *item = &tti_items[pages];

    return (item->tabs & TT_TABS_HIDE_ONE) && item->first == item->last ? 0 : TTI_TAB_HEIGHT;
}

static int width_of(int page)
{
    int kind = tti_items[tti_items[page].parent].tabs;
    int name = tti_text_width(&tti_font_bold, tti_items[page].text);

    if (kind != 0) /* or one long name would push all others away */
        name = lesser(name, TTI_TAB_LETTERS_MOST * tti_font_bold.width);
    name = lesser(name, TTI_PICTURE_SIDE_MOST);
    return name + TTI_TAB_PADDING + (kind & TT_TABS_CLOSE ? TTI_TAB_CROSS_WIDTH : TTI_TAB_PADDING);
}

/* All tabs beside each other. They share the lines between them. */
static int width_of_all(int pages)
{
    int width = TTI_BORDER;

    for (int i = tti_items[pages].first; i >= 0; i = tti_items[i].next)
        width = lesser(width + width_of(i) - TTI_BORDER, INT32_MAX / 2);
    return width;
}

static int room_for_new(int pages)
{
    return tti_items[pages].tabs & TT_TABS_NEW ? TTI_TAB_NEW_WIDTH : 0;
}

static int is_too_long(int pages)
{
    return tti_items[pages].tabs != 0 &&
           TTI_TAB_START + width_of_all(pages) + room_for_new(pages) > tti_items[pages].rect.width;
}

int tti_tabs_need(int pages)
{
    if (tti_items[pages].tabs == 0)
        return lesser(TTI_TAB_START + width_of_all(pages), TTI_PICTURE_SIDE_MOST);
    return 2 * TTI_TAB_ARROW_WIDTH + room_for_new(pages) +
           TTI_TAB_LETTERS_MOST * tti_font_bold.width / 2;
}

tti_rect tti_tabs_room(int pages)
{
    tti_rect rect = tti_items[pages].rect;

    rect.height = tti_tabs_height(pages);
    if (is_too_long(pages)) {
        rect.x += TTI_TAB_ARROW_WIDTH;
        rect.width -= 2 * TTI_TAB_ARROW_WIDTH + room_for_new(pages);
    }
    return tti_rect_sane(rect);
}

static int start_of(int pages)
{
    if (!is_too_long(pages))
        return tti_items[pages].rect.x + TTI_TAB_START;
    return tti_tabs_room(pages).x - (int)tti_items[pages].offset;
}

/* One after the other: with many tabs, it must not start from the first one each time. */
static tti_rect rect_of_first(int pages)
{
    int first = tti_items[pages].first;

    return (tti_rect){start_of(pages), tti_items[pages].rect.y, first < 0 ? 0 : width_of(first),
                      tti_tabs_height(pages)};
}

static tti_rect rect_of_next(tti_rect rect, int page)
{
    int next = tti_items[page].next;

    rect.x = lesser(rect.x + rect.width - TTI_BORDER, INT32_MAX / 2);
    rect.width = next < 0 ? 0 : width_of(next);
    return rect;
}

tti_rect tti_tab_rect(int page)
{
    int pages = tti_items[page].parent;
    tti_rect rect = rect_of_first(pages);

    for (int i = tti_items[pages].first; i != page; i = tti_items[i].next)
        rect = rect_of_next(rect, i);
    return rect;
}

static tti_rect cross_rect(tti_rect rect)
{
    rect.x += rect.width - TTI_TAB_CROSS_WIDTH;
    rect.width = TTI_TAB_CROSS_WIDTH;
    return rect;
}

/* The + and the arrows. An empty one if there is none. */
static tti_rect button_rect(int pages, int part)
{
    const tti_item *item = &tti_items[pages];
    int is_long = is_too_long(pages);
    tti_rect rect = {0, item->rect.y, TTI_TAB_ARROW_WIDTH, tti_tabs_height(pages)};

    if (part == TTI_TAB_NEW) {
        rect.width = room_for_new(pages);
        rect.x = is_long ? item->rect.x + item->rect.width - rect.width
                         : start_of(pages) + width_of_all(pages);
    } else if (!is_long) {
        rect.width = 0;
    } else {
        rect.x = part == TTI_TABS_LEFT
                     ? item->rect.x
                     : item->rect.x + item->rect.width - room_for_new(pages) - rect.width;
    }
    return rect;
}

int tti_tabs_at(int pages, int x, int y, int *page)
{
    tti_rect rect = rect_of_first(pages);

    *page = -1;
    for (int part = TTI_TAB_NEW; part <= TTI_TABS_RIGHT; part++)
        if (tti_rect_contains(button_rect(pages, part), x, y))
            return part;
    if (!tti_rect_contains(tti_tabs_room(pages), x, y))
        return TTI_NO_TAB;
    for (int i = tti_items[pages].first; i >= 0; i = tti_items[i].next) {
        if (!tti_rect_contains(rect, x, y)) {
            rect = rect_of_next(rect, i);
            continue;
        }
        *page = i;
        return (tti_items[pages].tabs & TT_TABS_CLOSE) && tti_rect_contains(cross_rect(rect), x, y)
                   ? TTI_TAB_CROSS
                   : TTI_TAB;
    }
    return TTI_NO_TAB;
}

/* ---- When there are too many ---- */

static int64_t inside(int pages, int64_t offset)
{
    int64_t most = is_too_long(pages)
                       ? (int64_t)width_of_all(pages) - tti_tabs_room(pages).width
                       : 0;

    return offset > most ? most : offset < 0 ? 0 : offset;
}

void tti_tabs_fit(int pages)
{
    tti_item *item = &tti_items[pages];
    int open = tti_item_page(pages, item->value);
    int handle = open < 0 ? 0 : tti_item_handle(open);
    tti_rect room = tti_tabs_room(pages);
    int64_t before = item->offset;

    if (item->tabs == 0)
        return;
    item->offset = inside(pages, item->offset);
    if (open >= 0 && (item->tab_shown != handle || item->tabs_width != room.width)) {
        tti_rect tab = tti_tab_rect(open);
        if (tab.x + tab.width > room.x + room.width)
            item->offset += tab.x + tab.width - room.x - room.width;
        tab = tti_tab_rect(open);
        if (tab.x < room.x) /* its beginning counts more */
            item->offset -= room.x - tab.x;
        item->offset = inside(pages, item->offset);
    }
    if (item->offset != before)
        tti_input_changed(pages);
    item->tab_shown = handle;
    item->tabs_width = room.width;
}

void tti_tabs_move(int pages, int right)
{
    int64_t offset = inside(pages, tti_items[pages].offset + right);

    if (offset == tti_items[pages].offset)
        return;
    tti_items[pages].offset = offset;
    tti_input_changed(pages);
}

void tti_tabs_step(int pages, int back)
{
    tti_rect room = tti_tabs_room(pages);
    tti_rect tab = rect_of_first(pages);
    int end = room.x + room.width;
    int hidden = 0; /* how much of the last tab before, or of the first one behind */

    for (int i = tti_items[pages].first; i >= 0; i = tti_items[i].next) {
        if (back && tab.x < room.x)
            hidden = room.x - tab.x;
        if (!back && tab.x + tab.width > end) {
            hidden = tab.x + tab.width - end;
            break;
        }
        tab = rect_of_next(tab, i);
    }
    tti_tabs_move(pages, back ? -hidden : hidden);
}

/* ---- Drawing ---- */

/* The part of the row, or of one tab, that is drawn. All of it can be pressed. */
static tti_rect drawn(tti_rect rect, int is_open)
{
    int air = TTI_TAB_AIR + (is_open ? 0 : TTI_TAB_DOCUMENT_LOWER);

    rect.y += air;
    rect.height -= air;
    return rect;
}

static void draw_tab(tti_picture *picture, int page, tti_rect rect, int state,
                     int is_cross_held)
{
    int kind = tti_items[tti_items[page].parent].tabs;
    int has_cross = kind & TT_TABS_CLOSE;

    if (kind != 0) {
        rect = drawn(rect, state & TTI_OPEN);
        state |= TTI_DOCUMENT;
    }
    tti_paint_tab(picture, rect, tti_items[page].text,
                  has_cross ? TTI_TAB_CROSS_WIDTH : TTI_TAB_PADDING, state);
    if (has_cross)
        tti_paint_cross(picture, cross_rect(rect), is_cross_held);
}

void tti_tabs_draw(tti_picture *picture, int pages, int state, int held, int page)
{
    const tti_item *item = &tti_items[pages];
    int open = tti_item_page(pages, item->value);
    tti_rect before = picture->clip;
    tti_rect room = tti_tabs_room(pages);
    tti_rect tab = rect_of_first(pages);

    if (room.height == 0)
        return;
    for (int part = TTI_TAB_NEW; part <= TTI_TABS_RIGHT; part++) {
        tti_rect rect = button_rect(pages, part);
        int back = part == TTI_TABS_LEFT;
        if (rect.width == 0)
            continue;
        if (part == TTI_TAB_NEW)
            tti_paint_plus(picture, drawn(rect, 0), held == part);
        else
            tti_paint_tabs_arrow(picture, drawn(rect, 0), back, held == part,
                                 inside(pages, item->offset + (back ? -1 : 1)) != item->offset);
    }
    room.height += TTI_BORDER; /* the open one covers the line of the page */
    picture->clip = tti_rect_common(before, tti_picture_pixels(picture, room));
    for (int i = item->first; i >= 0; tab = rect_of_next(tab, i), i = tti_items[i].next)
        if (i != open && tab.x < room.x + room.width && tab.x + tab.width > room.x)
            draw_tab(picture, i, tab, tti_items[i].disabled ? TTI_DISABLED : 0,
                     held == TTI_TAB_CROSS && i == page);
    /* The open one comes last: it covers its neighbours, too. */
    if (open >= 0)
        draw_tab(picture, open, tti_tab_rect(open), TTI_OPEN | (state & TTI_FOCUSED),
                 held == TTI_TAB_CROSS && open == page);
    picture->clip = before;
}
