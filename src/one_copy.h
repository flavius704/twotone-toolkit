/* One copy of a program: a second start hands its files to the first one. */
#ifndef TTI_ONE_COPY_H
#define TTI_ONE_COPY_H

/* Another start knocks at this descriptor. -1: nobody can. */
int tti_one_copy_door(void);
void tti_one_copy_open_door(void);
/* tt_quit(). Those who still wait are let go. */
void tti_one_copy_stop(void);
/* What the last start brought to come to the front with, or NULL. It is good for one time. */
const char *tti_one_copy_token(void);
void tti_one_copy_token_used(void);

/* Is the program at the other end of this socket of the same user? 1, 0, or -1 if this
 * system cannot tell. */
int tti_same_user(int fd);

#endif
