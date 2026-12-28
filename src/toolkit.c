/* The public functions for items: buttons, grids, menus and the About box. */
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

static int find(int handle)
{
    return tti_server == NULL ? TT_ERROR_NOT_STARTED : tti_item_find(handle);
}

/* The place of a window of the program or a grid in one, or an error. */
static int find_parent(int handle)
{
    int parent = find(handle);

    if (parent < 0)
        return parent;
    if (tti_items[parent].kind != TTI_WINDOW && tti_items[parent].kind != TTI_GRID)
        return TT_ERROR_HANDLE;
    /* The toolkit's own dialogs are not for the program to change. */
    if (tti_windows[tti_items[parent].window].kind != TTI_NORMAL)
        return TT_ERROR_HANDLE;
    return parent;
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
    int depth = 0;
    int grid;

    if (place < 0)
        return place;
    if (columns < 1 || columns > TTI_COLUMNS_MOST)
        return TT_ERROR_VALUE;
    for (int i = place; i >= 0; i = tti_items[i].parent)
        depth++;
    if (depth > TTI_DEPTH_MOST)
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

int tt_span(int handle, int columns, int rows)
{
    int item = find(handle);
    int parent;

    if (item < 0)
        return item;
    parent = tti_items[item].parent;
    if (parent < 0 || tti_items[parent].kind != TTI_GRID ||
        tti_windows[tti_items[item].window].kind != TTI_NORMAL)
        return TT_ERROR_HANDLE;
    if (columns < 1 || columns > tti_items[parent].columns || rows < 1 ||
        rows > TTI_COLUMNS_MOST)
        return TT_ERROR_VALUE;
    tti_items[item].span_columns = columns;
    tti_items[item].span_rows = rows;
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
    if (it->kind == TTI_GRID || tti_windows[it->window].kind != TTI_NORMAL)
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
    /* A longer label may need more room. A display always has the same. */
    if (it->kind == TTI_BUTTON || it->kind == TTI_MENU_TITLE)
        tti_window_arrange(it->window);
    else if (it->kind == TTI_MENU_ENTRY)
        tti_menu_arrange(it->parent);
    else
        tti_input_changed(item);
    return 0;
}

/* The place of a button or menu item, or an error. */
static int find_pressable(int handle)
{
    int item = find(handle);

    if (item < 0)
        return item;
    if ((tti_items[item].kind != TTI_BUTTON && tti_items[item].kind != TTI_MENU_ENTRY) ||
        tti_windows[tti_items[item].window].kind != TTI_NORMAL)
        return TT_ERROR_HANDLE;
    return item;
}

int tt_set_enabled(int handle, int enabled)
{
    int item = find_pressable(handle);

    if (item < 0)
        return item;
    if (tti_items[item].disabled == !enabled)
        return 0;
    tti_items[item].disabled = !enabled;
    tti_input_changed(item);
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
    if (tti_items[item].kind != TTI_BUTTON ||
        tti_windows[tti_items[item].window].kind != TTI_NORMAL)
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

/* Breaks long lines between words. Works in place: spaces become line feeds.
 * A single word that is too long stays, and is cut when it is painted. */
static void break_lines(char *text, int most)
{
    char *line_space = NULL;
    int length = 0;

    for (char *at = text; *at != '\0'; at++) {
        if (*at == '\n') {
            length = 0;
            line_space = NULL;
            continue;
        }
        if (*at == ' ')
            line_space = at;
        if ((*at & 0xC0) != 0x80)
            length++;
        if (length > most && line_space != NULL) {
            *line_space = '\n';
            length = 0;
            for (const char *rest = line_space + 1; rest <= at; rest++)
                if ((*rest & 0xC0) != 0x80)
                    length++;
            line_space = NULL;
        }
    }
}

static int add_label(int dialog, const tti_font *font, const char *text)
{
    int label = add(TTI_LABEL, tti_windows[dialog].item, text);

    if (label < 0)
        return label;
    tti_items[label].font = font;
    break_lines(tti_items[label].text, TTI_LABEL_WIDTH_MOST / font->width);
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
        if (tti_windows[i].kind != 0 && tti_windows[i].owner == window)
            tti_window_close(i);
    tti_input_let_go(); /* the dialog gets the pointer from now on */
    dialog = tti_window_add(TTI_DIALOG, window);
    if (dialog < 0)
        return dialog;
    error = fill_about(dialog, product, version, notice);
    if (error == 0)
        error = tti_window_open(dialog, (tti_rect){0, 0, 0, 0});
    if (error != 0) {
        tti_window_close(dialog);
        return error;
    }
    return tti_item_handle(tti_windows[dialog].item);
}
