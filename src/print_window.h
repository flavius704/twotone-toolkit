/* The window for printing: which printer, and what the user wants of it. It knows nothing of
 * pages: print.c makes those. */
#ifndef TTI_PRINT_WINDOW_H
#define TTI_PRINT_WINDOW_H

#include "printers.h"
#include "twotone.h"

typedef struct tti_print_window tti_print_window;

/* What the user wants, or what is new. */
enum {
    TTI_PRINT_NOTHING,
    TTI_PRINT_CANCEL,
    TTI_PRINT_GO,     /* make the pages */
    TTI_PRINT_HANDED, /* the printer has them */
    TTI_PRINT_FAILED  /* it does not want them: tti_print_window_words() */
};

/* pdf: the file for the pages, which is still empty. 0, or an error, and then there is nothing to
 * free. */
int tti_print_window_open(tti_print_window **made, int owner, const char *name, int pdf);
void tti_print_window_free(tti_print_window *window); /* the dialog is closed already */
int tti_print_window_dialog(const tti_print_window *window);
/* is_choosing: the user has not yet pressed "Print". Afterwards, events can still arrive that
 * are older than that, such as the second half of a double click: only Cancel counts then. */
int tti_print_window_event(tti_print_window *window, const tt_event *event, int is_choosing);
int tti_print_window_news(tti_print_window *window);

/* How many pages there are, or one of these. */
enum { TTI_PRINT_NOT_SAID = -2, TTI_PRINT_NOT_KNOWN = -1 };
void tti_print_window_count(tti_print_window *window, int count);
/* From here on there is only Cancel, and this line at the bottom. */
void tti_print_window_say(tti_print_window *window, const char *text);

/* A PDF file, and no printer. */
int tti_print_window_is_file(const tti_print_window *window);
/* 0 as long as the printer has not said what it has. Until then it is A4. */
int tti_print_window_knows_paper(const tti_print_window *window);
const tti_paper *tti_print_window_paper(const tti_print_window *window);
/* The file with the pages is complete. */
int tti_print_window_hand_over(tti_print_window *window, const char *title);
/* Which printer has it, or why not. */
const char *tti_print_window_words(const tti_print_window *window);

#endif
