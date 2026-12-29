/* Everything that asks the user something. A question is a dialog of ours, made with the
 * public functions. Its events come here first, and the program only hears the answer. */
#ifndef TTI_ASK_H
#define TTI_ASK_H

#include "twotone.h"

/* An event that is on its way to the program. 1 if it is for the program, perhaps as
 * TT_EVENT_ANSWER now; 0 if it has nothing to do with it. */
int tti_ask_event(tt_event *event);
/* The answers have been heard: those questions close. */
void tti_ask_tidy(void);
/* A window is going away. */
void tti_ask_forget(int window);
/* tt_quit() */
void tti_ask_stop(void);

#endif
