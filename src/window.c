#include "window.h"
#include "ask.h"
#include "event.h"
#include "field.h"
#include "image.h"
#include "input.h"
#include "item.h"
#include "layout.h"
#include "look.h"
#include "menu.h"
#include "one_copy.h"
#include "paint.h"
#include "tabs.h"
#include "rows.h"
#include "system_font.h"
#include "toolkit.h"
#include "twotone.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

tti_window tti_windows[TTI_WINDOWS_MOST];

static const tti_rect nothing = {0, 0, 0, 0};

static int greater(int a, int b) { return a > b ? a : b; }
static int lesser(int a, int b) { return a < b ? a : b; }
static int is_empty(tti_rect rect) { return rect.width <= 0 || rect.height <= 0; }

int tti_window_add(int kind, int owner)
{
    for (int i = 0; i < TTI_WINDOWS_MOST; i++) {
        if (tti_windows[i].kind == 0) {
            memset(&tti_windows[i], 0, sizeof tti_windows[i]);
            tti_windows[i].kind = kind;
            tti_windows[i].owner = owner;
            tti_windows[i].item = -1;
            tti_windows[i].focus = tti_windows[i].hovered = -1;
            return i;
        }
    }
    return TT_ERROR_FULL;
}

/* How much our own title bar and frame need. */
static void add_frame(const tti_window *window, int *width, int *height)
{
    if (window->own_title) {
        *width += 2 * TTI_BORDER;
        *height += TTI_TITLE_HEIGHT + 3 * TTI_BORDER;
    }
}

tti_rect tti_window_inside(const tti_window *window)
{
    tti_rect rect = {0, 0, window->width, window->height};
    int used_width = 0;
    int used_height = 0;

    add_frame(window, &used_width, &used_height);
    if (window->own_title) {
        rect.x = TTI_BORDER;
        rect.y = TTI_TITLE_HEIGHT + 2 * TTI_BORDER;
    }
    rect.width -= used_width;
    rect.height -= used_height;
    return rect;
}

static tti_rect bottom_line_rect(const tti_window *window)
{
    tti_rect rect = tti_window_inside(window);
    int height = TTI_HELP_HEIGHT + TTI_BORDER;

    rect.y += rect.height - height;
    rect.height = height;
    return rect;
}

/* The text depends on the focus, the pointer and the menus. Instead of being told of all
 * that, we compare. */
static int is_help_old(int window)
{
    return tti_windows[window].has_bottom_line &&
           tti_input_help(window) != tti_windows[window].explained;
}

void tti_window_bottom_line(int window)
{
    tti_window *w = &tti_windows[window];

    if (!w->has_bottom_line)
        tti_window_arrange(window);
    else
        tti_window_changed(window, bottom_line_rect(w));
    w->has_bottom_line = 1;
    w->explained = NULL; /* the same memory can have another text now */
}

/* 0, or an error. */
static int arrange(int window)
{
    tti_window *w = &tti_windows[window];
    int width;
    int height;
    int error = 0;

    w->arrange = 0;
    if (w->kind == TTI_MENU) {
        /* It does not grow with a longer text: then it is opened again. */
        tti_layout_menu(w->item, w->width, &width, &height);
    } else {
        tti_rect inside = tti_window_inside(w);
        error = tti_layout_need(w->item, inside.width, 0, &width, &height);
        add_frame(w, &width, &height);
        if (error == 0)
            error = tti_layout_place(w->item, inside);
    }
    width = lesser(width, TTI_PICTURE_SIDE_MOST);
    height = lesser(height, TTI_PICTURE_SIDE_MOST);
    if (width != w->least_width || height != w->least_height) {
        w->least_width = width;
        w->least_height = height;
        if (w->open && w->kind != TTI_MENU)
            tti_server->set_least(window, width, height);
    }
    tti_window_changed_all(window);
    if (w->coloured > 0 && w->picture.bits != NULL)
        tti_images_placed(window);
    return error;
}

void tti_window_arrange(int window) { tti_windows[window].arrange = 1; }

void tti_window_settle(int window)
{
    tti_window *w = &tti_windows[window];

    /* If there is no memory, the next round tries again, and says so. */
    if (w->arrange && w->picture.bits != NULL && arrange(window) != 0)
        w->arrange = 1;
}

char tti_application[TTI_APPLICATION_MOST + 1];

/* A program that gave no name goes by the title of its window. A dialog belongs
 * to the same program. */
