/* Lists and tables: rows of text that the user can choose. */
#ifndef TTI_ROWS_H
#define TTI_ROWS_H

#include "item.h"

int tti_rows_are(int item); /* is this item a list or a table? */
/* The least width, or the least height. In a window that opens, their texts count. */
int tti_rows_need(const tti_item *item, int down, int opening);
/* The item has got its place, or its texts are others now. */
void tti_rows_fit(int item);
void tti_rows_draw(tti_picture *picture, int item, int state);

/* The program chooses one, or none with -1. */
void tti_rows_choose(int item, int row);
void tti_rows_set_selected(int item, int row, int selected);
int tti_rows_selected(const tti_item *item, int row);
int tti_rows_is_chosen(const tti_item *item, int row); /* this one, and no other */
void tti_rows_set_multiple(int item, int multiple);
void tti_rows_remove(int item, int row);

/* The user. clicks is 1, 2 or 3. */
void tti_rows_press(int item, int x, int y, int clicks, int modifiers);
/* Chooses the row at this place, unless it is chosen already: a menu for it opens. */
void tti_rows_point(int item, int x, int y);
/* The same for the row where the keyboard is. Returns that row, or -1. */
int tti_rows_point_with_key(int item);
/* The keyboard comes to this item. */
void tti_rows_enter(int item);
int tti_rows_key(int item, int key, int modifiers); /* 1 if it used the key */

/* The place of a row or of a heading in the window. For tests, too. */
tti_rect tti_rows_rect(const tti_item *item, int row);
tti_rect tti_rows_heading(const tti_item *item, int column);

#endif
