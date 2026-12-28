/* What the user does with pointer and keyboard. */
#ifndef TTI_INPUT_H
#define TTI_INPUT_H

#include "window.h"

/* The user wants to close this window. */
void tti_input_close(int window);

/* Our own title bar, where the server draws none. */
tti_rect tti_input_title_bar(const tti_window *window);
int tti_input_close_state(const tti_window *window);

#endif