static const char *application_of(int window)
{
    if (tti_application[0] != '\0')
        return tti_application;
    while (tti_windows[window].owner >= 0)
        window = tti_windows[window].owner;
    return tti_items[tti_windows[window].item].text;
}

/* As wide as is comfortable, or as the program wished, and as high as that width
 * demands. */
static int first_size(int window)
{
    tti_window *w = &tti_windows[window];
    const tti_item *item = &tti_items[w->item];
    int width = item->wish_width;
    int height = 0;
    int unused;
    int error = 0;

    if (width == 0)
        error = tti_layout_need(w->item, 0, 1, &width, &height);
    w->first_width = lesser(greater(width, w->least_width), TTI_PICTURE_SIDE_MOST);
    if (error == 0)
        error = tti_layout_need(w->item, w->first_width, 0, &unused, &height);
    height = lesser(height, TTI_PICTURE_SIDE_MOST);
    w->first_height = greater(item->wish_height, height);
    /* On a small screen it gets less than that width. Then optional items are absent, and so
     * it may be lower, too: it must not be held at the height that they demand. */
    w->least_height = lesser(w->least_height, height);
    return error;
}

int tti_window_open(int window, tti_rect anchor)
{
    static int opened;
    tti_window *w = &tti_windows[window];
    tti_opening opening = {0};
    int error = arrange(window);

    w->first_width = w->least_width;
    w->first_height = w->least_height;
    if (error == 0 && w->kind != TTI_MENU)
        error = first_size(window);
    if (error != 0)
        return error;
    opening.width = w->first_width;
    opening.height = w->first_height;
    opening.kind = w->kind;
    opening.owner = w->owner;
    opening.title = tti_items[w->item].text;
    opening.application = application_of(window);
    opening.least_width = w->least_width;
    opening.least_height = w->least_height;
    opening.one_size = w->ours;
    opening.anchor = anchor;
    opening.is_beside = w->kind == TTI_MENU && tti_items[w->item].kind == TTI_SUBMENU;
    w->number = opened = opened < INT_MAX ? opened + 1 : 1;
    w->open = 1; /* first, because the carrier already reports the size */
    error = tti_server->open(window, &opening);
    if (error != 0) {
        w->open = 0;
        return error;
    }
    tti_input_opened(window);
    /* Only now: a window manager that never saw it smaller could not give it that size later. */
    if (w->wants_fullscreen)
        tti_server->set_fullscreen(window, 1);
    return 0;
}

void tti_window_close(int window)
{
    tti_window *w = &tti_windows[window];

    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (tti_windows[i].kind != 0 && tti_windows[i].owner == window)
            tti_window_close(i);
    tti_input_forget(window);
    tti_ask_forget(window);
    if (w->open)
        tti_server->close(window);
    if (w->kind != TTI_MENU && w->item >= 0) {
        tti_events_forget(tti_item_handle(w->item));
        tti_items_forget(window);
        /* Who looks through fonts leaves many large letters behind. */
        tti_system_fonts_tidy();
    }
    tti_picture_free(&w->picture);
    free(w->status);
    free(w->notice);
    memset(w, 0, sizeof *w);
}

void tti_window_changed(int window, tti_rect rect)
{
    tti_windows[window].changed = tti_rect_around(tti_windows[window].changed, rect);
}

void tti_window_changed_all(int window)
{
    tti_windows[window].changed =
        (tti_rect){0, 0, tti_windows[window].width, tti_windows[window].height};
}

/* What the carrier reports. It is only noted here and done in the next update,
 * so that ten new sizes in a row are drawn once. */

void tti_window_resized(int window, int width, int height, int scale)
{
    tti_windows[window].wanted_width = width;
    tti_windows[window].wanted_height = height;
    tti_windows[window].wanted_scale = scale;
}

void tti_window_exposed(int window, tti_rect pixels)
{
    tti_windows[window].seen = 1;
    tti_windows[window].unsent = tti_rect_around(tti_windows[window].unsent, pixels);
}

void tti_window_ready(int window) { tti_windows[window].blocked = 0; }

static void choose_title(int window)
{
    tti_window *w = &tti_windows[window];
    int own_title = w->has_no_title && !w->is_fullscreen;

    if (w->own_title == own_title)
        return;
    w->own_title = own_title;
    if (!own_title)
        tti_input_title_gone(window);
    arrange(window); /* at once: the first size is being decided right now */
}

