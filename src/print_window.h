/* The window for printing: which printer, and what the user wants of it. It makes no pages:
 * print.c does. */
#ifndef TTI_PRINT_WINDOW_H
#define TTI_PRINT_WINDOW_H

#include "print_preview.h"
#include "printers.h"
#include "twotone.h"

typedef struct tti_print_window tti_print_window;

/* What the user wants, or what is new. */
enum {
    TTI_PRINT_NOTHING,
    TTI_PRINT_CANCEL,
    TTI_PRINT_HANDED, /* the printer has them */
    TTI_PRINT_FAILED  /* it does not want them: tti_print_window_words() */
};

/* has_selection: the program can print only what is selected. pdf: the file for the pages, which is
 * still empty. 0, or an error, and then there is nothing to free. */
int tti_print_window_open(tti_print_window **made, int owner, const char *name,
                          int has_selection, int pdf);
void tti_print_window_free(tti_print_window *window); /* the dialog is closed already */
int tti_print_window_dialog(const tti_print_window *window);
/* is_choosing: the user has not yet pressed "Print". Afterwards, events can still arrive that
 * are older than that, such as the second of two quick clicks: only Cancel counts then. */
int tti_print_window_event(tti_print_window *window, const tt_event *event, int is_choosing);
int tti_print_window_news(tti_print_window *window);
/* The user has pressed "Print" or "Save...", and nothing is in the way any more. It says so
 * once. */
int tti_print_window_must_go(tti_print_window *window);

/* How many pages there are, or TTI_PRINT_NOT_SAID and so on, and which one the user sees in the
 * program, or 0. */
void tti_print_window_count(tti_print_window *window, int count, int current);
/* From here on there is only Cancel, and this line at the bottom. */
void tti_print_window_say(tti_print_window *window, const char *text);

/* A PDF file, and no printer. */
int tti_print_window_is_file(const tti_print_window *window);
/* Which pages stand where on the paper. It is 0 as long as the printer has not said what it has;
 * until then the paper is A4. */
int tti_print_window_knows_paper(const tti_print_window *window);
const tti_sheets *tti_print_window_sheets(const tti_print_window *window);
int tti_print_window_wants_selection(const tti_print_window *window);
tti_print_preview *tti_print_window_preview(tti_print_window *window);
/* The pages are about to be made. If the user wants all this to be remembered, that is tried
 * now. 0 if it cannot be; then the line at the bottom says why, and nothing begins. */
int tti_print_window_prepare(tti_print_window *window);
/* They are where they should be, so the next print begins with the same settings. */
void tti_print_window_done(tti_print_window *window);
/* The file with the pages is complete. */
int tti_print_window_hand_over(tti_print_window *window);
/* Which printer has it, or why not. */
const char *tti_print_window_words(const tti_print_window *window);

#endif
