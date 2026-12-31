/* What the user wanted of a print the last time, for each printer: until the program ends, or in
 * a file for all programs. What belongs to the document is not kept: which of its pages, and the
 * name of the job.
 *
 * printer is always the name of one, or NULL for a PDF file. */
#ifndef TTI_PRINT_MEMORY_H
#define TTI_PRINT_MEMORY_H

#include "print_wishes.h"

/* The wishes that are kept, as text, or NULL if there is no memory for it. Free it. */
char *tti_memory_text(const tti_wishes *wishes);
/* The other way round. What cannot be is left out, and is as usual. */
void tti_memory_read(const char *text, tti_wishes *wishes);

/* Those of the last time, or as usual if there are none. */
void tti_memory_recall(const char *printer, tti_wishes *wishes);
/* Until the program ends. */
void tti_memory_keep(const char *printer, const tti_wishes *wishes);
void tti_memory_forget(void); /* it ends */

/* For all programs. 0, or errno. A trial does everything but the last step: the user should hear
 * why it cannot be before the pages are made, and a print that is cancelled changes nothing. */
int tti_memory_save(const char *printer, const tti_wishes *wishes, int is_trial);

#endif
