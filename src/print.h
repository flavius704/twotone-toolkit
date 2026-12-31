/* Printing: asks the program for its pages, one after another, and makes a PDF file of them. */
#ifndef TTI_PRINT_H
#define TTI_PRINT_H

#include "twotone.h"

typedef struct tti_print tti_print;

/* Opens the window. 0, or an error, and then there is nothing to free. */
int tti_print_open(tti_print **print, int window, const char *name, int flags);
void tti_print_free(tti_print *print);
int tti_print_dialog(const tti_print *print);
/* The question that it has asked itself, or 0. */
int tti_print_question(const tti_print *print);
/* Something has happened in the window, or in its question. */
void tti_print_event(tti_print *print, const tt_event *event);
/* When there is nothing else to do: tells the program what it should do next. 1 if there is an
 * event for it now. */
int tti_print_go_on(tti_print *print);
/* tt_quit(), when all windows are closed. */
void tti_print_stop(void);
/* Where it went, or why it did not. */
const char *tti_print_words(const tti_print *print);

#endif
