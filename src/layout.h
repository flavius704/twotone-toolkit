/* Where each item goes: rows and grids, never fixed positions.
 *
 * All cells of a grid have the same size, so the widest and the highest item
 * decide for all, unless its items have weights. In a window or a panel, items
 * stand below each other. What is left over goes to those with a weight. */
#ifndef TTI_LAYOUT_H
#define TTI_LAYOUT_H

#include "item.h"

/* The least size of what is inside a window, with the menu bar. The height is the
 * one for this width: labels need more lines in a narrow window, and optional items may
 * be there only in a wide one. A comfortable size does not make labels as narrow as they
 * can be. 0, or an error. */
int tti_layout_need(int window_item, int inside_width, int comfortable, int *width, int *height);
/* Gives every item its rectangle. Call tti_layout_need() first. 0, or an error. */
int tti_layout_place(int window_item, tti_rect inside);
/* What is inside the frame of a panel, a scrolled area or pages. */
tti_rect tti_layout_inside(const tti_item *item);
/* Pages that have no frame, because they are all that the window holds. */
int tti_layout_fills_window(const tti_item *pages);
tti_rect tti_layout_scroll_bar(const tti_item *item);
tti_rect tti_layout_bar_below(const tti_item *item);
/* How thick the frame of a text area, a log, a list, a table or a picture is: it can be 0. */
int tti_layout_frame(const tti_item *item);
/* A picture that is all there is to be seen in a window in fullscreen. */
int tti_layout_fills_screen(const tti_item *item);
/* What is inside of that frame, without the scroll bar. */
tti_rect tti_layout_body(const tti_item *item);
/* What the item on a picture covers of it, with the paper around it. Empty if there is none. */
tti_rect tti_layout_over(const tti_item *picture);
/* One of several options. */
tti_rect tti_layout_option(const tti_item *item, int number);
/* In the window of the open list: the rows that can be seen, and one of them. */
tti_rect tti_layout_popup(const tti_item *list);
tti_rect tti_layout_row(const tti_item *list, int number);
/* 1 if a window holds nothing but panels: then dots are seen between them. */
int tti_layout_on_ground(int window_item);
/* The size that a menu or a drop-down list wants to have when it is open. Places the entries,
 * in the width that was given to it, or 0 if that is not known yet. */
void tti_layout_menu(int menu, int given, int *width, int *height);
/* How far the texts of a menu stand to the right: there may be ticks before them. */
int tti_layout_menu_indent(int menu);

int tti_layout_has_menus(int window_item);

enum { TTI_SHORTCUT_SIZE = 48 };
/* What a menu shows for the key of an item, such as "Ctrl+Q". */
void tti_shortcut_text(const tti_item *item, char *text);

#endif
