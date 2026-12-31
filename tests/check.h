/* The whole test framework: say where it failed, and count. */
#ifndef CHECK_H
#define CHECK_H

#include <stdio.h>
#include <stdlib.h>

static int check_failures;

#define CHECK(condition)                                                      \
    do {                                                                      \
        if (!(condition)) {                                                   \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); \
            check_failures++;                                                 \
        }                                                                     \
    } while (0)

#define CHECK_RESULT() (check_failures == 0 ? 0 : 1)

/* A test that calculates for long is started twice, side by side: with 1 and with 2, for every
 * second check. Without a number it does all of them. */
static inline int is_in_part(int count, char **words, int check)
{
    int part = count < 2 ? 0 : atoi(words[1]);

    if (count > 2 || (count == 2 && part != 1 && part != 2)) {
        fprintf(stderr, "The part is 1 or 2\n");
        exit(2);
    }
    return count < 2 || check % 2 == part - 1;
}

#endif