void tti_window_own_title(int window, int on)
{
    tti_windows[window].has_no_title = on;
    choose_title(window);
}

void tti_window_fullscreen(int window, int on)
{
    tti_window *w = &tti_windows[window];
    tt_event event = {.type = TT_EVENT_FULLSCREEN, .value = on};

    if (w->is_fullscreen == on)
        return;
    w->is_fullscreen = on;
    choose_title(window);
    tti_window_arrange(window); /* a picture can fill all of it */
    event.window = tti_item_handle(w->item);
    if (!w->ours)
        tti_event_add(&event);
}

void tti_window_close_wanted(int window) { tti_input_close(window); }

void tti_window_placed(int window, int x, int y)
{
    int scale = tti_windows[tti_windows[window].owner].picture.scale;

    if (scale == 0)
        return;
    tti_windows[window].placed_x = x / scale;
    tti_windows[window].placed_y = y / scale;
}

static void draw_scroll(tti_picture *picture, const tti_item *item, int state)
{
    if (tti_layout_frame(item) > 0)
        tti_paint_panel(picture, item->rect, item->text);
    tti_input_draw_bar(picture, (int)(item - tti_items));
    if (state & TTI_FOCUSED)
        tti_paint_inner_ring(picture, tti_layout_inside(item));
}

static void draw_pages(tti_picture *picture, const tti_item *item, int state)
{
    int index = (int)(item - tti_items);
    int height = tti_tabs_height(index);
    tti_rect page = item->rect;
    int held_page;
    int held = tti_input_tab_part(index, &held_page);

    page.y += height;
    page.height -= height;
    if (!tti_layout_fills_window(item))
        tti_paint_panel(picture, page, "");
    else if (height > 0)
        tti_fill(picture, (tti_rect){page.x, page.y, page.width, TTI_BORDER}, TTI_INK);
    tti_tabs_draw(picture, index, state, held, held_page);
}

static void draw_options(tti_picture *picture, const tti_item *item, int state)
{
    for (int i = 0; i < item->entries->count; i++) {
        tti_rect rect = tti_layout_option(item, i);
        int one = state & TTI_DISABLED;
        /* There can be thousands in a scrolled area. */
        if (is_empty(tti_rect_common(
                tti_picture_pixels(picture, tti_rect_grown(rect, TTI_REACH)), picture->clip)))
            continue;
        if (item->entries->table[i].disabled)
            one |= TTI_DISABLED;
        if (i == item->value)
            one |= TTI_CHOSEN;
        if (i == item->cursor)
            one |= state & TTI_FOCUSED;
        tti_paint_option(picture, rect, tti_entries_text(item->entries, i, 0),
                         one);
    }
}

static void draw_dropdown(tti_picture *picture, const tti_item *item, int state)
{
    const char *text = item->value >= 0 ? tti_entries_text(item->entries, item->value, 0) : "";

    if (state & TTI_PRESSED)
        state &= ~TTI_FOCUSED; /* the keyboard is in the open list */
    tti_paint_dropdown(picture, item->rect, text, state);
}

static void draw_button(tti_picture *picture, const tti_item *item, int state)
{
    int place = tti_windows[item->window].is_narrow ? TT_SYMBOL_ALONE : item->symbol_place;

    if (item->symbol == TT_SYMBOL_NONE)
        tti_paint_button(picture, item->rect, item->font, item->text, state);
    else
        tti_paint_symbol_button(picture, item->rect, item->font,
                                place == TT_SYMBOL_ALONE ? "" : item->text, item->symbol,
                                place == TT_SYMBOL_AFTER, state);
}

