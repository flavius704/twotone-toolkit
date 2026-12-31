/* Reads a file in a thread, so that a slow disk does not stop the windows. */
#ifndef TTI_READING_H
#define TTI_READING_H

#include "pieces.h"

typedef struct tti_reading tti_reading;

/* From where the descriptor stands to the end. The caller keeps the descriptor. 0, or an
 * error if it cannot start. tt_wait() wakes up when there is something to take. */
int tti_reading_start(tti_reading **made, int fd);
/* The next bytes, or NULL if there are none now. Then the state says why: 1 if more will
 * come, 0 if that was all, or an error. The block is the caller's now. */
tti_block *tti_reading_take(tti_reading *reading, int *state);
void tti_reading_stop(tti_reading *reading); /* NULL is allowed */

#endif
