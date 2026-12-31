#include "item.h"
#include "field.h"
#include "image.h"
#include "twotone.h"

#include <stdlib.h>
#include <string.h>

/* A handle is generation * 65536 + place + 1, and always positive. */
enum { PLACES_MOST = 65535, GENERATION_MOST = 32767 };

tti_item *tti_items;
int tti_item_count;

int tti_text_acceptable(const char *text, int most)
{
    int length = 0;

    if (text == NULL)
        return 0;
    while (text[length] != '\0')
        if (++length > most)
            return 0;
    return 1;
}

char *tti_text_copy(const char *text)
{
    size_t size = strlen(text) + 1;
    char *copy = malloc(size);

    if (copy != NULL)
        memcpy(copy, text, size);
    return copy;
}

int tti_text_replace(char **place, const char *text)
{
    char *copy = tti_text_copy(text);

    if (copy == NULL)
        return TT_ERROR_MEMORY;
    free(*place);
    *place = copy;
    return 0;
}

void tti_text_repair(char *text)
{
    for (char *at = text; *at != '\0';) {
        const char *next = at;
        int32_t code = tti_next_character(&next);
        if (code < 32 || code == 127)
            *at = '?';
        at += next - at;
    }
}

static int free_place(void)
{
    tti_item *larger;
    int count;
    int first_new;

    /* A place that was used too often stays empty for ever. Otherwise a very
     * old handle could become valid again. */
    for (int i = 0; i < tti_item_count; i++)
        if (tti_items[i].kind == 0 && tti_items[i].generation < GENERATION_MOST)
            return i;
    if (tti_item_count == PLACES_MOST)
        return TT_ERROR_FULL;
    count = tti_item_count == 0 ? 32 : tti_item_count * 2;
    if (count > PLACES_MOST)
        count = PLACES_MOST;
    larger = realloc(tti_items, (size_t)count * sizeof *larger);
    if (larger == NULL)
        return TT_ERROR_MEMORY;
    memset(larger + tti_item_count, 0, (size_t)(count - tti_item_count) * sizeof *larger);
    tti_items = larger;
    first_new = tti_item_count;
    tti_item_count = count;
    return first_new;
}

/* What some kinds have besides. 0 if there is no memory for it. */
static int add_parts(tti_item *item)
{
    switch (item->kind) {
    case TTI_NUMBER:
    case TTI_SLIDER:
    case TTI_PROGRESS:
        item->most = 100;
        item->step = 1;
        break;
    case TTI_LABEL: item->font = &tti_font_normal; break;
    case TTI_AREA:
    case TTI_LOG: item->has_bar = 1; break;
    case TTI_LIST:
    case TTI_TABLE: item->cursor = -1; break;
    default: break;
    }
    switch (item->kind) {
    case TTI_FIELD:
    case TTI_NUMBER:
    case TTI_AREA:
    case TTI_LOG: return (item->field = tti_field_new(item->kind)) != NULL;
    case TTI_OPTIONS:
    case TTI_DROPDOWN:
    case TTI_LIST:
    case TTI_TABLE:
        item->value = -1;
        /* The second text in a drop-down list stands at the right. */
        item->entries = tti_entries_new(item->kind == TTI_TABLE      ? item->columns
                                        : item->kind == TTI_DROPDOWN ? 2
                                                                     : 1);
        return item->entries != NULL;
    case TTI_PICTURE: return (item->image = tti_image_new()) != NULL;
    default: return 1;
    }
}

static void forget(tti_item *item)
{
    free(item->text);
    item->text = NULL;
    free(item->help);
    item->help = NULL;
    tti_entries_free(item->entries);
    item->entries = NULL;
    tti_field_free(item->field);
    item->field = NULL;
    tti_image_free(item->image);
    item->image = NULL;
    item->kind = 0;
    item->generation++;
}

