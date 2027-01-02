/* Calls everything in a random order: right and wrong handles, numbers and
 * texts, and invents clicks, keys and sizes. monkey.py adds real ones from
 * outside. Nothing may crash, hang, or return something unheard of.
 * Usage: random_program SEED SECONDS */
#include "input.h"
#include "item.h"
#include "random.h"
#include "redraw.h"
#include "twotone.h"
#include "window.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

enum { HANDLES = 200 };

static int handles[HANDLES]; /* some of them stale by now */
static char long_text[TTI_TEXT_MOST + 2];

static char copied[200];

static int below(int most) { return next_number() % most; }

static int any_number(void)
{
    static const int odd[] = {INT_MIN, INT_MAX, -1, 0, 1, 64, 65, 65536, -65536, 0x110001};

    return below(3) == 0 ? odd[below(10)] : below(20) - 5;
}

static int any_handle(void)
{
    return below(20) == 0 ? any_number() ^ below(3) * 65536 : handles[below(HANDLES)];
}

/* Mostly a window that there is. Among all the handles there are so few of them that by chance
 * alone, hardly any question would ever be asked. */
static int any_window(void)
{
    int window = below(TTI_WINDOWS_MOST);

    for (int i = 0; i < TTI_WINDOWS_MOST && below(20) > 0; i++) {
        if (tti_windows[window].kind != 0 && tti_windows[window].open)
            return tti_item_handle(tti_windows[window].item);
        window = (window + 1) % TTI_WINDOWS_MOST;
    }
    return any_handle();
}

static const char *any_text(void)
{
    static const char *const texts[] = {
        "", "1", "OK", "+/-", "Žvirblis", "A rather long label for a button", "\xFF\xC4",
        "\xF0\x9F\x98\x80", "a\nb\n\nc", "-123456789012.5", "\xE2\x86\x90", "\xE2\x86"};

    if (below(500) == 0)
        return below(2) ? NULL : long_text;
    /* Rare, because such a window is huge and takes all the time. */
    return below(3000) == 0 ? long_text + 1 : texts[below(12)];
}

static int own_file = -1;

static void check(int result)
{
    if (result < TT_ERROR_COLOURS || result == TT_ERROR_NOT_STARTED || result == TT_ERROR_SYSTEM) {
        fprintf(stderr, "unexpected: %s (%d)\n", tt_error_text(result), result);
        exit(3);
    }
}

static void keep(int handle)
{
    check(handle);
    if (handle > 0)
        handles[below(HANDLES)] = handle;
}

static void close_all(void)
{
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (tti_windows[i].kind != 0 && tti_windows[i].item >= 0)
            tt_close(tti_item_handle(tti_windows[i].item));
}

static int any_entry(void) { return below(9) ? below(5) : any_number(); }

static void set_any_order(void)
{
    int item = any_handle();
    int count = tt_count(item);
    int order[50];

    for (int i = 0; i < 50; i++)
        order[i] = below(20) ? i : below(50);
    for (int i = 0; i + 1 < count && count <= 50; i += 2) {
        order[i] = i + 1;
        order[i + 1] = i;
    }
    if (count <= 50)
        check(tt_set_order(item, below(9) ? order : NULL, below(9) ? count : below(50)));
}

/* The numbers can be nonsense, but a program has to have the bytes that it promises. */
static void set_any_picture(void)
{
    static uint32_t pixels[100 * 100];
    int width = below(5) ? 1 + below(100) : any_number();
    int height = below(5) ? 1 + below(100) : any_number();
    int format = below(9) ? 1 + below(3) : any_number();
    int is_small = width <= 100 && height <= 100;

    pixels[below(100 * 100)] = (uint32_t)next_number() << 15 ^ (uint32_t)next_number();
    check(tt_set_picture(any_handle(), format, width, height, is_small ? 400 : -1,
                         below(9) ? pixels : NULL));
    if (below(5) == 0)
        check(tt_set_icon(width, height, is_small ? 400 : -1, below(9) ? pixels : NULL));
    if (below(5) == 0)
        check(tt_copy_picture(format, width, height, is_small ? 400 : -1,
                              below(9) ? pixels : NULL));
    if (below(5) == 0)
        check(tt_copy_text(any_text()));
    if (below(5) == 0)
        check(tt_offer_picture());
    (void)tt_compare_names(any_text(), any_text());
}

