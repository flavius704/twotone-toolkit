/* The public functions for items, and the About box. */
#include "area.h"
#include "event.h"
#include "field.h"
#include "input.h"
#include "item.h"
#include "layout.h"
#include "look.h"
#include "menu.h"
#include "rows.h"
#include "system_font.h"
#include "toolkit.h"
#include "twotone.h"
#include "window.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

/* In a dialog of the toolkit, such as the About box? */
static int is_ours(int item) { return tti_windows[tti_items[item].window].ours; }

int tti_find(int handle)
{
    return tti_server == NULL ? TT_ERROR_NOT_STARTED : tti_item_find(handle);
}

int tti_find_own(int handle)
{
    int item = tti_find(handle);

    return item >= 0 && is_ours(item) ? TT_ERROR_HANDLE : item;
}

int tti_find_kind(int handle, int kind)
{
    int item = tti_find_own(handle);

    return item >= 0 && tti_items[item].kind != kind ? TT_ERROR_HANDLE : item;
}

int tti_find_parent(int handle)
{
    int parent = tti_find_own(handle);

    if (parent < 0 || tti_item_holds_items(tti_items[parent].kind) ||
        tti_items[parent].kind == TTI_PICTURE)
        return parent;
    return TT_ERROR_HANDLE;
}

static int is_too_deep(int item)
{
    int depth = 0;

    for (int i = item; i >= 0; i = tti_items[i].parent)
        depth++;
    return depth > TTI_DEPTH_MOST;
}

/* ---- Making items ---- */

int tti_add_with_columns(int kind, int parent, const char *text, int columns)
{
    int window;
    int item;

    if (parent < 0)
        return parent;
    if (!tti_text_acceptable(text, TTI_TEXT_MOST) || columns < 1 || columns > TTI_COLUMNS_MOST)
        return TT_ERROR_VALUE;
    if ((tti_item_holds_items(kind) || kind == TTI_PAGES) && is_too_deep(parent))
        return TT_ERROR_FULL;
    if (tti_items[parent].kind == TTI_PICTURE &&
        (tti_items[parent].first >= 0 || is_too_deep(parent)))
        return TT_ERROR_FULL;
    window = tti_items[parent].window;
    item = tti_item_add(kind, window, parent, text, columns);
    if (item >= 0 && tti_item_is_menu(tti_items[parent].kind))
        tti_menu_arrange(parent);
    else if (item >= 0)
        tti_window_arrange(window);
    return item;
}

int tti_add(int kind, int parent, const char *text)
{
    return tti_add_with_columns(kind, parent, text, 1);
}

int tti_handle_or_error(int item) { return item < 0 ? item : tti_item_handle(item); }

/* For the program: from handle to handle. */
static int add(int kind, int parent, const char *text)
{
    return tti_handle_or_error(tti_add(kind, tti_find_parent(parent), text));
}

static int add_with_columns(int kind, int parent, int columns)
{
    return tti_handle_or_error(tti_add_with_columns(kind, tti_find_parent(parent), "", columns));
}

int tt_grid(int parent, int columns) { return add_with_columns(TTI_GRID, parent, columns); }
int tt_options(int parent, int columns) { return add_with_columns(TTI_OPTIONS, parent, columns); }
int tt_table(int parent, int columns) { return add_with_columns(TTI_TABLE, parent, columns); }
int tt_dropdown(int parent) { return add(TTI_DROPDOWN, parent, ""); }
int tt_list(int parent) { return add(TTI_LIST, parent, ""); }
int tt_button(int parent, const char *text) { return add(TTI_BUTTON, parent, text); }
int tt_display(int parent, const char *text) { return add(TTI_DISPLAY, parent, text); }
int tt_label(int parent, const char *text) { return add(TTI_LABEL, parent, text); }
int tt_slider(int parent) { return add(TTI_SLIDER, parent, ""); }
int tt_progress(int parent) { return add(TTI_PROGRESS, parent, ""); }
int tt_panel(int parent, const char *title) { return add(TTI_PANEL, parent, title); }
int tt_scroll(int parent, const char *title) { return add(TTI_SCROLL, parent, title); }
int tt_set_tabs(int handle, int flags)
{
    int pages = tti_find_kind(handle, TTI_PAGES);

    if (pages < 0)
        return pages;
    if (flags < 0 || flags > (TT_TABS_CLOSE | TT_TABS_NEW | TT_TABS_HIDE_ONE))
        return TT_ERROR_VALUE;
    tti_items[pages].tabs = flags;
    tti_window_arrange(tti_items[pages].window);
    return 0;
}

