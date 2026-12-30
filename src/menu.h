/* Menus with their submenus, and the open list of a drop-down list. One of them can be open. */
#ifndef TTI_MENU_H
#define TTI_MENU_H

#include "picture.h"

/* The window of what was opened first, or -1. The submenus hang from it. */
int tti_menu_window(void);
/* The window in which this row of a menu, or the list of this drop-down list, can be seen now;
 * or -1. */
int tti_menu_window_of(int item);
/* Is this one of the windows that are open? */
int tti_menu_has_window(int window);
/* Is this open, or selected in the open menu? */
int tti_menu_state(int item);
/* TTI_PRESSED and so on, for a row of the open list. */
int tti_menu_row_state(int row);

/* Opens a menu title or a drop-down list. */
void tti_menu_open(int title, int by_pointer);
/* Opens a context menu at this place in the window. */
void tti_menu_open_at(int context, tti_rect place, int by_pointer);
/* The entry that is selected in the open menu, or -1. */
int tti_menu_selected(void);
/* Opens the first menu of a window, or the first one that starts with this letter.
 * 1 if there is one. */
int tti_menu_open_for(int window, int letter);
void tti_menu_close(void);
/* The window is going away. */
void tti_menu_forget(int window);
/* The title in the menu bar at this place, or -1. */
int tti_menu_title_at(int window, int x, int y);

/* While something is open, it gets everything that the user does. */
void tti_menu_pointer(int window, int what, int x, int y);
void tti_menu_wheel(int down);
void tti_menu_key(int key, int modifiers);

/* The entries of this menu or list changed. If it is open, it has to be drawn again,
 * and perhaps needs another size. */
void tti_menu_arrange(int title);
void tti_menu_open_again(int window);
/* What it hangs from may have moved in this window. */
void tti_menu_follow(int window);

#endif
