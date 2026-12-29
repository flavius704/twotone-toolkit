/* The public functions for items, and the About box. */
#include "event.h"
#include "field.h"
#include "input.h"
#include "item.h"
#include "layout.h"
#include "look.h"
#include "menu.h"
#include "system_font.h"
#include "twotone.h"
#include "window.h"

#include <stdlib.h>
#include <string.h>

/* The toolkit's own dialogs are not for the program to change. */
static int is_ours(int item) { return tti_windows[tti_items[item].window].ours; }

static int find(int handle)
{
    return tti_server == NULL ? TT_ERROR_NOT_STARTED : tti_item_find(handle);
}

/* The place of a window of the program, or of something in it that holds items, or
 * an error. */
static int find_parent(int handle)
{
    int parent = find(handle);

    if (parent < 0)
        return parent;
    if (!tti_item_holds_items(tti_items[parent].kind) || is_ours(parent))
        return TT_ERROR_HANDLE;
    return parent;
}

static int is_too_deep(int item)
{
    int depth = 0;

    for (int i = item; i >= 0; i = tti_items[i].parent)
        depth++;
    return depth > TTI_DEPTH_MOST;
}

static int add(int kind, int parent, const char *text)
{
    int window;
    int item;

    if (parent < 0)
        return parent;
    if (!tti_text_acceptable(text, TTI_TEXT_MOST))
        return TT_ERROR_VALUE;
    window = tti_items[parent].window;
    item = tti_item_add(kind, window, parent, text);
    if (item >= 0 && kind == TTI_MENU_ENTRY)
        tti_menu_arrange(parent);
    else if (item >= 0)
        tti_window_arrange(window);
    return item;
}

static int handle_or_error(int item) { return item < 0 ? item : tti_item_handle(item); }

int tt_grid(int parent, int columns)
{
    int place = find_parent(parent);
    int grid;

    if (place < 0)
        return place;
    if (columns < 1 || columns > TTI_COLUMNS_MOST)
        return TT_ERROR_VALUE;
    if (is_too_deep(place))
        return TT_ERROR_FULL;
    grid = add(TTI_GRID, place, "");
    if (grid >= 0)
        tti_items[grid].columns = columns;
    return handle_or_error(grid);
}

int tt_button(int parent, const char *text)
{
    return handle_or_error(add(TTI_BUTTON, find_parent(parent), text));
}

int tt_display(int parent, const char *text)
{
    return handle_or_error(add(TTI_DISPLAY, find_parent(parent), text));
}

int tt_label(int parent, const char *text)
{
    int label = add(TTI_LABEL, find_parent(parent), text);

    if (label >= 0)
        tti_items[label].font = &tti_font_normal;
    return handle_or_error(label);
}

int tt_line(int parent) { return handle_or_error(add(TTI_LINE, find_parent(parent), "")); }

int tt_check(int parent, const char *text)
{
    return handle_or_error(add(TTI_CHECK, find_parent(parent), text));
}

/* Something with entries that the program adds. */
static int add_with_entries(int kind, int parent)
{
    tti_entries *entries;
    int item;

    if (parent < 0)
        return parent;
    entries = calloc(1, sizeof *entries);
    if (entries == NULL)
        return TT_ERROR_MEMORY;
    item = add(kind, parent, "");
    if (item < 0) {
        tti_entries_free(entries);
        return item;
    }
    tti_items[item].entries = entries;
    tti_items[item].value = -1;
    return item;
}

int tt_options(int parent, int columns)
{
    int place = find_parent(parent);
    int item;

    if (place >= 0 && (columns < 1 || columns > TTI_COLUMNS_MOST))
        return TT_ERROR_VALUE;
    item = add_with_entries(TTI_OPTIONS, place);
    if (item >= 0)
        tti_items[item].columns = columns;
    return handle_or_error(item);
}

int tt_dropdown(int parent)
{
    return handle_or_error(add_with_entries(TTI_DROPDOWN, find_parent(parent)));
}