/* This stands before the one of the system, also for the library: what a random user calls
 * "New folder" shall not be made anywhere. */
int mkdir(const char *path, mode_t mode)
{
    (void)path;
    (void)mode;
    errno = EACCES;
    return -1;
}

/* And no file of anybody is replaced by what is printed: neither the first step of that is
 * possible, nor the last. */
int open(const char *path, int flags, ...)
{
    va_list more;
    mode_t mode = 0;

    if (flags & O_CREAT) {
        va_start(more, flags);
        mode = (mode_t)va_arg(more, int);
        va_end(more);
        if (strstr(path, ".part") != NULL) {
            errno = EACCES;
            return -1;
        }
    }
    return openat(AT_FDCWD, path, flags, mode);
}

int rename(const char *from, const char *to)
{
    (void)from;
    (void)to;
    errno = EACCES;
    return -1;
}

/* Folders are really read, but only near this one: something that is mounted can be the
 * disk of another computer, and that one shall not work for us. */
static int any_file_chooser(void)
{
    static const char *const starts[] = {NULL, "", "/usr/", "/usr/include/stdio.h", "name",
                                         "/nowhere/", "/", "some/where"};
    static const char *const filters[] = {NULL, "", "C (*.h *.c)\nAll (*)", "(((", "\n\n", ")*("};
    int question = tt_ask_file(any_window(), below(9) ? 1 + below(3) : any_number(), any_text(),
                               starts[below(8)], filters[below(6)]);

    for (int i = question > 0 ? tti_item_find(question) : -1; i >= 0; i = tti_item_after(i))
        if (tti_items[i].kind == TTI_LIST)
            while (tt_count(tti_item_handle(i)) > 2)
                check(tt_remove(tti_item_handle(i), 2));
    return question;
}

/* Not too often: each time, a thread looks at all fonts. */
static int any_font_chooser(void)
{
    static const char *const names[] = {"", "sans", "exact:", "exact:DejaVu Sans:Book", "exact::",
                                        ":bold", "exact:a:b:c", "\xFF"};

    return tt_ask_font(any_window(), any_text(), below(9) ? names[below(8)] : any_text(),
                       below(9) ? 8 + below(193) : any_number(),
                       below(9) ? below(2) : any_number());
}

static int64_t any_place(void) { return below(4) ? below(3000) : any_number(); }

static void replace_any(void)
{
    tt_range ranges[3];

    for (int i = 0; i < 3; i++) {
        ranges[i].from = any_place();
        ranges[i].to = below(5) ? ranges[i].from + below(9) : any_place();
    }
    check(tt_replace(any_handle(), below(9) ? ranges : NULL, below(9) ? below(4) : any_number(),
                     any_text()));
}

/* Things that are drawn on a page, or at the wrong time. */
static void draw_something(int on)
{
    static const uint32_t pixels[400];

    switch (below(8)) {
    case 0: check(tt_draw_area(on, below(9) ? below(1000) : any_number(), any_number())); break;
    case 1: check(tt_draw_font(on, below(4) ? "" : below(4) ? "sans" : any_text(),
                               below(9) ? below(300) : any_number())); break;
    case 2: check(tt_draw_colour(on, any_number())); break;
    case 3: check(tt_draw_text(on, any_number(), any_number(), any_text(), below(9) - 1)); break;
    case 4: check(tt_draw_width(on, any_text(), -1)); break;
    case 5: check(tt_draw_line(on, any_number(), any_number(), any_number(), any_number(),
                               any_number())); break;
    case 6: check(tt_draw_box(on, any_number(), any_number(), any_number(), any_number(),
                              any_number())); break;
    default:
        check(tt_draw_picture(on, any_number(), any_number(), any_number(), any_number(),
                              below(5), below(21), below(21), 80, below(9) ? pixels : NULL));
        check(tt_draw_fitting(on, any_text(), -1, any_number()));
        break;
    }
}

