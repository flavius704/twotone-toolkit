/* What each kind of item looks like in each of its states. */
#ifndef TTI_PAINT_H
#define TTI_PAINT_H

#include "picture.h"

enum {
    TTI_PRESSED = 1,  /* or selected */
    TTI_DISABLED = 2,
    TTI_FOCUSED = 4,
    TTI_STOP = 8,
    TTI_OPEN = 16 /* a tab */
};

void tti_paint_button(tti_picture *picture, tti_rect rect, const tti_font *font,
                      const char *text, int state);
/* As many lines as the width of rect demands. */
void tti_paint_label(tti_picture *picture, tti_rect rect, const tti_font *font,
                     const char *text, int centred);
int tti_label_width(const tti_font *font, const char *text, int most);
int tti_label_height(const tti_font *font, const char *text, int width, int centred);
/* The line that separates, in the middle of rect. */
void tti_paint_line(tti_picture *picture, tti_rect rect);

/* What a window shows between its panels. */
void tti_paint_ground(tti_picture *picture, tti_rect rect);
/* rect is all of it, with the shadow. "" is a panel without a title bar. */
void tti_paint_panel(tti_picture *picture, tti_rect rect, const char *title);
/* rect ends where the page starts. Paint the open tab last, after the panel of
 * the page: it covers the line. */
void tti_paint_tab(tti_picture *picture, tti_rect rect, const char *text, int state);

/* A scroll bar: which part of the content is seen. */
typedef struct {
    int offset, seen, all;
} tti_scrolled;
enum { TTI_NOWHERE, TTI_ARROW_UP, TTI_ARROW_DOWN, TTI_ABOVE, TTI_BELOW, TTI_HANDLE };
/* pressed is one of the arrows, or TTI_NOWHERE. */
void tti_paint_scroll_bar(tti_picture *picture, tti_rect rect, tti_scrolled scrolled,
                          int pressed);
tti_rect tti_scroll_handle(tti_rect rect, tti_scrolled scrolled);
int tti_scroll_bar_at(tti_rect rect, tti_scrolled scrolled, int x, int y);
void tti_paint_display(tti_picture *picture, tti_rect rect, const char *text);

/* The bar with its line below. rect.height is the bar without the line. */
void tti_paint_title_bar(tti_picture *picture, tti_rect rect, const char *title,
                         int close_state);
tti_rect tti_title_close_box(tti_rect bar);
void tti_paint_menu_bar(tti_picture *picture, tti_rect rect);
void tti_paint_menu_title(tti_picture *picture, tti_rect rect, const char *text, int state);

/* A menu that is open: rect is the whole of it, with the shadow. */
void tti_paint_menu(tti_picture *picture, tti_rect rect);
void tti_paint_menu_entry(tti_picture *picture, tti_rect rect, const char *text,
                          const char *shortcut, int state);

#endif
