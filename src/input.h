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
/* The dots come back when the user goes elsewhere: also into a menu. */
void tti_input_hide_password(int window);
/* A dialog is going to open in front of this window: its menu closes, and nothing
 * in it is held any more. */
void tti_input_covered(int window);

/* Opens another page. The program did it, or the user. */
void tti_input_open_page(int pages, int number);
/* The arrow of a scroll bar that the pointer holds down, or TTI_NOWHERE. */
int tti_input_scroll_part(int item);
/* What the pointer holds down in this row of tabs, see tabs.h; and of which page. */
int tti_input_tab_part(int pages, int *page);
/* The keyboard goes to the first item of the open page that can have it. */
void tti_input_enter_page(int pages);
/* This item and all in it are about to be removed. */
void tti_input_remove(int item);

void tti_input_scroll_to(int item, int64_t offset);
tti_rect tti_input_bar_handle(int item); /* the part of the bar that the user drags */
/* The scroll bar of an item, if it has one, and the pointer on it. */
void tti_input_draw_bar(tti_picture *picture, int item);
void tti_input_press_bar(int item, int x, int y);
void tti_input_drag_bar(int item, int x, int y);

/* The user pressed a button or chose from a menu. */
void tti_input_press(int item, int x, int y, int modifiers);
/* The user gave an item another value: the program hears of it. */
void tti_input_user_value(int item, int value);
/* The user changed what is in an item. */
void tti_input_tell_change(int item);
/* An event that names only an item, such as TT_EVENT_SORT. */
void tti_input_tell(int type, int item);
/* Gives an item the keyboard. 0 if it cannot have it now. */
int tti_input_focus(int item);
/* The window has another size: what has the keyboard stays in sight. */
void tti_input_resized(int window);
/* The window can be seen, and the carrier knows it. */
void tti_input_opened(int window);
/* Does the keyboard go to this item? */
int tti_input_has_focus(int item);
/* The server gives this window the keyboard. 0 if it had it already. */
int tti_input_keyboard_came(int window);
/* Before drawing: finds the window where the letters arrive, which can be a question in front
 * of the one that has the keyboard. Only this one shows a cursor. The one that had it before lets
 * its key go and hides its password. */
void tti_input_show_keyboard(void);
/* The program disabled this item, or took its entries away: nobody holds it. */
void tti_input_disabled(int item);
/* The program hides this item. What is in it does not have the focus any more either. */
void tti_input_hidden(int item);
/* Is it in a part that the program hides, or that went away because the window is too narrow? */
int tti_input_is_left_out(int item);
/* The window has lost the title bar that we drew: nobody holds its close box any more. */
void tti_input_title_gone(int window);

/* TTI_PRESSED and so on, for painting an item. */
int tti_input_state(int item);
/* The text that explains what the user is at, or "". */
const char *tti_input_help(int window);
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