int tt_page_at(int handle, int number)
{
    int pages = tti_find_kind(handle, TTI_PAGES);
    int page = pages < 0 ? -1 : tti_item_page(pages, number);

    if (pages < 0)
        return pages;
    return page < 0 ? TT_ERROR_VALUE : tti_item_handle(page);
}

int tt_remove_page(int handle)
{
    int page = tti_find_kind(handle, TTI_PAGE);
    int pages = page < 0 ? -1 : tti_items[page].parent;
    int window = page < 0 ? -1 : tti_items[page].window;
    int number = 0;
    int is_open;
    int had_focus;

    if (page < 0)
        return page;
    for (int i = tti_items[pages].first; i != page; i = tti_items[i].next)
        number++;
    is_open = number == tti_items[pages].value;
    had_focus = tti_windows[window].focus;
    tti_input_remove(page);
    had_focus = had_focus != tti_windows[window].focus;
    if (number < tti_items[pages].value || (is_open && tti_items[page].next < 0 && number > 0))
        tti_items[pages].value--;
    tti_item_remove(page);
    if (had_focus && tti_items[pages].tabs != 0)
        tti_input_enter_page(pages);
    tti_window_arrange(window);
    return 0;
}

int tt_pages(int parent) { return add(TTI_PAGES, parent, ""); }

int tt_page(int pages, const char *title)
{
    return tti_handle_or_error(tti_add(TTI_PAGE, tti_find_kind(pages, TTI_PAGES), title));
}

/* The place of a menu, or an error. */
static int find_menu(int handle)
{
    int menu = tti_find(handle);

    return menu >= 0 && !tti_item_is_menu(tti_items[menu].kind) ? TT_ERROR_HANDLE : menu;
}

int tt_line(int parent)
{
    int menu = find_menu(parent);

    return menu >= 0 ? tti_handle_or_error(tti_add(TTI_MENU_LINE, menu, ""))
                     : add(TTI_LINE, parent, "");
}

int tt_check(int parent, const char *text)
{
    int menu = find_menu(parent);
    int entry;

    if (menu < 0)
        return add(TTI_CHECK, parent, text);
    entry = tti_add(TTI_MENU_ENTRY, menu, text);
    if (entry >= 0)
        tti_items[entry].ticks = 1;
    return tti_handle_or_error(entry);
}

static int most_of(int kind)
{
    return kind == TTI_WINDOW  ? TTI_TITLE_MOST
           : kind == TTI_FIELD ? TTI_FIELD_MOST
           : kind == TTI_AREA  ? INT_MAX
                               : TTI_TEXT_MOST;
}

static int add_field(int kind, int parent, const char *text)
{
    int place = tti_find_parent(parent);
    int item;

    if (place >= 0 && !tti_text_acceptable(text, most_of(kind)))
        return TT_ERROR_VALUE;
    item = tti_add(kind, place, "");
    if (item >= 0 && tti_field_set(item, text) != 0)
        return TT_ERROR_MEMORY;
    return tti_handle_or_error(item);
}

int tt_field(int parent, const char *text) { return add_field(TTI_FIELD, parent, text); }
int tt_area(int parent, const char *text) { return add_field(TTI_AREA, parent, text); }

int tt_password(int parent)
{
    int item = tti_add(TTI_FIELD, tti_find_parent(parent), "");

    if (item >= 0)
        tti_items[item].field->editor.secret = 1;
    return tti_handle_or_error(item);
}

int tt_number(int parent, int places)
{
    int place = tti_find_parent(parent);
    int item;

    if (place >= 0 && (places < 0 || places > TTI_PLACES_MOST))
        return TT_ERROR_VALUE;
    item = tti_add(TTI_NUMBER, place, "");
    if (item < 0)
        return item;
    tti_items[item].field->places = places;
    return tti_field_set_number(item, 0) == 0 ? tti_item_handle(item) : TT_ERROR_MEMORY;
}

int tt_log(int parent, int lines)
{
    enum { LINES_MOST = 100000 };
    int place = tti_find_parent(parent);
    int item;

    if (place >= 0 && (lines < 1 || lines > LINES_MOST))
        return TT_ERROR_VALUE;
    item = tti_add(TTI_LOG, place, "");
    if (item >= 0)
        tti_items[item].field->lines_most = lines;
    return tti_handle_or_error(item);
}