static int add_with_range(int kind, int parent)
{
    int item = add(kind, parent, "");

    if (item >= 0) {
        tti_items[item].most = 100;
        tti_items[item].step = 1;
    }
    return handle_or_error(item);
}

int tt_slider(int parent) { return add_with_range(TTI_SLIDER, find_parent(parent)); }
int tt_progress(int parent) { return add_with_range(TTI_PROGRESS, find_parent(parent)); }

/* text is NULL if the program gives none. */
static int add_field(int kind, int parent, const char *text)
{
    tti_field *field;
    int item;

    if (parent < 0)
        return parent;
    if (!tti_text_acceptable(text, kind == TTI_AREA ? TTI_AREA_MOST : TTI_FIELD_MOST))
        return TT_ERROR_VALUE;
    field = tti_field_new(kind);
    if (field == NULL)
        return TT_ERROR_MEMORY;
    item = add(kind, parent, "");
    if (item < 0) {
        tti_field_free(field);
        return item;
    }
    tti_items[item].field = field;
    tti_items[item].has_bar = kind == TTI_AREA;
    return tti_field_set(item, text) == 0 ? item : TT_ERROR_MEMORY;
}

int tt_field(int parent, const char *text)
{
    return handle_or_error(add_field(TTI_FIELD, find_parent(parent), text));
}

int tt_password(int parent)
{
    int item = add_field(TTI_FIELD, find_parent(parent), "");

    if (item >= 0)
        tti_items[item].field->editor.secret = 1;
    return handle_or_error(item);
}

int tt_area(int parent, const char *text)
{
    return handle_or_error(add_field(TTI_AREA, find_parent(parent), text));
}

int tt_number(int parent, int places)
{
    int place = find_parent(parent);
    int item;

    if (place >= 0 && (places < 0 || places > TTI_PLACES_MOST))
        return TT_ERROR_VALUE;
    item = add_field(TTI_NUMBER, place, "");
    if (item < 0)
        return item;
    tti_items[item].field->places = places;
    tti_items[item].most = 100;
    tti_items[item].step = 1;
    return tti_field_set_number(item, 0) == 0 ? tti_item_handle(item) : TT_ERROR_MEMORY;
}

/* Something that holds other items. */
static int add_holder(int kind, int parent, const char *text)
{
    if (parent >= 0 && is_too_deep(parent))
        return TT_ERROR_FULL;
    return handle_or_error(add(kind, parent, text));
}

int tt_panel(int parent, const char *title)
{
    return add_holder(TTI_PANEL, find_parent(parent), title);
}

int tt_scroll(int parent, const char *title)
{
    return add_holder(TTI_SCROLL, find_parent(parent), title);
}

int tt_pages(int parent) { return add_holder(TTI_PAGES, find_parent(parent), ""); }

int tt_page(int pages, const char *title)
{
    int place = find(pages);

    if (place >= 0 && tti_items[place].kind != TTI_PAGES)
        return TT_ERROR_HANDLE;
    return add_holder(TTI_PAGE, place, title);
}

int tt_span(int handle, int columns, int rows)
{
    int item = find(handle);
    int parent;

    if (item < 0)
        return item;
    parent = tti_items[item].parent;
    if (parent < 0 || tti_items[parent].kind != TTI_GRID || is_ours(item))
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
    int item = find(handle);

    if (item < 0)
        return item;
    if (tti_items[item].parent < 0 || is_ours(item) ||
        !tti_item_holds_items(tti_items[tti_items[item].parent].kind) ||
        tti_items[item].kind == TTI_MENU_TITLE)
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
    int item = find(handle);

    if (item < 0)
        return item;
    if (is_ours(item) || tti_items[item].kind == TTI_PAGE ||
        tti_items[item].kind == TTI_MENU_TITLE || tti_items[item].kind == TTI_MENU_ENTRY)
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

    return handle_or_error(
        add(TTI_MENU_TITLE, place < 0 ? place : tti_windows[place].item, title));
}