static long pages;

/* With printers of tests/bad_helper.sh, good ones and bad ones. */
static int start_print(void)
{
    static const char *const kinds[] = {"office", "office", "office", "two",  "two",   "busy",
                                        "mute",   "ends",   "noise",  "liar", "silent"};

    setenv("BAD_HELPER", kinds[below(sizeof kinds / sizeof *kinds)], 1);
    return tt_print(any_window(), any_text(), below(9) == 0 ? 2 : below(2));
}

static void answer_print(const tt_event *event)
{
    tt_paper_info paper;

    if (event->type == TT_EVENT_PAPER) {
        check(tt_paper(event->item, below(9) ? &paper : NULL));
        check(tt_set_pages(event->item, below(5) - 1, 0));
    } else if (event->type == TT_EVENT_PAGE) {
        pages++;
        for (int i = below(6); i > 0; i--)
            draw_something(event->item);
        if (event->value > 9)
            check(tt_set_pages(event->item, 9, 0));
        if (below(20))
            check(tt_page_done(event->item));
    }
}

/* By chance, nobody would ever get through all the tabs of the window for printing: another tab,
 * and something is done to one thing on it. */
static void use_a_tab(void)
{
    static const uint32_t keys[] = {' ', TT_KEY_LEFT, TT_KEY_RIGHT, TT_KEY_DOWN, TT_KEY_ENTER, '7'};

    for (int window = 0; window < TTI_WINDOWS_MOST; window++) {
        int chosen = 0, count = 0;
        tti_rect place;
        if (tti_windows[window].kind == 0 || !tti_windows[window].open)
            continue;
        for (int i = tti_windows[window].item; i >= 0; i = tti_item_after(i)) {
            if (tti_items[i].kind == TTI_PAGES)
                check(tt_set_value(tti_item_handle(i), below(5)));
            if (tti_items[i].view.width > 0 && below(++count) == 0)
                chosen = i;
        }
        if (count == 0)
            continue;
        place = tti_items[chosen].view;
        tti_pointer(window, TTI_PRESS, place.x + 3, place.y + 3, 0);
        tti_pointer(window, TTI_RELEASE, place.x + 3, place.y + 3, 0);
        for (int i = below(4); i > 0; i--)
            tti_key(window, 1, 50, keys[below(6)], below(5) ? 0 : TT_CTRL, "7", 0);
    }
}

/* Only by chance, no print would ever get as far as its first page: somebody has to press the
 * button for the file, and then accept the name that is proposed. */
static void go_on_printing(void)
{
    char text[40];

    for (int window = 0; window < TTI_WINDOWS_MOST; window++) {
        if (tti_windows[window].kind == 0 || !tti_windows[window].open)
            continue;
        for (int i = tti_windows[window].item; i >= 0; i = tti_item_after(i)) {
            const tti_item *it = &tti_items[i];
            if (it->kind != TTI_BUTTON || tt_text(tti_item_handle(i), text, sizeof text) < 0)
                continue;
            if (strcmp(text, "Save...") == 0 || strcmp(text, "Print") == 0) {
                tti_pointer(window, TTI_PRESS, it->rect.x + 3, it->rect.y + 3, 0);
                tti_pointer(window, TTI_RELEASE, it->rect.x + 3, it->rect.y + 3, 0);
                break;
            }
            if (strcmp(text, "Save") == 0) {
                tti_key(window, 1, 50, TT_KEY_ENTER, 0, "", 0);
                tti_key(window, 0, 50, TT_KEY_ENTER, 0, "", 0);
                break;
            }
        }
    }
}