int tt_picture(int parent)
{
    int item = tti_add(TTI_PICTURE, tti_find_parent(parent), "");

    if (item >= 0)
        tti_windows[tti_items[item].window].coloured++;
    return tti_handle_or_error(item);
}

/* ---- What they are like ---- */

int tt_span(int handle, int columns, int rows)
{
    int item = tti_find_own(handle);
    int parent;

    if (item < 0)
        return item;
    parent = tti_items[item].parent;
    if (parent < 0 || tti_items[parent].kind != TTI_GRID)
        return TT_ERROR_HANDLE;
    if (columns < 1 || columns > tti_items[parent].columns || rows < 1 ||
        rows > TTI_COLUMNS_MOST)
        return TT_ERROR_VALUE;
    tti_items[item].span_columns = columns;
    tti_items[item].span_rows = rows;
    tti_window_arrange(tti_items[item].window);
    return 0;
}

int tt_weight(int handle, int columns, int rows)
{
    int item = tti_find_own(handle);

    if (item < 0)
        return item;
    if (tti_items[item].parent < 0 ||
        !tti_item_holds_items(tti_items[tti_items[item].parent].kind) ||
        tti_item_is_of_menu(tti_items[item].kind))
        return TT_ERROR_HANDLE;
    if (columns < 0 || columns > 100 || rows < 0 || rows > 100)
        return TT_ERROR_VALUE;
    tti_items[item].weighted = 1;
    tti_items[item].weight_columns = columns;
    tti_items[item].weight_rows = rows;
    tti_window_arrange(tti_items[item].window);
    return 0;
}

int tt_set_size(int handle, int width, int height)
{
    enum { MOST = 10000 }; /* as large as a window can be */
    int item = tti_find_own(handle);

    if (item < 0)
        return item;
    if (tti_items[item].kind == TTI_PAGE || tti_item_is_of_menu(tti_items[item].kind))
        return TT_ERROR_HANDLE;
    if (width < 0 || width > MOST || height < 0 || height > MOST)
        return TT_ERROR_VALUE;
    tti_items[item].wish_width = width;
    tti_items[item].wish_height = height;
    tti_window_arrange(tti_items[item].window);
    return 0;
}

int tt_menu(int window, const char *title)
{
    int place = tti_window_find(window);

    return tti_handle_or_error(
        tti_add(TTI_MENU_TITLE, place < 0 ? place : tti_windows[place].item, title));
}

int tt_menu_item(int menu, const char *text)
{
    return tti_handle_or_error(tti_add(TTI_MENU_ENTRY, find_menu(menu), text));
}

int tt_submenu(int handle, const char *text)
{
    int menu = find_menu(handle);
    int levels = 1;

    for (int i = menu; i >= 0 && tti_items[i].kind == TTI_SUBMENU; i = tti_items[i].parent)
        levels++;
    if (levels == TTI_MENU_LEVELS_MOST)
        return TT_ERROR_FULL;
    return tti_handle_or_error(tti_add(TTI_SUBMENU, menu, text));
}

int tt_context_menu(int handle)
{
    int item = tti_find_own(handle);
    int root;
    int context;

    if (item < 0)
        return item;
    if (tti_item_is_of_menu(tti_items[item].kind))
        return TT_ERROR_HANDLE;
    root = tti_windows[tti_items[item].window].item;
    for (int i = tti_items[root].first; i >= 0; i = tti_items[i].next)
        if (tti_items[i].kind == TTI_CONTEXT && !tti_items[i].edits &&
            tti_items[i].belongs_to == item)
            return TT_ERROR_VALUE;
    context = tti_add(TTI_CONTEXT, root, "");
    if (context >= 0)
        tti_items[context].belongs_to = item;
    return tti_handle_or_error(context);
}

int tt_set_help(int handle, const char *text)
{
    int item = tti_find_own(handle);

    if (item < 0)
        return item;
    if (tti_items[item].kind == TTI_MENU_LINE || tti_items[item].kind == TTI_CONTEXT)
        return TT_ERROR_HANDLE;
    if (!tti_text_acceptable(text, TTI_TITLE_MOST))
        return TT_ERROR_VALUE;
    if (tti_text_replace(&tti_items[item].help, text) != 0)
        return TT_ERROR_MEMORY;
    tti_text_repair(tti_items[item].help);
    tti_window_bottom_line(tti_items[item].window);
    return 0;
}

