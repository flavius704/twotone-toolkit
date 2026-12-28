/* What the user does with pointer and keyboard, and the menus. */
#ifndef TTI_INPUT_H
#define TTI_INPUT_H

#include "window.h"

/* The user wants to close this window. */
void tti_input_close(int window);
/* The window is going away: nothing in it is held or open any more. */
void tti_input_forget(int window);

/* Whatever the pointer holds down counts as let go, and nothing is pressed. */
void tti_input_let_go(void);
/* A dialog is going to open in front of this window: its menu closes, and nothing
 * in it is held any more. */
void tti_input_covered(int window);

/* Opens another page. The program did it, or the user. */
void tti_input_open_page(int pages, int number);
/* The arrow of a scroll bar that the pointer holds down, or TTI_NOWHERE. */
int tti_input_scroll_part(int item);

/* The entries of this menu changed. If it is open, it has to be drawn again,
 * and perhaps needs another size. */
void tti_menu_arrange(int title);
void tti_menu_open_again(void);

/* TTI_PRESSED and so on, for painting an item. */
int tti_input_state(int item);
/* Draws an item again. */
void tti_input_changed(int item);

/* Our own title bar, where the server draws none. */
tti_rect tti_input_title_bar(const tti_window *window);
int tti_input_close_state(const tti_window *window);

/* The same key can be written in several ways: 'a', or 'A' with Shift. This
 * makes them comparable. */
void tti_key_simplify(int *key, int *modifiers);
int tti_key_upper_case(int key);

#endif
