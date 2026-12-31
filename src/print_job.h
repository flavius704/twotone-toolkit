/* The last two tabs of the print window: Job, and Printer with everything that is in no other
 * tab. A PDF file has neither. */
#ifndef TTI_PRINT_JOB_H
#define TTI_PRINT_JOB_H

#include "print_tabs.h"

typedef struct {
    /* Handles: */
    int job, when, at, priority, priority_text, covers[2], name, account;
    int printer, about, table, chosen, value;
} tti_print_job;

/* These four are as those in print_tabs.h. */
int tti_print_job_make(tti_print_job *job, int pages);
void tti_print_job_fill(const tti_print_job *job, const tti_print_facts *facts);
void tti_print_job_show(const tti_print_job *job, const tti_print_facts *facts);
int tti_print_job_event(const tti_print_job *job, const tt_event *event,
                        const tti_print_facts *facts);

/* What the window calls an option. label is what the printer calls it, or NULL. */
const char *tti_print_name_of(const char *key, const char *label);

#endif
