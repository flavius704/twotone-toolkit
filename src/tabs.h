/* The row of tabs above pages, and rows that the user can change: with a cross on each tab, a +
 * behind them, and arrows when there are too many. */
#ifndef TTI_TABS_H
#define TTI_TABS_H

#include "picture.h"

/* What is at a place in the row. A page is a place in tti_items. */
enum { TTI_NO_TAB, TTI_TAB, TTI_TAB_CROSS, TTI_TAB_NEW, TTI_TABS_LEFT, TTI_TABS_RIGHT };

/* How high the row is now; 0 if it is hidden. */
int tti_tabs_height(int pages);
/* The least width that the row needs. */
int tti_tabs_need(int pages);
/* The row has another width, or other tabs: the open one is brought into view if it has just
 * been opened, and no gap stays behind the last one. */
void tti_tabs_fit(int pages);
/* Where a tab is. Only what lies in the room for them can be seen. */
tti_rect tti_tab_rect(int page);
tti_rect tti_tabs_room(int pages);
int tti_tabs_at(int pages, int x, int y, int *page);
/* Moves the row by so many units, or by one tab. */
void tti_tabs_move(int pages, int right);
void tti_tabs_step(int pages, int back);

/* The held part looks pressed. page is of use only for a cross. */
void tti_tabs_draw(tti_picture *picture, int pages, int state, int held, int page);

#endif