/* What texts and documents need. */
static void call_for_documents(void)
{
    tt_text_info info;

    switch (below(24)) {
    case 20:
        if (below(4) == 0)
            keep(start_print());
        break;
    case 21: draw_something(any_handle()); break;
    case 22: check(tt_set_pages(any_handle(), any_number(), any_number())); break;
    case 23: check(tt_page_done(any_handle())); break;
    case 0: check(tt_text_state(any_handle(), below(9) ? &info : NULL)); break;
    case 1: check(tt_text_part(any_handle(), any_place(), copied, below(200))); break;
    case 2: check(tt_select(any_handle(), any_place(), any_place())); break;
    case 3: check(tt_go_to_line(any_handle(), any_place())); break;
    case 4: replace_any(); break;
    case 5:
    case 6:
    case 7: check(tt_edit(any_handle(), below(9) ? below(10) : any_number())); break;
    case 8: check(tt_set_saved(any_handle())); break;
    case 9: check(tt_set_wrap(any_handle(), below(3))); break;
    case 10: check(tt_set_line_ending(any_handle(), below(4))); break;
    case 11: check(tt_set_line_height(any_handle(), below(3) ? below(60) : any_number())); break;
    case 12: keep(tt_submenu(any_handle(), any_text())); break;
    case 13: if (below(4) == 0) keep(tt_tool_window(any_handle(), any_text())); break;
    case 14:
    case 15: check(tt_set_tabs(any_handle(), below(9))); break;
    case 16: check(tt_remove_page(any_handle())); break;
    default: keep(tt_page(any_handle(), any_text())); break;
    }
}

