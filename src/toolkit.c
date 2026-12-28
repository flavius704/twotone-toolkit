/* The public functions for items, and the About box. */
#include "event.h"
#include "input.h"
#include "item.h"
#include "layout.h"
#include "look.h"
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

int tt_set_text(int handle, const char *text)
{
    int item = find(handle);
    tti_item *it;
    int most;
    char *copy;

    if (item < 0)
        return item;
    it = &tti_items[item];
    if (it->kind == TTI_GRID || it->kind == TTI_LINE || it->kind == TTI_PAGES || is_ours(item))
        return TT_ERROR_HANDLE;
    most = it->kind == TTI_WINDOW ? TTI_TITLE_MOST : TTI_TEXT_MOST;
    if (!tti_text_acceptable(text, most))
        return TT_ERROR_VALUE;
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

/* The place of a button or menu item, or an error. */
static int find_pressable(int handle)
{
    int item = find(handle);

    if (item < 0)
        return item;
    if ((tti_items[item].kind != TTI_BUTTON && tti_items[item].kind != TTI_MENU_ENTRY) ||
        is_ours(item))
        return TT_ERROR_HANDLE;
    return item;
}

int tt_set_enabled(int handle, int enabled)
{
    int item = find(handle);
    int is_page = item >= 0 && tti_items[item].kind == TTI_PAGE;

    if (!is_page)
        item = find_pressable(handle);
    if (item < 0)
        return item;
    if (tti_items[item].disabled == !enabled)
        return 0;
    tti_items[item].disabled = !enabled;
    tti_input_changed(is_page ? tti_items[item].parent : item);
    return 0;
}

/* The place of an item that has a value, or an error. */
static int find_with_value(int handle)
{
    int item = find(handle);

    return item >= 0 && tti_items[item].kind != TTI_PAGES ? TT_ERROR_HANDLE : item;
}

int tt_set_value(int handle, int value)
{
    int item = find_with_value(handle);

    if (item < 0)
        return item;
    if (tti_item_page(item, value) < 0)
        return TT_ERROR_VALUE;
    tti_input_open_page(item, value);
    return 0;
}

int tt_value(int handle, int *value)
{
    int item = find_with_value(handle);

    if (item < 0)
        return item;
    if (value == NULL)
        return TT_ERROR_VALUE;
    *value = tti_items[item].value;
    return 0;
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
