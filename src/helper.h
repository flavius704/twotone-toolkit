/* The program twotone-print, which talks to CUPS for us. A thread reads what it says, so
 * nothing here ever waits, whatever a printer does. */
#ifndef TTI_HELPER_H
#define TTI_HELPER_H

typedef struct tti_helper tti_helper;

/* pdf: the file that it will print. The caller keeps the descriptor. NULL if there is no memory
 * or no thread; if the program is missing, there is a fault. tt_wait() wakes up when there is
 * something new. */
tti_helper *tti_helper_start(int pdf);
/* Lines, with an empty one at the end. 0, or an error. */
int tti_helper_ask(tti_helper *helper, const char *question);
/* The next line, or NULL if there is none now. It is the caller's, who frees it. */
char *tti_helper_line(tti_helper *helper);
/* NULL as long as it works. After that, why it does not: there will be no more lines. */
const char *tti_helper_fault(tti_helper *helper);
/* NULL is allowed. The program ends by itself then. */
void tti_helper_stop(tti_helper *helper);

#endif