int tti_item_add(int kind, int window, int parent, const char *text, int columns)
{
    int place = free_place();
    int generation;
    char *copy;

    if (place < 0)
        return place;
    copy = tti_text_copy(text);
    if (copy == NULL)
        return TT_ERROR_MEMORY;
    generation = tti_items[place].generation;
    memset(&tti_items[place], 0, sizeof tti_items[place]);
    tti_items[place].generation = generation;
    tti_items[place].kind = kind;
    tti_items[place].window = window;
    tti_items[place].text = copy;
    tti_items[place].font = &tti_font_bold;
    tti_items[place].columns = columns;
    tti_items[place].span_columns = tti_items[place].span_rows = 1;
    tti_items[place].parent = parent;
    tti_items[place].first = tti_items[place].last = tti_items[place].next = -1;
    if (!add_parts(&tti_items[place])) {
        forget(&tti_items[place]);
        return TT_ERROR_MEMORY;
    }
    if (parent >= 0) {
        if (tti_items[parent].last >= 0)
            tti_items[tti_items[parent].last].next = place;
        else
            tti_items[parent].first = place;
        tti_items[parent].last = place;
    }
    return place;
}

static int beside_or_above(int item)
{
    while (item >= 0 && tti_items[item].next < 0)
        item = tti_items[item].parent;
    return item < 0 ? -1 : tti_items[item].next;
}

int tti_item_after(int item)
{
    return tti_items[item].first >= 0 ? tti_items[item].first : beside_or_above(item);
}

int tti_item_page(int pages, int number)
{
    int page = number < 0 ? -1 : tti_items[pages].first;

    while (page >= 0 && number-- > 0)
        page = tti_items[page].next;
    return page;
}

int tti_item_after_open(int item)
{
    item = tti_item_after(item);
    while (item >= 0 && tti_items[item].kind == TTI_PAGE) {
        int pages = tti_items[item].parent;
        if (item == tti_item_page(pages, tti_items[pages].value))
            break;
        item = beside_or_above(item);
    }
    return item;
}

int tti_item_is_menu(int kind)
{
    return kind == TTI_MENU_TITLE || kind == TTI_CONTEXT || kind == TTI_SUBMENU;
}

int tti_item_is_row_of_menu(int kind)
{
    return kind == TTI_MENU_ENTRY || kind == TTI_SUBMENU || kind == TTI_MENU_LINE;
}

int tti_item_is_of_menu(int kind)
{
    return tti_item_is_menu(kind) || tti_item_is_row_of_menu(kind);
}

int tti_item_holds_items(int kind)
{
    return kind == TTI_WINDOW || kind == TTI_GRID || kind == TTI_PANEL || kind == TTI_SCROLL ||
           kind == TTI_PAGE;
}

void tti_items_forget(int window)
{
    for (int i = 0; i < tti_item_count; i++)
        if (tti_items[i].kind != 0 && tti_items[i].window == window)
            forget(&tti_items[i]);
}

/* The table itself stays, so that handles from before tt_quit() are still
 * noticed after the next tt_init(). */
static int is_in(int item, int outer)
{
    while (item >= 0 && item != outer)
        item = tti_items[item].parent;
    return item == outer;
}

static void unlink_from_parent(int item)
{
    tti_item *parent = &tti_items[tti_items[item].parent];
    int before = -1;

    for (int i = parent->first; i != item; i = tti_items[i].next)
        before = i;
    if (before < 0)
        parent->first = tti_items[item].next;
    else
        tti_items[before].next = tti_items[item].next;
    if (parent->last == item)
        parent->last = before;
}

static void forget_all_in(int item)
{
    int next;

    for (int i = tti_items[item].first; i >= 0; i = next) {
        next = tti_items[i].next;
        forget_all_in(i);
    }
    forget(&tti_items[item]);
}

void tti_item_remove(int item)
{
    int root = item;
    int next;

    while (tti_items[root].parent >= 0)
        root = tti_items[root].parent;
    for (int i = tti_items[root].first; i >= 0; i = next) {
        next = tti_items[i].next;
        if (tti_items[i].kind == TTI_CONTEXT && !tti_items[i].edits &&
            is_in(tti_items[i].belongs_to, item)) {
            unlink_from_parent(i);
            forget_all_in(i);
        }
    }
    unlink_from_parent(item);
    forget_all_in(item);
}

void tti_items_forget_all(void)
{
    for (int i = 0; i < tti_item_count; i++)
        if (tti_items[i].kind != 0)
            forget(&tti_items[i]);
}

int tti_item_handle(int item)
{
    return tti_items[item].generation * 65536 + item + 1;
}

int tti_item_find(int handle)
{
    int item = handle % 65536 - 1;

    if (handle <= 0 || item < 0 || item >= tti_item_count || tti_items[item].kind == 0 ||
        tti_items[item].generation != handle / 65536)
        return TT_ERROR_HANDLE;
    return item;
}
