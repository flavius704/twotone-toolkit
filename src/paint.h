/* What each kind of item looks like in each of its states. */
#ifndef TTI_PAINT_H
#define TTI_PAINT_H

#include "picture.h"

enum {
    TTI_PRESSED = 1,  /* or selected */
    TTI_DISABLED = 2,
    TTI_FOCUSED = 4,
    TTI_EMERGENCY = 8
};

void tti_paint_button(tti_picture *picture, tti_rect rect, const tti_font *font,
                      const char *text, int state);
/* Lines end with a line feed. Each is at most TTI_ABOUT_LETTERS long. */
void tti_paint_label(tti_picture *picture, tti_rect rect, const tti_font *font,
                     const char *text);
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
