#include "layout.h"
#include "input.h"
#include "look.h"
#include "twotone.h"

#include <stdint.h>
#include <string.h>

/* Three times this still fits in a picture. */
enum { SIZE_MOST = 10000 };

static int greater(int a, int b) { return a > b ? a : b; }
static int limited(int64_t size) { return size > SIZE_MOST ? SIZE_MOST : (int)size; }

static int text_width(const tti_font *font, const char *text)
{
    return limited(tti_text_width(font, text));
}

static void need_label(tti_item *item)
{
    const char *text = item->text;
    int lines = 1;
    int width = 0;
    int widest = 0;
    int32_t code;

    while ((code = tti_next_character(&text)) != 0) {
        if (code == '\n') {
            lines++;
            width = 0;
        } else {
            width = limited((int64_t)width + tti_letter_width(item->font, code));
            widest = greater(widest, width);
        }
    }
    item->need_width = widest;
    if (item->need_width > TTI_LABEL_WIDTH_MOST)
        item->need_width = TTI_LABEL_WIDTH_MOST;
    item->need_height = limited((int64_t)lines * item->font->height + 2 * TTI_LABEL_PADDING);
}

/* Fills the grid row by row, in the order the items were made. An item that
 * reaches over several rows leaves no room below itself. */
static void fill_grid(int grid)
{
    int columns = tti_items[grid].columns;
    int free_from[TTI_COLUMNS_MOST] = {0}; /* the first free row of each column */
    int column = 0;
    int row = 0;

    tti_items[grid].rows = 0;
    for (int i = tti_items[grid].first; i >= 0; i = tti_items[i].next) {
        tti_item *item = &tti_items[i];
        int width = item->span_columns < columns ? item->span_columns : columns;
        int fits = 0;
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

static void need(int index);

static void need_grid(int grid)
{
    int cell_width = 0;
    int cell_height = 0;
    int columns = tti_items[grid].columns;

    fill_grid(grid);
    for (int i = tti_items[grid].first; i >= 0; i = tti_items[i].next) {
        const tti_item *item = &tti_items[i];
        int across = item->span_columns < columns ? item->span_columns : columns;
        int down = item->span_rows;
        need(i);
        /* The gaps between the cells it covers belong to the item. */
        cell_width = greater(cell_width,
                             (item->need_width - TTI_GAP * (across - 1) + across - 1) / across);
        cell_height = greater(cell_height,
                              (item->need_height - TTI_GAP * (down - 1) + down - 1) / down);
    }
    if (tti_items[grid].rows == 0) {
        tti_items[grid].need_width = tti_items[grid].need_height = 0;
        return;
    }
    tti_items[grid].need_width = limited((int64_t)columns * (cell_width + TTI_GAP) - TTI_GAP);
    tti_items[grid].need_height =
        limited((int64_t)tti_items[grid].rows * (cell_height + TTI_GAP) - TTI_GAP);
}

/* Grids can lie in grids, but only TTI_DEPTH_MOST deep. */
static void need(int index)
{
    tti_item *item = &tti_items[index];

    switch (item->kind) {
    case TTI_BUTTON:
        item->need_width =
            greater(TTI_BUTTON_WIDTH_LEAST,
                    limited(text_width(item->font, item->text) + 2 * TTI_BUTTON_PADDING));
        item->need_height =
            greater(TTI_BUTTON_HEIGHT, item->font->height + 2 * TTI_BUTTON_PADDING_ABOVE);
        break;
    case TTI_DISPLAY:
        item->need_width =
            TTI_DISPLAY_LETTERS * tti_font_large.width + 2 * TTI_DISPLAY_PADDING;
        item->need_height = TTI_DISPLAY_HEIGHT;
        break;
    case TTI_LABEL: need_label(item); break;
    case TTI_GRID: need_grid(index); break;
    default: item->need_width = item->need_height = 0; break;
    }
}

static void place(int index, tti_rect rect)
{
    tti_item *grid = &tti_items[index];
    int64_t width;
    int64_t height;

    rect = tti_rect_sane(rect);
    grid->rect = rect;
    if (grid->kind != TTI_GRID || grid->rows == 0)
        return;
    /* A pixel that is left over goes to one of the cells, so that both edges
     * of the grid stay straight. */
    width = rect.width + TTI_GAP;
    height = rect.height + TTI_GAP;
    for (int i = grid->first; i >= 0; i = tti_items[i].next) {
        const tti_item *item = &tti_items[i];
        int across = item->span_columns < grid->columns ? item->span_columns : grid->columns;
        int left = (int)(item->column * width / grid->columns);
        int right = (int)((item->column + across) * width / grid->columns);
        int top = (int)(item->row * height / grid->rows);
        int bottom = (int)((item->row + item->span_rows) * height / grid->rows);
        place(i, (tti_rect){rect.x + left, rect.y + top, right - left - TTI_GAP,
                            bottom - top - TTI_GAP});
    }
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

void tti_layout_need(int window_item, int *width, int *height)
{
    int64_t bar = 2 * TTI_MENU_BAR_START;
    int64_t down = 0;
    int across = 0;

    for (int i = tti_items[window_item].first; i >= 0; i = tti_items[i].next) {
        if (tti_items[i].kind == TTI_MENU_TITLE) {
            bar += title_width(i);
            continue;
        }
        need(i);
        across = greater(across, tti_items[i].need_width);
        down += (down > 0 ? TTI_GAP : 0) + tti_items[i].need_height;
    }
    if (down == 0) {
        *width = TTI_EMPTY_WIDTH;
        *height = TTI_EMPTY_HEIGHT;
    } else {
        *width = limited(across + 2 * TTI_MARGIN);
        *height = limited(down + 2 * TTI_MARGIN);
    }
    if (tti_layout_has_menus(window_item)) {
        *width = greater(*width, limited(bar));
        *height = limited(*height + TTI_MENU_BAR_HEIGHT + TTI_BORDER);
    }
}

void tti_layout_place(int window_item, tti_rect inside)
{
    tti_rect rect = tti_rect_sane(inside);
    int64_t needed = 0;
    int grids = 0;
    int title_x = rect.x + TTI_MENU_BAR_START;
    int64_t rest;

    for (int i = tti_items[window_item].first; i >= 0; i = tti_items[i].next) {
        if (tti_items[i].kind == TTI_MENU_TITLE) {
            tti_items[i].rect = tti_rect_sane(
                (tti_rect){title_x, rect.y, title_width(i), TTI_MENU_BAR_HEIGHT});
            title_x = limited((int64_t)title_x + title_width(i));
        } else {
            needed += (needed > 0 ? TTI_GAP : 0) + tti_items[i].need_height;
            grids += tti_items[i].kind == TTI_GRID;
        }
    }
    if (tti_layout_has_menus(window_item)) {
        rect.y += TTI_MENU_BAR_HEIGHT + TTI_BORDER;
        rect.height -= TTI_MENU_BAR_HEIGHT + TTI_BORDER;
    }
    rect = tti_rect_sane(tti_rect_grown(rect, -TTI_MARGIN));
    /* Negative if the server made the window smaller than it should be. */
    rest = rect.height - needed;
    for (int i = tti_items[window_item].first; i >= 0; i = tti_items[i].next) {
        int64_t height = tti_items[i].need_height;
        if (tti_items[i].kind == TTI_MENU_TITLE)
            continue;
        if (tti_items[i].kind == TTI_GRID) {
            int share = (int)(rest / grids);
            height += share;
            rest -= share;
            grids--;
        }
        rect.height = height < 0 ? 0 : limited(height);
        place(i, rect);
        rect.y += rect.height + TTI_GAP;
    }
}

void tti_layout_menu(int menu, int *width, int *height)
{
    char shortcut[TTI_SHORTCUT_SIZE];
    int widest = 0;
    int widest_shortcut = 0;
    int y = TTI_BORDER;

    for (int i = tti_items[menu].first; i >= 0; i = tti_items[i].next) {
        tti_shortcut_text(&tti_items[i], shortcut);
        widest = greater(widest, text_width(&tti_font_bold, tti_items[i].text));
        widest_shortcut = greater(widest_shortcut, text_width(&tti_font_normal, shortcut));
    }
    if (widest_shortcut > 0)
        widest = limited((int64_t)widest + TTI_MENU_SHORTCUT_GAP + widest_shortcut);
    for (int i = tti_items[menu].first; i >= 0; i = tti_items[i].next) {
        tti_items[i].rect =
            (tti_rect){TTI_BORDER, y, widest + 2 * TTI_MENU_PADDING, TTI_MENU_ENTRY_HEIGHT};
        y = limited(y + TTI_MENU_ENTRY_HEIGHT);
    }
    *width = limited(widest + 2 * TTI_MENU_PADDING + 2 * TTI_BORDER + TTI_WINDOW_SHADOW);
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