int tt_menu_item(int menu, const char *text)
{
    int title = find(menu);

    if (title >= 0 && tti_items[title].kind != TTI_MENU_TITLE)
        return TT_ERROR_HANDLE;
    return handle_or_error(add(TTI_MENU_ENTRY, title, text));
}

static int has_text(int kind)
{
    switch (kind) {
    case TTI_GRID:
    case TTI_LINE:
    case TTI_PAGES:
    case TTI_OPTIONS:
    case TTI_DROPDOWN:
    case TTI_SLIDER:
    case TTI_NUMBER:
    case TTI_PROGRESS: return 0;
    default: return 1;
    }
}

int tt_set_text(int handle, const char *text)
{
    int item = find(handle);
    tti_item *it;
    int most;
    char *copy;

    if (item < 0)
        return item;
    it = &tti_items[item];
    if (!has_text(it->kind) || is_ours(item))
        return TT_ERROR_HANDLE;
    most = it->kind == TTI_WINDOW  ? TTI_TITLE_MOST
           : it->kind == TTI_FIELD ? TTI_FIELD_MOST
           : it->kind == TTI_AREA  ? TTI_AREA_MOST
                                   : TTI_TEXT_MOST;
    if (!tti_text_acceptable(text, most))
        return TT_ERROR_VALUE;
    if (it->field != NULL)
        return tti_field_set(item, text);
    if (strcmp(it->text, text) == 0)
        return 0;
    copy = tti_text_copy(text);
    if (copy == NULL)
        return TT_ERROR_MEMORY;
    free(it->text);
    it->text = copy;
    if (it->kind == TTI_WINDOW) {
        tti_text_repair(copy);
        if (tti_windows[it->window].open)
            tti_server->set_title(it->window, copy);
    }
    /* A longer text may need more room. A display always has the same. */
    if (it->kind == TTI_DISPLAY || it->kind == TTI_WINDOW)
        tti_input_changed(item);
    else if (it->kind == TTI_MENU_ENTRY)
        tti_menu_arrange(it->parent);
    else
        tti_window_arrange(it->window);
    return 0;
}

int tt_text(int handle, char *buffer, int size)
{
    int item = find(handle);
    const char *text;
    int length;
    int kept;

    if (item < 0)
        return item;
    if ((!has_text(tti_items[item].kind) && tti_items[item].field == NULL) || is_ours(item))
        return TT_ERROR_HANDLE;
    if (size < 0 || (buffer == NULL && size > 0))
        return TT_ERROR_VALUE;
    text = tti_items[item].field != NULL ? tti_editor_text(&tti_items[item].field->editor)
                                         : tti_items[item].text;
    length = (int)strlen(text);
    if (size == 0)
        return length;
    kept = length < size ? length : size - 1;
    while (kept < length && kept > 0 && (text[kept] & 0xC0) == 0x80)
        kept--; /* no half letters */
    memcpy(buffer, text, (size_t)kept);
    buffer[kept] = '\0';
    return length;
}

static int find_field(int handle)
{
    int item = find(handle);

    return item >= 0 && tti_items[item].field == NULL ? TT_ERROR_HANDLE : item;
}

int tt_set_read_only(int handle, int read_only)
{
    int item = find_field(handle);

    if (item < 0)
        return item;
    tti_items[item].field->read_only = read_only != 0;
    tti_input_changed(item);
    return 0;
}

int tt_set_valid(int handle, int valid)
{
    int item = find_field(handle);

    if (item < 0)
        return item;
    if (tti_items[item].kind != TTI_FIELD)
        return TT_ERROR_HANDLE; /* a number knows it by itself */
    tti_items[item].field->wrong = !valid;
    tti_input_changed(item);
    return 0;
}