static void call_something(void)
{
    int descriptors[4];

    if (below(6) == 0) {
        call_for_documents();
        return;
    }
    switch (below(100)) {
    case 0: keep(tt_window(any_text(), below(20) ? 2 * below(2) : any_number())); break;
    case 1: if (below(8) == 0) check(tt_close(any_handle())); break;
    case 2:
        check(tt_show(any_handle()));
        if (below(4) == 0)
            check(below(2) ? tt_set_fullscreen(any_window(), below(3))
                           : tt_fullscreen(any_handle()));
        break;
    case 3: keep(tt_grid(any_handle(), below(5) ? 1 + below(6) : any_number())); break;
    case 4:
    case 5:
    case 6: keep(tt_button(any_handle(), any_text())); break;
    case 7: keep(tt_display(any_handle(), any_text())); break;
    case 8: keep(tt_menu(any_handle(), any_text())); break;
    case 9:
    case 10: keep(tt_menu_item(any_handle(), any_text())); break;
    case 11: check(tt_span(any_handle(), any_number(), any_number())); break;
    case 12:
    case 13: check(tt_set_text(any_handle(), any_text())); break;
    case 14:
    case 15: check(tt_set_enabled(any_handle(), below(4))); break;
    case 16:
        check(tt_set_stop(any_handle(), below(3) - 1));
        check(tt_set_symbol(any_handle(), below(5), below(4)));
        check(tt_set_colours(any_handle(), below(9) ? below(1 << 24) : any_number(),
                             below(9) ? below(1 << 24) : any_number()));
        break;
    case 17: check(tt_set_key(any_handle(), below(4) ? 32 + below(100) : any_number(),
                              below(4) ? below(8) : any_number())); break;
    case 18: check(tt_set_font(any_handle(), any_text(), below(2) ? 32 : any_number())); break;
    case 19: if (below(5) == 0) keep(tt_about(any_handle(), any_text(), any_text(), any_text()));
             break;
    case 20: check(tt_wake()); break;
    case 21: check(tt_unwatch(any_number())); break;
    case 22: check(tt_descriptors(descriptors, below(5))); break;
    case 23: check(tt_set_application(any_text())); break;
    case 24:
    case 25: keep(tt_label(any_handle(), any_text())); break;
    case 26: keep(tt_panel(any_handle(), any_text())); break;
    case 27: keep(tt_scroll(any_handle(), any_text())); break;
    case 28: keep(tt_pages(any_handle())); break;
    case 29:
    case 30: keep(tt_page(any_handle(), any_text())); break;
    case 31: check(tt_weight(any_handle(), below(4), below(4))); break;
    case 32: check(tt_set_size(any_handle(), below(300), below(3) ? below(300) : any_number()));
             break;
    case 33: check(tt_set_value(any_handle(), below(5) ? below(5) : any_number())); break;
    case 34: check(tt_value(any_handle(), below(9) ? descriptors : NULL)); break;
    case 35: keep(tt_dialog(any_handle(), any_text())); break;
    case 36: keep(tt_check(any_handle(), any_text())); break;
    case 37: keep(tt_options(any_handle(), below(5) ? 1 + below(4) : any_number())); break;
    case 38:
    case 39: keep(tt_dropdown(any_handle())); break;
    case 40: keep(tt_slider(any_handle())); break;
    case 41: keep(tt_progress(any_handle())); break;
    case 42:
    case 43:
    case 44:
    case 45: check(tt_add(any_handle(), any_text())); break;
    case 46: check(tt_clear(any_handle())); break;
    case 47: check(tt_set_entry_enabled(any_handle(), below(5) ? below(5) : any_number(),
                                        below(2))); break;
    case 48: check(tt_set_range(any_handle(), below(2) ? 0 : any_number(), any_number(),
                                below(3) ? 1 + below(5) : any_number())); break;
    case 49: /* a list that needs its scroll bar */
        descriptors[0] = any_handle();
        for (int i = 0; i < 30; i++)
            check(tt_add(descriptors[0], any_text()));
        break;
    case 50:
    case 51: keep(tt_field(any_handle(), any_text())); break;
    case 52: keep(tt_password(any_handle())); break;
    case 53:
        keep(tt_area(any_handle(), any_text()));
        break;
    case 54:
        /* The end of this program itself, with zeros and everything else in it, or a wrong
         * descriptor. */
        lseek(own_file, -below(200000), SEEK_END);
        check(tt_read_text(any_handle(), below(9) ? own_file : -1));
        break;
    case 55:
    case 56: keep(tt_number(any_handle(), below(4) ? below(4) : any_number())); break;
    case 57: check(tt_text(any_handle(), copied, below(5) ? below(200) : any_number() % 200));
             break;
    case 58: check(tt_set_read_only(any_handle(), below(4) == 0)); break;
    case 59: check(tt_set_valid(any_handle(), below(2))); break;
    case 60:
        check(below(3) == 0   ? tt_set_unit(any_handle(), any_text())
              : below(2) == 0 ? tt_set_number_buttons(any_handle(), below(2))
                              : tt_set_hint(any_handle(), any_text()));
        break;
    case 61: check(tt_set_focus(any_handle())); break;
    case 62:
    case 63: keep(tt_list(any_handle())); break;
    case 64:
    case 65: keep(tt_table(any_handle(), below(5) ? 1 + below(5) : any_number())); break;
    case 66: keep(tt_log(any_handle(), below(5) ? 1 + below(9) : any_number())); break;
    case 67:
    case 68: keep(tt_picture(any_handle())); break;
    case 69:
    case 70: check(tt_set_cell(any_handle(), any_entry(), any_entry(), any_text())); break;
    case 71: check(tt_cell(any_handle(), any_entry(), any_entry(), copied, below(200))); break;
    case 72:
    case 73: check(tt_set_column(any_handle(), any_entry(), any_text(),
                                 below(5) ? 1 << below(4) | below(2) : any_number())); break;
    case 74: check(tt_sort(any_handle(), below(5) ? below(6) - 1 : any_number(), below(2))); break;
    case 75: check(tt_sorted(any_handle(), below(9) ? descriptors : NULL) >= -1
                       ? 0 : TT_ERROR_HANDLE); break;
    case 76: set_any_order(); break;
    case 77:
    case 78: check(tt_set_multiple(any_handle(), below(3))); break;
    case 79: check(tt_set_selected(any_handle(), any_entry(), below(2))); break;
    case 80: check(tt_selected(any_handle(), any_entry())); break;
    case 81: check(tt_remove(any_handle(), any_entry())); break;
    case 82: check(tt_count(any_handle())); break;
    case 83: check(below(2) ? tt_set_tag(any_handle(), any_entry(), any_number())
                            : tt_tag(any_handle(), any_entry(), below(9) ? descriptors : NULL));
             break;
    case 84:
        set_any_picture();
        check(tt_set_pointer(any_handle(), below(4)));
        break;
    case 86: keep(tt_context_menu(any_handle())); break;
    case 87:
        check(below(2) ? tt_set_help(any_handle(), any_text())
                       : tt_set_status(any_handle(), any_text(), any_text()));
        break;
    case 88:
        check(below(2) ? tt_set_optional(any_handle(), below(3))
                       : tt_set_shown(any_handle(), below(3)));
        break;
    case 89:
        check(below(2) ? tt_set_entry_heading(any_handle(), any_entry(), below(2))
              : below(2) ? tt_set_entry_line(any_handle(), any_entry(), below(2))
                         : tt_set_entry_item(any_handle(), any_entry(), any_handle()));
        break;
    case 90: check(tt_set_careful(any_handle(), below(2))); break;
    case 91: keep(tt_line(any_handle())); break;
    case 92: keep(tt_menu_item(any_handle(), any_text())); break;
    case 93: check(tt_set_text(any_handle(), any_text())); break;
    case 94:
        if (below(5) == 0)
            keep(tt_ask(any_window(), any_text(), any_text(), any_text(),
                        below(2) ? any_text() : NULL, below(2) ? any_text() : NULL));
        break;
    case 95:
        if (below(5) == 0)
            keep(tt_ask_line(any_window(), any_text(), any_text()));
        break;
    case 96:
    case 97:
        if (below(5) == 0)
            keep(below(2) ? any_file_chooser() : any_font_chooser());
        break;
    case 98: check(tt_answer(any_handle(), copied, below(200))); break;
    case 99: check(tt_add_place(below(2) ? "/usr/share" : any_text())); break;
    case 85:
        check(below(2) ? tt_picture_size(any_handle(), descriptors,
                                         below(9) ? descriptors + 1 : NULL)
                       : tt_window_size(any_handle(), descriptors,
                                        below(9) ? descriptors + 1 : NULL));
        break;
    default: break;
    }
}