static void draw_item(tti_picture *picture, const tti_item *item, int state)
{
    char shortcut[TTI_SHORTCUT_SIZE];

    switch (item->kind) {
    case TTI_BUTTON: draw_button(picture, item, state); break;
    case TTI_DISPLAY: tti_paint_display(picture, item->rect, item->text); break;
    case TTI_LABEL:
        tti_paint_label(picture, item->rect, item->font, item->text, item->centred);
        break;
    case TTI_SIGN: tti_paint_sign(picture, item->rect, item->text); break;
    case TTI_LINE: tti_paint_line(picture, item->rect); break;
    case TTI_PANEL: tti_paint_panel(picture, item->rect, item->text); break;
    case TTI_CHECK:
        tti_paint_check(picture, item->rect, item->text,
                        state | (item->value ? TTI_CHOSEN : 0));
        break;
    case TTI_FIELD:
    case TTI_NUMBER:
    case TTI_LOG:
    case TTI_AREA: tti_field_draw(picture, (int)(item - tti_items), state); break;
    case TTI_LIST:
    case TTI_TABLE: tti_rows_draw(picture, (int)(item - tti_items), state); break;
    case TTI_PICTURE: tti_image_draw(picture, item, state); break;
    case TTI_OPTIONS: draw_options(picture, item, state); break;
    case TTI_DROPDOWN: draw_dropdown(picture, item, state); break;
    case TTI_SLIDER:
        tti_paint_slider(picture, item->rect, (tti_measure){item->least, item->most, item->value},
                         state);
        break;
    case TTI_PROGRESS:
        tti_paint_progress(picture, item->rect, (tti_measure){0, item->most, item->value},
                           item->block);
        break;
    case TTI_SCROLL: draw_scroll(picture, item, state); break;
    case TTI_PAGES: draw_pages(picture, item, state); break;
    case TTI_MENU_TITLE: tti_paint_menu_title(picture, item->rect, item->text, state); break;
    case TTI_SUBMENU:
        tti_paint_submenu(picture, item->rect, item->text, tti_layout_menu_indent(item->parent),
                          state);
        break;
    case TTI_MENU_ENTRY:
        tti_shortcut_text(item, shortcut);
        tti_paint_menu_entry(picture, item->rect, item->text, shortcut,
                             tti_layout_menu_indent(item->parent),
                             state | (item->ticks && item->value ? TTI_CHOSEN : 0));
        break;
    case TTI_MENU_LINE: tti_paint_menu_line(picture, item->rect); break;
    default: break;
    }
}

/* Only the rows that changed are looked at: there can be very many. */
static void draw_list(tti_window *w, const tti_item *list)
{
    tti_rect rows = tti_layout_popup(list);
    tti_rect clip = w->picture.clip;

    tti_input_draw_bar(&w->picture, w->item);
    w->picture.clip = tti_rect_common(clip, tti_picture_pixels(&w->picture, rows));
    for (int i = list->offset / TTI_ROW_HEIGHT; i < list->entries->count; i++) {
        tti_rect rect = tti_layout_row(list, i);
        if (rect.y >= rows.y + rows.height)
            break;
        if (!is_empty(tti_rect_common(rect, w->changed)))
            tti_paint_choice(&w->picture, rect, tti_entries_text(list->entries, i, 0),
                             tti_entries_text(list->entries, i, 1),
                             tti_menu_row_state(i) |
                                 (list->entries->table[i].line ? TTI_WITH_LINE : 0));
    }
    w->picture.clip = clip;
}

/* The entries of an open menu, as far as they changed. */
static void draw_entries(tti_window *w)
{
    if (tti_items[w->item].kind == TTI_DROPDOWN) {
        draw_list(w, &tti_items[w->item]);
        return;
    }
    for (int i = tti_items[w->item].first; i >= 0; i = tti_items[i].next)
        if (!is_empty(tti_rect_common(tti_items[i].rect, w->changed)))
            draw_item(&w->picture, &tti_items[i], tti_input_state(i));
}

/* Parents come before what is in them, and nothing sticks out of its parent. */
static void draw_items(tti_window *w)
{
    tti_rect clip = w->picture.clip;

    for (int i = tti_item_after_open(w->item); i >= 0; i = tti_item_after_open(i)) {
        const tti_item *it = &tti_items[i];
        tti_rect seen = tti_rect_common(tti_rect_grown(it->rect, TTI_REACH), it->view);
        if (tti_item_is_row_of_menu(it->kind) ||
            is_empty(tti_rect_common(seen, w->changed)))
            continue;
        /* In a window that is too small, some would paint beyond their own place, and
         * nobody would clean up there. */
        w->picture.clip = tti_rect_common(clip, tti_picture_pixels(&w->picture, seen));
        draw_item(&w->picture, it, tti_input_state(i));
    }
    w->picture.clip = clip;
}

static void draw_bottom_line(tti_window *w)
{
    const char *text = tti_input_help((int)(w - tti_windows));

    if (text[0] == '\0' && w->status != NULL)
        text = w->status;
    tti_paint_help(&w->picture, bottom_line_rect(w), text,
                   w->notice == NULL ? "" : w->notice);
}

