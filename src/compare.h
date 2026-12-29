/* Which of two texts comes first. */
#ifndef TTI_COMPARE_H
#define TTI_COMPARE_H

#include <stdint.h>

/* Like strcmp(), but in the order of the user's language (LC_COLLATE). Where the system does
 * not know it, letters with accents stand with their plain ones, and capitals with the small
 * ones. 0 only if both are the same. */
int tti_compare_texts(const char *a, const char *b);
/* The numbers at the beginning, with comma or point. What is no number comes last. */
int tti_compare_numbers(const char *a, const char *b);
/* A small letter without its accent. */
int32_t tti_plain_letter(int32_t letter);
/* Forgets the language. The next comparison looks for it again. */
void tti_compare_stop(void);

#endif