int tt_set_hint(int handle, const char *hint)
{
    int item = find_field(handle);
    char *copy;

    if (item < 0)
        return item;
    if (tti_items[item].kind != TTI_FIELD)
        return TT_ERROR_HANDLE;
    if (!tti_text_acceptable(hint, TTI_TEXT_MOST))
        return TT_ERROR_VALUE;
    copy = tti_text_copy(hint);
    if (copy == NULL)
        return TT_ERROR_MEMORY;
    free(tti_items[item].text);
    tti_items[item].text = copy;
    tti_input_changed(item);
    return 0;
}

/* The place of a button, checkbox or menu item, or an error. */
static int find_pressable(int handle)
{
    int item = find(handle);

    if (item < 0)
        return item;
    if ((tti_items[item].kind != TTI_BUTTON && tti_items[item].kind != TTI_CHECK &&
         tti_items[item].kind != TTI_MENU_ENTRY) ||
        is_ours(item))
        return TT_ERROR_HANDLE;
    return item;
}

int tt_set_enabled(int handle, int enabled)
{
    int item = find(handle);
    int kind = item < 0 ? 0 : tti_items[item].kind;

    if (kind != TTI_PAGE && kind != TTI_OPTIONS && kind != TTI_DROPDOWN && kind != TTI_SLIDER &&
        kind != TTI_FIELD && kind != TTI_NUMBER && kind != TTI_AREA)
        item = find_pressable(handle);
    if (item < 0)
        return item;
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
    int item = find(handle);

    if (item < 0)
        return item;
    if (is_ours(item))
        return TT_ERROR_HANDLE;
    return tti_input_focus(item) ? 0 : TT_ERROR_VALUE;
}

/* ---- Entries ---- */

static int find_with_entries(int handle)
{
    int item = find(handle);

    return item >= 0 && tti_items[item].entries == NULL ? TT_ERROR_HANDLE : item;
}

/* The size of an item with entries may be another one now. */
static void entries_changed(int item)
{
    tti_window_arrange(tti_items[item].window);
    tti_menu_arrange(item);
}

int tt_add(int handle, const char *text)
{
    int item = find_with_entries(handle);
    int number;

    if (item < 0)
        return item;
    if (!tti_text_acceptable(text, TTI_TEXT_MOST))
        return TT_ERROR_VALUE;
    number = tti_entries_add(tti_items[item].entries, text);
    if (number >= 0)
        entries_changed(item);
    return number;
}

int tt_clear(int handle)
{
    int item = find_with_entries(handle);

    if (item < 0)
        return item;
    tti_input_disabled(item);
    tti_entries_clear(tti_items[item].entries);
    tti_items[item].value = -1;
    tti_items[item].cursor = tti_items[item].offset = 0;
    entries_changed(item);
    return 0;
}

int tt_set_entry_enabled(int handle, int entry, int enabled)
{
    int item = find_with_entries(handle);

    if (item < 0)
        return item;
    if (entry < 0 || entry >= tti_items[item].entries->count)
        return TT_ERROR_VALUE;
    tti_items[item].entries->table[entry].disabled = !enabled;
    tti_input_changed(item);
    return 0;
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
    case TTI_OPTIONS:
    case TTI_DROPDOWN:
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
    int item = find(handle);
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
    if (tti_items[item].kind == TTI_NUMBER)
        return tti_field_set_number(item, value);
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
    int item = find(handle);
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
    int item = find(handle);
    tti_item *it;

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
    if (it->value > most)
        it->value = most;
    if (it->value < least && it->kind != TTI_PROGRESS)
        it->value = least;
    tti_input_changed(item);
    return it->kind == TTI_NUMBER ? tti_field_set_number(item, it->value) : 0;
}

int tt_set_stop(int handle, int stop)
{
    int item = find_pressable(handle);

    if (item < 0)
        return item;
    if (tti_items[item].kind != TTI_BUTTON)
        return TT_ERROR_HANDLE;
    tti_items[item].stop = stop != 0;
    tti_input_changed(item);
    return 0;
}