int tt_set_status(int handle, const char *text, const char *notice)
{
    int window = tti_window_find(handle);
    tti_window *w;
    char *status, *said;

    if (window < 0)
        return window;
    if (!tti_text_acceptable(text, TTI_TITLE_MOST) || !tti_text_acceptable(notice, TTI_TITLE_MOST))
        return TT_ERROR_VALUE;
    w = &tti_windows[window];
    status = tti_text_copy(text);
    said = tti_text_copy(notice);
    if (status == NULL || said == NULL) {
        free(status);
        free(said);
        return TT_ERROR_MEMORY;
    }
    tti_text_repair(status);
    tti_text_repair(said);
    /* A program may say it again after every event. The first time there is none yet. */
    if (w->status != NULL && strcmp(w->status, status) == 0 && strcmp(w->notice, said) == 0) {
        free(status);
        free(said);
        return 0;
    }
    free(w->status);
    free(w->notice);
    w->status = status;
    w->notice = said;
    tti_window_bottom_line(window);
    return 0;
}

int tt_window_size(int handle, int *width, int *height)
{
    int window = tti_window_find(handle);

    if (window < 0)
        return window;
    if (width == NULL || height == NULL)
        return TT_ERROR_VALUE;
    tti_window_size(window, width, height);
    return 0;
}

int tt_set_optional(int handle, int optional)
{
    int item = tti_find_own(handle);

    if (item < 0)
        return item;
    if (tti_items[item].parent < 0 || tti_items[tti_items[item].parent].kind != TTI_GRID)
        return TT_ERROR_HANDLE;
    tti_items[item].optional = optional != 0;
    tti_windows[tti_items[item].window].can_be_narrow = 1;
    tti_window_arrange(tti_items[item].window);
    return 0;
}

int tt_set_shown(int handle, int shown)
{
    int item = tti_find_own(handle);

    if (item < 0)
        return item;
    if (tti_items[item].parent < 0 || tti_items[item].kind == TTI_PAGE ||
        tti_item_is_of_menu(tti_items[item].kind))
        return TT_ERROR_HANDLE;
    if (tti_items[item].hidden == (shown == 0))
        return 0;
    tti_items[item].hidden = shown == 0;
    if (!shown)
        tti_input_hidden(item);
    tti_window_arrange(tti_items[item].window);
    return 0;
}

static int has_text(int kind)
{
    switch (kind) {
    case TTI_GRID:
    case TTI_LINE:
    case TTI_MENU_LINE:
    case TTI_CONTEXT:
    case TTI_PAGES:
    case TTI_OPTIONS:
    case TTI_DROPDOWN:
    case TTI_LIST:
    case TTI_TABLE:
    case TTI_PICTURE:
    case TTI_SLIDER:
    case TTI_NUMBER:
    case TTI_PROGRESS: return 0;
    default: return 1;
    }
}

int tt_set_text(int handle, const char *text)
{
    int item = tti_find_own(handle);
    tti_item *it;

    if (item < 0)
        return item;
    it = &tti_items[item];
    /* A log grows by tt_add(). */
    if (!has_text(it->kind) || it->kind == TTI_LOG)
        return TT_ERROR_HANDLE;
    if (!tti_text_acceptable(text, most_of(it->kind)))
        return TT_ERROR_VALUE;
    if (it->field != NULL)
        return tti_field_set(item, text);
    if (strcmp(it->text, text) == 0)
        return 0;
    if (tti_text_replace(&it->text, text) != 0)
        return TT_ERROR_MEMORY;
    if (it->kind == TTI_WINDOW) {
        tti_text_repair(it->text);
        if (tti_windows[it->window].open)
            tti_server->set_title(it->window, it->text);
    }
    /* A longer text may need more room. A display always has the same. */
    if (it->kind == TTI_DISPLAY || it->kind == TTI_WINDOW)
        tti_input_changed(item);
    else if (tti_item_is_row_of_menu(it->kind))
        tti_menu_arrange(it->parent);
    else
        tti_window_arrange(it->window);
    return 0;
}

int tti_give_text(const char *text, char *buffer, int size)
{
    int length = (int)strlen(text);
    int kept;

    if (size < 0 || (buffer == NULL && size > 0))
        return TT_ERROR_VALUE;
    if (size == 0)
        return length;
    kept = length < size ? length : size - 1;
    while (kept < length && kept > 0 && (text[kept] & 0xC0) == 0x80)
        kept--; /* no half letters */
    memcpy(buffer, text, (size_t)kept);
    buffer[kept] = '\0';
    return length;
}

