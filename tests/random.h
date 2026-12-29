/* The same numbers everywhere for the same start. rand() promises that only on one system,
 * and on OpenBSD not at all. */
#ifndef RANDOM_H
#define RANDOM_H

static unsigned random_state = 1;

static inline int next_number(void)
{
    random_state = random_state * 1103515245u + 12345u;
    return (int)(random_state >> 16 & 0x7FFF);
}

#endif
