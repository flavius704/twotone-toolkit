/* Where each item goes: rows and grids, never fixed positions.
 *
 * All cells of a grid have the same size, so the widest and the highest item
 * decide for all. In a window, items and grids stand below each other; when
 * the window is larger than needed, the grids share the rest. */
#ifndef TTI_LAYOUT_H
#define TTI_LAYOUT_H

#include "item.h"

/* The least size of what is inside a window, with the menu bar. */
void tti_layout_need(int window_item, int *width, int *height);
/* Gives every item its rectangle. Call tti_layout_need() first. */
void tti_layout_place(int window_item, tti_rect inside);
/* The size of a menu when it is open. Places its entries. */
void tti_layout_menu(int menu, int *width, int *height);

int tti_layout_has_menus(int window_item);

enum { TTI_SHORTCUT_SIZE = 48 };
/* What a menu shows for the key of an item, such as "Ctrl+Q". */
void tti_shortcut_text(const tti_item *item, char *text);

#endif