/* As a carrier would report it, for a window that is open. */
static void invent_input(void)
{
    static const char *const typed[] = {"",         "",          "a",        "7", "\n",
                                        "\xC4\x8D", "two words", "\xFF\x80"};
    static const int keys[] = {TT_KEY_TAB, TT_KEY_ENTER, TT_KEY_ESCAPE, TT_KEY_LEFT, TT_KEY_UP,
                               TT_KEY_DOWN, TT_KEY_RIGHT, ' ', TT_KEY_F1 + 9, TTI_KEY_ALT,
                               TT_KEY_PAGE_UP, TT_KEY_PAGE_DOWN, TT_KEY_HOME, TT_KEY_END};
    int window = below(TTI_WINDOWS_MOST);
    const tti_window *w = &tti_windows[window];

    for (int i = 0; i < TTI_WINDOWS_MOST && !w->open; i++) {
        window = (window + 1) % TTI_WINDOWS_MOST;
        w = &tti_windows[window];
    }
    if (!w->open)
        return;
    tti_modifiers(below(3) ? 0 : below(8));
    switch (below(9)) {
    case 8: tti_right(window, below(w->wanted_width + 1), below(w->wanted_height + 1), 0); break;
    case 7: tti_middle(window, below(w->wanted_width + 1), below(w->wanted_height + 1), 0); break;
    case 6:
        tti_wheel(window, below(w->wanted_width + 1), below(w->wanted_height + 1),
                  below(2) ? below(200) - 100 : any_number(), 0);
        break;
    case 0:
    case 1:
        tti_pointer(window, 1 + below(4), below(w->wanted_width + 20) - 10,
                    below(w->wanted_height + 20) - 10, 0);
        break;
    case 2: tti_pointer(window, 1 + below(4), any_number(), any_number(), 0); break;
    case 3:
    case 4:
        tti_key(window, below(3), below(5), below(3) ? keys[below(14)] : 32 + below(100),
                below(3) ? 0 : below(8), typed[below(8)], 0);
        break;
    default:
        if (below(20) == 0)
            tti_keyboard_left(window);
        if (below(9) == 0 && w->kind != TTI_MENU)
            tti_window_fullscreen(window, below(2));
        break;
    }
}