static void draw(tti_window *w)
{
    tti_picture *picture = &w->picture;

    tti_picture_clip(picture, w->changed);
    tti_fill(picture, w->changed, TTI_PAPER);
    if (w->kind == TTI_MENU) {
        tti_paint_menu(picture, (tti_rect){0, 0, w->width, w->height});
        draw_entries(w);
    } else {
        if (tti_layout_on_ground(w->item))
            tti_paint_ground(picture, tti_window_inside(w));
        if (w->own_title) {
            tti_frame(picture, (tti_rect){0, 0, w->width, w->height}, TTI_BORDER, TTI_INK);
            tti_paint_title_bar(picture, tti_input_title_bar(w), tti_items[w->item].text,
                                tti_input_close_state(w));
        }
        if (tti_layout_has_menus(w->item)) {
            tti_rect bar = tti_window_inside(w);
            bar.height = TTI_MENU_BAR_HEIGHT;
            tti_paint_menu_bar(picture, bar);
        }
        if (w->has_bottom_line)
            draw_bottom_line(w);
        draw_items(w);
    }
    w->unsent = tti_rect_around(w->unsent, picture->clip);
    w->changed = nothing;
}

static int new_size(const tti_window *w)
{
    return w->wanted_scale != 0 &&
           (w->wanted_width != w->picture.width || w->wanted_height != w->picture.height ||
            w->wanted_scale != w->picture.scale);
}

/* The last row and column may be cut, but are never left blank. */
static int in_units(int pixels, int scale) { return (pixels + scale - 1) / scale; }

void tti_window_size(int window, int *width, int *height)
{
    const tti_window *w = &tti_windows[window];
    int is_told = w->wanted_scale != 0;

    /* The server may have named a size that is drawn only in the next round. A program that
     * ends now would remember the old one. */
    *width = is_told ? in_units(w->wanted_width, w->wanted_scale) : w->width;
    *height = is_told ? in_units(w->wanted_height, w->wanted_scale) : w->height;
}

static int update(int window)
{
    tti_window *w = &tti_windows[window];

    if (w->arrange) {
        int width = w->least_width;
        int height = w->least_height;
        int error = arrange(window);
        if (error != 0)
            return error;
        tti_menu_follow(window);
        if (w->kind == TTI_MENU && (w->least_width != width || w->least_height != height)) {
            tti_menu_open_again(window); /* and is drawn in the next round */
            return 0;
        }
    }
    if (new_size(w)) {
        int scale = w->wanted_scale;
        int error = tti_picture_resize(&w->picture, w->wanted_width, w->wanted_height, scale);
        if (error != 0) {
            /* Said once. After that the window goes on with the picture it has,
             * until the server names another size. */
            w->wanted_scale = 0;
            return error;
        }
        w->width = in_units(w->picture.width, scale);
        w->height = in_units(w->picture.height, scale);
        w->unsent = nothing; /* those were pixels of the old size */
        tti_window_changed_all(window);
        /* Labels may need another height in the new width. A menu may have got less than it
         * asked for. */
        if ((error = arrange(window)) != 0)
            return error;
        tti_input_resized(window);
        tti_menu_follow(window);
        /* If they do, only the larger picture is sent, in the next round. After two sizes
         * in a row, a server can ask for both by turns, and the window jumps. */
        if (new_size(w))
            return 0;
    }
    if (w->picture.bits == NULL)
        return 0;
    if (is_help_old(window)) {
        w->explained = tti_input_help(window);
        tti_window_changed(window, bottom_line_rect(w));
    }
    if (!is_empty(w->changed))
        draw(w);
    if (w->seen && !w->blocked && !is_empty(w->unsent)) {
        int sent;
        w->unsent = tti_rect_common(w->unsent,
                                    (tti_rect){0, 0, w->picture.width, w->picture.height});
        sent = is_empty(w->unsent) ? 1 : tti_server->send(window, &w->picture, w->unsent);
        /* An error is said once, too: the next change is a new attempt. */
        if (sent != 0)
            w->unsent = nothing;
        else
            w->blocked = 1;
        return sent < 0 ? sent : 0;
    }
    return 0;
}

int tti_windows_update(void)
{
    tti_input_show_keyboard();
    for (int i = 0; i < TTI_WINDOWS_MOST; i++) {
        if (tti_windows[i].kind != 0 && tti_windows[i].open) {
            int error = update(i);
            if (error != 0)
                return error;
        }
    }
    return 0;
}