/* The same for a text that may lie in many pieces. */
static int give_field(const tti_pieces *text, char *buffer, int size)
{
    int length = (int)text->length;
    int kept;

    if (size < 0 || (buffer == NULL && size > 0))
        return TT_ERROR_VALUE;
    if (text->length > INT_MAX)
        return TT_ERROR_FULL;
    if (size == 0)
        return length;
    kept = (int)tti_pieces_copy(text, 0, buffer, size);
    if (kept == size) { /* no half letters */
        kept--;
        while (kept > 0 && kept > size - 4 && (buffer[kept] & 0xC0) == 0x80)
            kept--;
    }
    buffer[kept] = '\0';
    return length;
}

int tt_text(int handle, char *buffer, int size)
{
    int item = tti_find_own(handle);

    if (item < 0)
        return item;
    if (!has_text(tti_items[item].kind) && tti_items[item].field == NULL)
        return TT_ERROR_HANDLE;
    if (tti_items[item].field != NULL)
        return give_field(&tti_items[item].field->editor.text, buffer, size);
    return tti_give_text(tti_items[item].text, buffer, size);
}

int tt_read_text(int handle, int fd)
{
    int item = tti_find_kind(handle, TTI_AREA);

    if (item < 0)
        return item;
    return fd < 0 ? TT_ERROR_VALUE : tti_area_read(item, fd);
}

/* Something that the user can write in. */
static int find_field(int handle)
{
    int item = tti_find(handle);

    if (item >= 0 && (tti_items[item].field == NULL || tti_items[item].kind == TTI_LOG))
        return TT_ERROR_HANDLE;
    return item;
}

int tt_set_read_only(int handle, int read_only)
{
    int item = find_field(handle);

    if (item < 0)
        return item;
    if (read_only)
        tti_field_give_up(item);
    tti_items[item].field->read_only = read_only != 0;
    tti_input_changed(item);
    return 0;
}

int tt_set_valid(int handle, int valid)
{
    int item = tti_find_kind(handle, TTI_FIELD); /* a number knows it by itself */

    if (item < 0)
        return item;
    tti_items[item].field->wrong = !valid;
    tti_input_changed(item);
    return 0;
}

int tt_set_hint(int handle, const char *hint)
{
    int item = tti_find_kind(handle, TTI_FIELD);

    if (item < 0)
        return item;
    if (!tti_text_acceptable(hint, TTI_TEXT_MOST))
        return TT_ERROR_VALUE;
    if (tti_text_replace(&tti_items[item].text, hint) != 0)
        return TT_ERROR_MEMORY;
    tti_input_changed(item);
    return 0;
}

int tt_set_unit(int handle, const char *unit)
{
    int item = tti_find_kind(handle, TTI_NUMBER);

    if (item < 0)
        return item;
    if (!tti_text_acceptable(unit, TTI_TEXT_MOST))
        return TT_ERROR_VALUE;
    if (tti_text_replace(&tti_items[item].text, unit) != 0)
        return TT_ERROR_MEMORY;
    tti_field_fit(item);
    tti_input_changed(item);
    return 0;
}

int tt_set_number_buttons(int handle, int shown)
{
    int item = tti_find_kind(handle, TTI_NUMBER);

    if (item < 0)
        return item;
    tti_input_disabled(item); /* the user can be holding one */
    tti_items[item].is_plain = !shown;
    tti_window_arrange(tti_items[item].window);
    return 0;
}

/* The place of a button, checkbox or menu item, or an error. */
static int find_pressable(int handle)
{
    int item = tti_find_own(handle);
    int kind = item < 0 ? 0 : tti_items[item].kind;

    return item < 0 || kind == TTI_BUTTON || kind == TTI_CHECK || kind == TTI_MENU_ENTRY
               ? item
               : TT_ERROR_HANDLE;
}

static int can_be_disabled(int kind)
{
    switch (kind) {
    case TTI_PAGE:
    case TTI_OPTIONS:
    case TTI_DROPDOWN:
    case TTI_SLIDER:
    case TTI_FIELD:
    case TTI_NUMBER:
    case TTI_AREA:
    case TTI_LIST:
    case TTI_TABLE:
    case TTI_BUTTON:
    case TTI_CHECK:
    case TTI_SUBMENU:
    case TTI_MENU_ENTRY: return 1;
    default: return 0;
    }
}