/* With handle_abort=1 the sanitizer then says where the program was. */
static void on_alarm(int number)
{
    (void)number;
    abort();
}

/* Another number when the server has named another size for a window. */
static long named_sizes(void)
{
    long sum = 0;

    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (tti_windows[i].kind != 0 && tti_windows[i].open)
            sum += tti_windows[i].wanted_width * 10007L + tti_windows[i].wanted_height;
    return sum;
}

int main(int count, char **arguments)
{
    static const char *const schemes[] = {"", "white on black", "green on black", "nonsense"};
    time_t end;
    tt_event event;
    long calls = 0;
    long events = 0;
    int is_wayland = getenv("TEST_WAYLAND") != NULL;
    int result;

    if (count != 3)
        return 2;
    setenv("HOME", "/usr/include", 1);
    setenv("XDG_CONFIG_HOME", "/usr/include", 1); /* never the settings of the user */
    random_state = (unsigned)atoi(arguments[1]);
    setenv("TT_COLOURS", schemes[below(4)], 1);
    memset(long_text, 'W', sizeof long_text - 1);
    end = time(NULL) + atoi(arguments[2]);
    own_file = open(arguments[0], O_RDONLY);
    signal(SIGALRM, on_alarm);
    result = tt_init(TT_API_1);
    if (result != 0 || own_file < 0)
        return 1;
    while (time(NULL) < end) {
        long sizes;
        int is_jumping = 0;

        alarm(60); /* a tt_wait() that never returns, or events without end */
        for (int i = below(30); i > 0; i--, calls++)
            call_something();
        if (below(3) == 0)
            invent_input();
        if (below(10) == 0)
            use_a_tab();
        if (below(20) == 0)
            go_on_printing();
        /* Sway can ask for two sizes of a window by turns, for ever, if drawing takes longer than
         * it waits (docs/known-limits.md), and each can bring events. A program goes on
         * meanwhile, and so does this one. X does not do that. All other rows without end are
         * faults of ours, and the alarm ends them. */
        sizes = named_sizes();
        for (int i = 0; i < 20 || !is_jumping; i++) {
            result = tt_wait(&event, below(4) == 0 ? 2 : 0);
            if (result <= 0)
                break;
            is_jumping |= is_wayland && named_sizes() != sizes;
            events++;
            if (event.type == TT_EVENT_ANSWER)
                check(tt_answer(event.item, copied, below(200)));
            answer_print(&event);
            if (event.type == TT_EVENT_CLOSE)
                check(tt_close(event.window));
        }
        check(result);
        /* With events left, some of what they change is not drawn yet. */
        if (result == 0 && below(8) == 0)
            if (!is_drawn_completely())
                exit(4);
        /* Many windows cost much time and find little. All of them, not only
         * those whose handles we still know. */
        if (below(150) == 0)
            close_all();
        if (below(3000) == 0) {
            tt_quit();
            if (tt_init(TT_API_1) != 0)
                return 1;
        }
    }
    tt_quit();
    printf("%ld calls, %ld events, %ld pages\n", calls, events, pages);
    return 0;
}