int tti_windows_waiting(void)
{
    tti_input_show_keyboard(); /* a question can have been closed */
    for (int i = 0; i < TTI_WINDOWS_MOST; i++) {
        const tti_window *w = &tti_windows[i];
        if (w->kind == 0 || !w->open)
            continue;
        if (w->arrange || new_size(w))
            return 1;
        /* As in update(): if there was no memory for a picture, or it would be too large,
         * nothing can be sent, and to wait for that would never end. */
        if (w->picture.bits == NULL)
            continue;
        if (!is_empty(w->changed) || (w->seen && !w->blocked && !is_empty(w->unsent)) ||
            is_help_old(i))
            return 1;
    }
    return 0;
}

/* Returns the handle of a new window, or an error. */
static int new_window(int kind, int owner, int colours, const char *title)
{
    int window = tti_window_add(kind, owner);
    int item;

    if (window < 0)
        return window;
    item = tti_item_add(TTI_WINDOW, window, -1, title, 1);
    if (item < 0) {
        tti_window_close(window);
        return item;
    }
    tti_text_repair(tti_items[item].text);
    tti_windows[window].item = item;
    tti_windows[window].colours = colours;
    return tti_item_handle(item);
}

int tt_window(const char *title, int colours)
{
    if (tti_server == NULL)
        return TT_ERROR_NOT_STARTED;
    if (!tti_text_acceptable(title, TTI_TITLE_MOST))
        return TT_ERROR_VALUE;
    if (colours == TT_COLOURS_16 || colours == TT_COLOURS_256)
        return TT_ERROR_NOT_SUPPORTED;
    if (colours != TT_COLOURS_2 && colours != TT_COLOURS_FULL)
        return TT_ERROR_VALUE;
    if (colours == TT_COLOURS_FULL && !tti_server->has_colours())
        return TT_ERROR_COLOURS;
    return new_window(TTI_NORMAL, -1, colours, title);
}

/* The place in tti_windows for the handle of any window, or an error. */
static int find_any(int handle)
{
    int item = tti_find(handle);

    if (item < 0)
        return item;
    return tti_items[item].kind == TTI_WINDOW ? tti_items[item].window : TT_ERROR_HANDLE;
}

int tti_window_find(int handle)
{
    int window = find_any(handle);

    return window >= 0 && tti_windows[window].ours ? TT_ERROR_HANDLE : window;
}

static int window_of(int kind, int handle, const char *title)
{
    int owner = tti_window_find(handle);

    if (owner < 0)
        return owner;
    if (!tti_text_acceptable(title, TTI_TITLE_MOST))
        return TT_ERROR_VALUE;
    return new_window(kind, owner, tti_windows[owner].colours, title);
}

int tt_dialog(int window, const char *title) { return window_of(TTI_DIALOG, window, title); }
int tt_tool_window(int window, const char *title) { return window_of(TTI_TOOL, window, title); }

int tt_show(int handle)
{
    int window = find_any(handle);

    if (window < 0)
        return window;
    if (tti_windows[window].open)
        return 0;
    if (tti_windows[window].owner >= 0) {
        if (!tti_windows[tti_windows[window].owner].open)
            return TT_ERROR_VALUE;
        if (tti_windows[window].kind == TTI_DIALOG)
            tti_input_covered(tti_windows[window].owner);
    }
    return tti_window_open(window, nothing);
}

int tt_present(int handle)
{
    int window = tti_window_find(handle);

    if (window < 0)
        return window;
    if (!tti_windows[window].open)
        return TT_ERROR_VALUE;
    /* A dialog in front of it is what the user has to see first. */
    tti_server->present(tti_window_with_keyboard(window), tti_one_copy_token());
    tti_one_copy_token_used();
    return 0;
}

int tt_set_fullscreen(int handle, int on)
{
    int window = tti_window_find(handle);

    if (window < 0)
        return window;
    if (tti_windows[window].kind != TTI_NORMAL)
        return TT_ERROR_HANDLE;
    if (on && !tti_server->has_fullscreen())
        return TT_ERROR_NOT_SUPPORTED;
    if (tti_windows[window].open)
        tti_server->set_fullscreen(window, on != 0);
    else
        tti_windows[window].wants_fullscreen = on != 0;
    return 0;
}

int tt_fullscreen(int handle)
{
    int window = tti_window_find(handle);

    return window < 0 ? window : tti_windows[window].is_fullscreen;
}

int tt_close(int handle)
{
    int window = find_any(handle);

    if (window < 0)
        return window;
    tti_window_close(window);
    return 0;
}