static int is_key(int key)
{
    return (key > 0 && key <= 0x10FFFF) || (key >= TT_KEY_LEFT && key <= TT_KEY_INSERT) ||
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

static int find_font(const char *name, int size, const tti_font **font)
{
    if (name[0] != '\0') {
        if (size < TTI_SYSTEM_FONT_LEAST || size > TTI_SYSTEM_FONT_MOST)
            return TT_ERROR_VALUE;
        return tti_system_font(name, size, font);
    }
    if (size != tti_font_bold.height && size != tti_font_large.height)
        return TT_ERROR_NOT_SUPPORTED;
    *font = size == tti_font_large.height ? &tti_font_large : &tti_font_bold;
    return 0;
}

int tt_set_font(int handle, const char *name, int size)
{
    int item = find(handle);
    const tti_font *font;
    int error;

    if (item < 0)
        return item;
    if (tti_items[item].kind != TTI_BUTTON || is_ours(item))
        return TT_ERROR_HANDLE;
    if (!tti_text_acceptable(name, TTI_TITLE_MOST) || size < 1)
        return TT_ERROR_VALUE;
    error = find_font(name, size, &font);
    if (error != 0)
        return error;
    tti_items[item].font = font;
    tti_window_arrange(tti_items[item].window);
    return 0;
}

static int add_label(int dialog, const tti_font *font, const char *text)
{
    int label = add(TTI_LABEL, tti_windows[dialog].item, text);

    if (label < 0)
        return label;
    tti_items[label].font = font;
    tti_items[label].centred = 1;
    return 0;
}

/* One button in the middle, a third as wide as the box. */
static int add_ok(int dialog)
{
    int grid = add(TTI_GRID, tti_windows[dialog].item, "");
    int button;

    if (grid < 0)
        return grid;
    tti_items[grid].columns = 3;
    button = add(TTI_LABEL, grid, "");
    if (button >= 0)
        button = add(TTI_BUTTON, grid, "OK");
    if (button < 0)
        return button;
    tti_items[button].keys[0].key = TT_KEY_ENTER;
    tti_items[button].keys[1].key = TT_KEY_ESCAPE;
    tti_windows[dialog].focus = button;
    tti_windows[dialog].focus_shown = 1;
    return 0;
}

static int fill_about(int dialog, const char *product, const char *version, const char *notice)
{
    char title[TTI_TITLE_MOST + 8] = "About ";
    int item;
    int error;

    strcat(title, product);
    item = tti_item_add(TTI_WINDOW, dialog, -1, title);
    if (item < 0)
        return item;
    tti_text_repair(tti_items[item].text);
    tti_windows[dialog].item = item;
    error = add_label(dialog, &tti_font_large, product);
    if (error == 0)
        error = add_label(dialog, &tti_font_bold, version);
    if (error == 0)
        error = add_label(dialog, &tti_font_normal, notice);
    return error == 0 ? add_ok(dialog) : error;
}

int tt_about(int handle, const char *product, const char *version, const char *notice)
{
    int window = tti_window_find(handle);
    int dialog;
    int error;

    if (window < 0)
        return window;
    if (!tti_text_acceptable(product, TTI_TITLE_MOST - 8) ||
        !tti_text_acceptable(version, TTI_TITLE_MOST) ||
        !tti_text_acceptable(notice, TTI_TEXT_MOST) || !tti_windows[window].open)
        return TT_ERROR_VALUE;
    /* One at a time. The program may ask again while the first is open. */
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (tti_windows[i].ours && tti_windows[i].owner == window)
            tti_window_close(i);
    tti_input_covered(window);
    dialog = tti_window_add(TTI_DIALOG, window);
    if (dialog < 0)
        return dialog;
    tti_windows[dialog].ours = 1;
    error = fill_about(dialog, product, version, notice);
    if (error == 0)
        error = tti_window_open(dialog, (tti_rect){0, 0, 0, 0});
    if (error != 0) {
        tti_window_close(dialog);
        return error;
    }
    return tti_item_handle(tti_windows[dialog].item);
}
