#include "window.h"
#include "event.h"
#include "input.h"
#include "item.h"
#include "layout.h"
#include "look.h"
#include "paint.h"
#include "twotone.h"

#include <string.h>

tti_window tti_windows[TTI_WINDOWS_MOST];

static const tti_rect nothing = {0, 0, 0, 0};

static int is_empty(tti_rect rect) { return rect.width <= 0 || rect.height <= 0; }

int tti_window_add(int kind, int owner)
{
    for (int i = 0; i < TTI_WINDOWS_MOST; i++) {
        if (tti_windows[i].kind == 0) {
            memset(&tti_windows[i], 0, sizeof tti_windows[i]);
            tti_windows[i].kind = kind;
            tti_windows[i].owner = owner;
            tti_windows[i].item = -1;
            tti_windows[i].focus = -1;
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

static void arrange(int window)
{
    tti_window *w = &tti_windows[window];
    int width;
    int height;

    w->arrange = 0;
    if (w->kind == TTI_MENU) {
        tti_layout_menu(w->item, &width, &height);
    } else {
        tti_layout_need(w->item, &width, &height);
        add_frame(w, &width, &height);
        tti_layout_place(w->item, tti_window_inside(w));
    }
    if (width != w->least_width || height != w->least_height) {
        w->least_width = width;
        w->least_height = height;
        if (w->open && w->kind != TTI_MENU)
            tti_server->set_least(window, width, height);
    }
    tti_window_changed_all(window);
}

void tti_window_arrange(int window) { tti_windows[window].arrange = 1; }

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

int tti_window_open(int window, tti_rect anchor)
{
    tti_window *w = &tti_windows[window];
    tti_opening opening;
    int error;

    arrange(window);
    opening.kind = w->kind;
    opening.owner = w->owner;
    opening.title = tti_items[w->item].text;
    opening.application = application_of(window);
    opening.width = w->least_width;
    opening.height = w->least_height;
    opening.anchor = anchor;
    w->open = 1; /* first, because the carrier already reports the size */
    error = tti_server->open(window, &opening);
    if (error != 0)
        w->open = 0;
    return error;
}

void tti_window_close(int window)
{
    tti_window *w = &tti_windows[window];

    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (tti_windows[i].kind != 0 && tti_windows[i].owner == window)
            tti_window_close(i);
    tti_input_forget(window);
    if (w->open)
        tti_server->close(window);
    if (w->kind != TTI_MENU && w->item >= 0) {
        tti_events_forget(tti_item_handle(w->item));
        tti_items_forget(window);
    }
    tti_picture_free(&w->picture);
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

void tti_window_own_title(int window, int on)
{
    if (tti_windows[window].own_title == on)
        return;
    tti_windows[window].own_title = on;
    arrange(window); /* at once: the first size is being decided right now */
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

static void draw_item(tti_picture *picture, const tti_item *item, int state)
{
    char shortcut[TTI_SHORTCUT_SIZE];

    switch (item->kind) {
    case TTI_BUTTON:
        tti_paint_button(picture, item->rect, item->font, item->text, state);
        break;
    case TTI_DISPLAY: tti_paint_display(picture, item->rect, item->text); break;
    case TTI_LABEL: tti_paint_label(picture, item->rect, item->font, item->text); break;
    case TTI_MENU_TITLE: tti_paint_menu_title(picture, item->rect, item->text, state); break;
    case TTI_MENU_ENTRY:
        tti_shortcut_text(item, shortcut);
        tti_paint_menu_entry(picture, item->rect, item->text, shortcut, state);
        break;
    default: break;
    }
}

/* The window's items, or the entries of an open menu, as far as they changed. */
static void draw_items(tti_window *w)
{
    int item = w->kind == TTI_MENU ? tti_items[w->item].first : tti_item_after(w->item);

    while (item >= 0) {
        const tti_item *it = &tti_items[item];
        tti_rect reach = tti_rect_grown(it->rect, TTI_REACH);
        int wanted = w->kind == TTI_MENU || it->kind != TTI_MENU_ENTRY;
        if (wanted && !is_empty(tti_rect_common(reach, w->changed)))
            draw_item(&w->picture, it, tti_input_state(item));
        item = w->kind == TTI_MENU ? it->next : tti_item_after(item);
    }
}

static void draw(tti_window *w)
{
    tti_picture *picture = &w->picture;

    tti_picture_clip(picture, w->changed);
    tti_fill(picture, w->changed, TTI_PAPER);
    if (w->kind == TTI_MENU) {
        tti_paint_menu(picture, (tti_rect){0, 0, w->width, w->height});
    } else {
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
    }
    draw_items(w);
    w->unsent = tti_rect_around(w->unsent, picture->clip);
    w->changed = nothing;
}

static int new_size(const tti_window *w)
{
    return w->wanted_scale != 0 &&
           (w->wanted_width != w->picture.width || w->wanted_height != w->picture.height ||
            w->wanted_scale != w->picture.scale);
}

static int update(int window)
{
    tti_window *w = &tti_windows[window];

    if (w->arrange) {
        int width = w->least_width;
        int height = w->least_height;
        arrange(window);
        if (w->kind == TTI_MENU && (w->least_width != width || w->least_height != height)) {
            tti_menu_open_again(); /* and is drawn in the next round */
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
        /* The last row and column may be cut, but are never left blank. */
        w->width = (w->picture.width + scale - 1) / scale;
        w->height = (w->picture.height + scale - 1) / scale;
        w->unsent = nothing; /* those were pixels of the old size */
        if (w->kind != TTI_MENU)
            tti_layout_place(w->item, tti_window_inside(w));
        tti_window_changed_all(window);
    }
    if (w->picture.bits == NULL)
        return 0;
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
    for (int i = 0; i < TTI_WINDOWS_MOST; i++) {
        const tti_window *w = &tti_windows[i];
        if (w->kind == 0 || !w->open)
            continue;
        if (w->arrange || new_size(w) || (w->picture.bits != NULL && !is_empty(w->changed)) ||
            (w->seen && !w->blocked && !is_empty(w->unsent)))
            return 1;
    }
    return 0;
}

int tt_window(const char *title, int colours)
{
    int window;
    int item;

    if (tti_server == NULL)
        return TT_ERROR_NOT_STARTED;
    if (!tti_text_acceptable(title, TTI_TITLE_MOST))
        return TT_ERROR_VALUE;
    if (colours == TT_COLOURS_16 || colours == TT_COLOURS_256 || colours == TT_COLOURS_FULL)
        return TT_ERROR_NOT_SUPPORTED;
    if (colours != TT_COLOURS_2)
        return TT_ERROR_VALUE;
    window = tti_window_add(TTI_NORMAL, -1);
    if (window < 0)
        return window;
    item = tti_item_add(TTI_WINDOW, window, -1, title);
    if (item < 0) {
        tti_window_close(window);
        return item;
    }
    tti_text_repair(tti_items[item].text);
    tti_windows[window].item = item;
    return tti_item_handle(item);
}

/* The place in tti_windows for the handle of any window, or an error. */
static int find_any(int handle)
{
    int item;

    if (tti_server == NULL)
        return TT_ERROR_NOT_STARTED;
    item = tti_item_find(handle);
    if (item < 0)
        return item;
    return tti_items[item].kind == TTI_WINDOW ? tti_items[item].window : TT_ERROR_HANDLE;
}

int tti_window_find(int handle)
{
    int window = find_any(handle);

    return window >= 0 && tti_windows[window].kind != TTI_NORMAL ? TT_ERROR_HANDLE : window;
}

int tt_show(int handle)
{
    int window = find_any(handle);

    if (window < 0)
        return window;
    if (tti_windows[window].open)
        return 0;
    return tti_window_open(window, nothing);
}

int tt_close(int handle)
{
    int window = find_any(handle);

    if (window < 0)
        return window;
    tti_window_close(window);
    return 0;
}
