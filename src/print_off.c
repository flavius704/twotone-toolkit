/* What is there instead of printing when the library was built without it. */
#include "print.h"

#include <stddef.h>

/* No question ever is a print, so nobody calls these. With them, the rest of the library is the
 * same in both cases. */

int tti_print_open(tti_print **print, int window, const char *name, int flags)
{
    (void)print, (void)window, (void)name, (void)flags;
    return TT_ERROR_NOT_SUPPORTED;
}

void tti_print_free(tti_print *print) { (void)print; }

int tti_print_dialog(const tti_print *print)
{
    (void)print;
    return 0;
}

int tti_print_question(const tti_print *print)
{
    (void)print;
    return 0;
}

void tti_print_stop(void) {}

void tti_print_event(tti_print *print, const tt_event *event) { (void)print, (void)event; }

int tti_print_go_on(tti_print *print)
{
    (void)print;
    return 0;
}

const char *tti_print_words(const tti_print *print)
{
    (void)print;
    return NULL;
}

/* ---- What a program calls ---- */

int tt_print(int window, const char *name, int flags)
{
    (void)window, (void)name, (void)flags;
    return TT_ERROR_NOT_SUPPORTED;
}

int tt_paper(int job, tt_paper_info *info)
{
    (void)job, (void)info;
    return TT_ERROR_NOT_SUPPORTED;
}

int tt_set_pages(int job, int count, int current)
{
    (void)job, (void)count, (void)current;
    return TT_ERROR_NOT_SUPPORTED;
}

int tt_page_done(int job)
{
    (void)job;
    return TT_ERROR_NOT_SUPPORTED;
}

int tt_draw_area(int job, int width, int height)
{
    (void)job, (void)width, (void)height;
    return TT_ERROR_NOT_SUPPORTED;
}

int tt_draw_font(int job, const char *name, int size)
{
    (void)job, (void)name, (void)size;
    return TT_ERROR_NOT_SUPPORTED;
}

int tt_draw_colour(int job, int colour)
{
    (void)job, (void)colour;
    return TT_ERROR_NOT_SUPPORTED;
}

int tt_draw_width(int job, const char *text, int length)
{
    (void)job, (void)text, (void)length;
    return TT_ERROR_NOT_SUPPORTED;
}

int tt_draw_fitting(int job, const char *text, int length, int width)
{
    (void)job, (void)text, (void)length, (void)width;
    return TT_ERROR_NOT_SUPPORTED;
}

int tt_draw_text(int job, int x, int y, const char *text, int length)
{
    (void)job, (void)x, (void)y, (void)text, (void)length;
    return TT_ERROR_NOT_SUPPORTED;
}

int tt_draw_line(int job, int x1, int y1, int x2, int y2, int width)
{
    (void)job, (void)x1, (void)y1, (void)x2, (void)y2, (void)width;
    return TT_ERROR_NOT_SUPPORTED;
}

int tt_draw_box(int job, int x, int y, int width, int height, int line)
{
    (void)job, (void)x, (void)y, (void)width, (void)height, (void)line;
    return TT_ERROR_NOT_SUPPORTED;
}

int tt_draw_picture(int job, int x, int y, int width, int height, int format, int pixels_wide,
                    int pixels_high, int stride, const void *pixels)
{
    (void)job, (void)x, (void)y, (void)width, (void)height, (void)format, (void)pixels_wide;
    (void)pixels_high, (void)stride, (void)pixels;
    return TT_ERROR_NOT_SUPPORTED;
}