int tt_set_enabled(int handle, int enabled)
{
    int item = tti_find_own(handle);
    int kind = item < 0 ? 0 : tti_items[item].kind;

    if (item < 0)
        return item;
    if (!can_be_disabled(kind))
        return TT_ERROR_HANDLE;
    if (tti_items[item].disabled == !enabled)
        return 0;
    tti_items[item].disabled = !enabled;
    if (!enabled)
        tti_input_disabled(item);
    tti_input_changed(kind == TTI_PAGE ? tti_items[item].parent : item);
    return 0;
}

int tt_set_focus(int handle)
{
    int item = tti_find_own(handle);

    return item < 0 ? item : tti_input_focus(item) ? 0 : TT_ERROR_VALUE;
}

/* ---- Values ---- */

/* The least and the greatest value that an item can have; 0 if it has none. */
static int value_range(const tti_item *item, int *least, int *most)
{
    *least = 0;
    switch (item->kind) {
    case TTI_PAGES:
        *most = -1;
        for (int i = item->first; i >= 0; i = tti_items[i].next)
            ++*most;
        return 1;
    case TTI_CHECK: *most = 1; return 1;
    case TTI_MENU_ENTRY: *most = 1; return item->ticks;
    case TTI_OPTIONS:
    case TTI_DROPDOWN:
    case TTI_LIST:
    case TTI_TABLE:
        *least = -1;
        *most = item->entries->count - 1;
        return 1;
    case TTI_SLIDER:
    case TTI_NUMBER:
        *least = item->least;
        *most = item->most;
        return 1;
    case TTI_PROGRESS:
        *least = -1;
        *most = item->most;
        return 1;
    default: return 0;
    }
}

int tt_set_value(int handle, int value)
{
    int item = tti_find(handle);
    int least;
    int most;

    if (item < 0)
        return item;
    if (!value_range(&tti_items[item], &least, &most))
        return TT_ERROR_HANDLE;
    if (value < least || value > most)
        return TT_ERROR_VALUE;
    if (tti_items[item].kind == TTI_PAGES) {
        tti_input_open_page(item, value);
        return 0;
    }
    /* A program may do this all the time, while the user is typing. */
    if (tti_items[item].kind == TTI_NUMBER)
        return tti_items[item].value == value ? 0 : tti_field_set_number(item, value);
    if (tti_rows_are(item)) {
        if (!tti_rows_is_chosen(&tti_items[item], value))
            tti_rows_choose(item, value);
        return 0;
    }
    if (tti_items[item].kind == TTI_PROGRESS && value < 0)
        tti_items[item].block = (tti_items[item].block + 1) % 1000000;
    else if (tti_items[item].value == value)
        return 0;
    tti_items[item].value = value;
    tti_input_changed(item);
    return 0;
}

int tt_value(int handle, int *value)
{
    int item = tti_find(handle);
    int unused;

    if (item < 0)
        return item;
    if (!value_range(&tti_items[item], &unused, &unused))
        return TT_ERROR_HANDLE;
    if (value == NULL)
        return TT_ERROR_VALUE;
    *value = tti_items[item].value;
    return 0;
}

int tt_set_range(int handle, int least, int most, int step)
{
    int item = tti_find(handle);
    tti_item *it;
    int value;

    if (item < 0)
        return item;
    it = &tti_items[item];
    if (it->kind != TTI_SLIDER && it->kind != TTI_PROGRESS && it->kind != TTI_NUMBER)
        return TT_ERROR_HANDLE;
    if (least > most || step < 1 || (it->kind == TTI_PROGRESS && least != 0))
        return TT_ERROR_VALUE;
    it->least = least;
    it->most = most;
    it->step = step;
    value = it->value > most ? most : it->value < least ? least : it->value;
    if (it->kind == TTI_PROGRESS && it->value < 0)
        value = it->value;
    tti_input_changed(item);
    if (it->kind == TTI_NUMBER && value != it->value)
        return tti_field_set_number(item, value);
    it->value = value;
    return 0;
}

static int is_colour(int colour) { return colour >= 0 && colour <= 0xFFFFFF; }

