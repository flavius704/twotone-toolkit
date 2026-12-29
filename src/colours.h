/* Which colours are shown. Everything is drawn with one bit per pixel, as ink or paper.
 * Only the carriers turn that into colours: those that the user has chosen for all
 * programs, and in some parts of a window the program's own.
 *
 * So no state can depend on a colour alone: whatever is drawn is there in ink and paper. */
#ifndef TTI_COLOURS_H
#define TTI_COLOURS_H

#include <stdint.h>

typedef struct {
    uint32_t ink, paper; /* 0xRRGGBB, and never the same */
} tti_pair;

/* The scheme: what the user has chosen, or black on white. */
extern tti_pair tti_scheme;
/* Finds it out. In tt_init(), so a program that runs keeps its colours. */
void tti_scheme_read(void);
/* Is the ink lighter than the paper? Then a photograph would be a negative. */
int tti_scheme_is_light(void);

/* "INK on PAPER", as in "green on black" or "#33FF33 on #000000". 0 if the text says
 * something else, and then the pair stays as it is. */
int tti_pair_read(const char *text, tti_pair *pair);

#endif
