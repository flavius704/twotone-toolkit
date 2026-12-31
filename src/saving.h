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
/* The new file takes the place of the old one just now. It is too late to stop that, and it is
 * over in a moment. */
int tti_saving_is_last_step(tti_saving *saving);
/* Nobody wants it any more. If it is not too late, nothing is left of it. NULL is allowed. */
void tti_saving_stop(tti_saving *saving);

#endif