/* What has one place for its text, and a frame around it, or none. */
static int can_have_colours(int kind)
{
    switch (kind) {
    case TTI_BUTTON:
    case TTI_LABEL:
    case TTI_DISPLAY:
    case TTI_FIELD:
    case TTI_AREA:
    case TTI_LOG:
    case TTI_LIST:
    case TTI_TABLE:
    case TTI_DROPDOWN:
    case TTI_PROGRESS: return 1;
    default: return 0;
    }
}

int tt_set_colours(int handle, int background, int text)
{
    int item = tti_find_own(handle);
    int is_none = background == TT_COLOUR_OF_USER && text == TT_COLOUR_OF_USER;
    tti_window *w;

    if (item < 0)
        return item;
    if (!can_have_colours(tti_items[item].kind))
        return TT_ERROR_HANDLE;
    if (!is_none && (!is_colour(background) || !is_colour(text) || background == text))
        return TT_ERROR_VALUE;
    w = &tti_windows[tti_items[item].window];
    if (w->colours != TT_COLOURS_FULL)
        return TT_ERROR_COLOURS;
    w->coloured += !is_none - tti_items[item].has_colours;
    tti_items[item].has_colours = !is_none;
    if (!is_none)
        tti_items[item].colours = (tti_pair){(uint32_t)text, (uint32_t)background};
    tti_input_changed(item);
    return 0;
}

int tt_set_stop(int handle, int stop)
{
    int item = tti_find_kind(handle, TTI_BUTTON);

    if (item < 0)
        return item;
    tti_items[item].stop = stop != 0;
    tti_input_changed(item);
    return 0;
}

int tt_set_symbol(int button, int symbol, int place)
{
    int item = tti_find_kind(button, TTI_BUTTON);

    if (item < 0)
        return item;
    if (symbol < TT_SYMBOL_NONE || symbol > TT_SYMBOL_FULLSCREEN || place < TT_SYMBOL_BEFORE ||
        place > TT_SYMBOL_ALONE)
        return TT_ERROR_VALUE;
    tti_items[item].symbol = symbol;
    tti_items[item].symbol_place = place;
    tti_windows[tti_items[item].window].can_be_narrow = 1;
    tti_window_arrange(tti_items[item].window);
    return 0;
}

static int is_key(int key)
{
    return (key > 0 && key <= 0x10FFFF) || (key >= TT_KEY_LEFT && key <= TT_KEY_MENU) ||
           (key >= TT_KEY_F1 && key < TT_KEY_F1 + 12);
}

int tt_set_key(int handle, int key, int modifiers)
{
    int item = find_pressable(handle);
    int free_place = -1;

    if (item < 0)
        return item;
    if (key == 0 && modifiers == 0) {
        memset(tti_items[item].keys, 0, sizeof tti_items[item].keys);
        tti_menu_arrange(tti_items[item].parent);
        return 0;
    }
    if (!is_key(key) || modifiers < 0 || modifiers > (TT_SHIFT | TT_CTRL | TT_ALT))
        return TT_ERROR_VALUE;
    tti_key_simplify(&key, &modifiers);
    for (int i = TTI_KEYS_MOST - 1; i >= 0; i--) {
        if (tti_items[item].keys[i].key == key && tti_items[item].keys[i].modifiers == modifiers)
            return 0;
        if (tti_items[item].keys[i].key == 0)
            free_place = i;
    }
    if (free_place < 0)
        return TT_ERROR_FULL;
    tti_items[item].keys[free_place].key = key;
    tti_items[item].keys[free_place].modifiers = modifiers;
    tti_menu_arrange(tti_items[item].parent); /* it shows the key */
    return 0;
}

/* 1 if the built-in font has to take the place of the wanted one. */
static int find_font(const char *name, int size, const tti_font **font)
{
    if (name[0] != '\0') {
        int error;
        if (size < TTI_SYSTEM_FONT_LEAST || size > TTI_SYSTEM_FONT_MOST)
            return TT_ERROR_VALUE;
        error = tti_system_font(name, size, font);
        if ((error != TT_ERROR_SYSTEM && error != TT_ERROR_NOT_SUPPORTED) ||
            strncmp(name, TTI_EXACT, strlen(TTI_EXACT)) != 0)
            return error;
        *font = tti_built_in_size(size) == tti_font_large.height ? &tti_font_large
                                                                 : &tti_font_bold;
        return 1;
    }
    if (size != tti_font_bold.height && size != tti_font_large.height)
        return TT_ERROR_NOT_SUPPORTED;
    *font = size == tti_font_large.height ? &tti_font_large : &tti_font_bold;
    return 0;
}

