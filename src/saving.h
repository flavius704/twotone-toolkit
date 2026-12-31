/* Copies a finished file to where the user wants it, in a thread, so that a slow disk or a
 * network does not stop the windows. The old file stays until the new one is complete. */
#ifndef TTI_SAVING_H
#define TTI_SAVING_H

typedef struct tti_saving tti_saving;

/* From the beginning of the descriptor, which stays the caller's. NULL if it cannot start.
 * tt_wait() wakes up when it is over. */
tti_saving *tti_saving_start(int fd, const char *path);
/* 1 while it goes on, 0 when all is there, or an error; then *system_error is errno. */
int tti_saving_state(tti_saving *saving, int *system_error);
/* Nobody wants the file any more. 1: nothing is left of it, and the old one stays; that was the
 * end of "saving", too. 0: it is too late, the new file is there, or takes the place of the old
 * one just now. */
int tti_saving_cancel(tti_saving *saving);
/* The end of it. If it still goes on, it is cancelled. */
void tti_saving_stop(tti_saving *saving);
/* Before the program ends: gives those that were cancelled a moment to clean up. */
void tti_saving_wait(void);

#endif