int tt_set_font(int handle, const char *name, int size)
{
    int item = tti_find(handle);
    int kind = item < 0 ? 0 : tti_items[item].kind;
    const tti_font *font;
    int result;

    if (item < 0)
        return item;
    if (kind != TTI_AREA && kind != TTI_BUTTON && kind != TTI_LABEL)
        return TT_ERROR_HANDLE;
    if (!tti_text_acceptable(name, TTI_TITLE_MOST) || size < 1)
        return TT_ERROR_VALUE;
    result = find_font(name, size, &font);
    if (result < 0)
        return result;
    if (kind != TTI_BUTTON && font->outlines == NULL) /* bold letters are tiring to read */
        font = font == &tti_font_large ? tti_font_doubled() : &tti_font_normal;
    if (kind == TTI_AREA) {
        const tti_field *field = tti_items[item].field;
        tti_area_look(item, font, field->row_height, field->breaks.is_unbroken);
        return result;
    }
    tti_items[item].font = font;
    tti_window_arrange(tti_items[item].window);
    return result;
}

static int add_label(int dialog, const tti_font *font, const char *text)
{
    int label = tti_add(TTI_LABEL, tti_windows[dialog].item, text);

    if (label < 0)
        return label;
    tti_items[label].font = font;
    tti_items[label].centred = 1;
    return 0;
}

/* One button in the middle, a third as wide as the box. */
static int add_ok(int dialog)
{
    int grid = tti_add_with_columns(TTI_GRID, tti_windows[dialog].item, "", 3);
    int button = tti_add(TTI_LABEL, grid, "");

    if (button >= 0)
        button = tti_add(TTI_BUTTON, grid, "OK");
    if (button < 0)
        return button;
    tti_items[button].keys[0].key = TT_KEY_ENTER;
    tti_items[button].keys[1].key = TT_KEY_ESCAPE;
    tti_windows[dialog].focus = button;
    tti_windows[dialog].focus_shown = 1;
    return 0;
}

/* The first two texts are larger. They can be NULL. */
static int fill_box(int dialog, const char *title, const char *product, const char *version,
                    const char *notice)
{
    int item;
    int error;

    item = tti_item_add(TTI_WINDOW, dialog, -1, title, 1);
    if (item < 0)
        return item;
    tti_text_repair(tti_items[item].text);
    tti_windows[dialog].item = item;
    error = product == NULL ? 0 : add_label(dialog, &tti_font_large, product);
    if (error == 0 && version != NULL)
        error = add_label(dialog, &tti_font_bold, version);
    if (error == 0)
        error = add_label(dialog, &tti_font_normal, notice);
    return error == 0 ? add_ok(dialog) : error;
}

/* A box that the program knows nothing of: the user closes it. */
static int open_box(int window, const char *title, const char *product, const char *version,
                    const char *notice)
{
    int dialog;
    int error;

    /* One at a time. The program may ask again while the first is open. */
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (tti_windows[i].ours && tti_windows[i].owner == window)
            tti_window_close(i);
    tti_input_covered(window);
    dialog = tti_window_add(TTI_DIALOG, window);
    if (dialog < 0)
        return dialog;
    tti_windows[dialog].ours = 1;
    error = fill_box(dialog, title, product, version, notice);
    if (error == 0)
        error = tti_window_open(dialog, (tti_rect){0, 0, 0, 0});
    if (error != 0) {
        tti_window_close(dialog);
        return error;
    }
    return tti_item_handle(tti_windows[dialog].item);
}

int tt_about(int handle, const char *product, const char *version, const char *notice)
{
    char title[TTI_TITLE_MOST + 8] = "About ";
    int window = tti_window_find(handle);

    if (window < 0)
        return window;
    if (!tti_text_acceptable(product, TTI_TITLE_MOST - 8) ||
        !tti_text_acceptable(version, TTI_TITLE_MOST) ||
        !tti_text_acceptable(notice, TTI_TEXT_MOST) || !tti_windows[window].open)
        return TT_ERROR_VALUE;
    memcpy(title + strlen(title), product, strlen(product) + 1);
    return open_box(window, title, product, version, notice);
}

void tti_say(int window, const char *text)
{
    if (tti_windows[window].open)
        open_box(window, "Message", NULL, NULL, text);
}
