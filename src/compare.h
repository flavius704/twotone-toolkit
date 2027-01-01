/* Which of two texts comes first. */
#ifndef TTI_COMPARE_H
#define TTI_COMPARE_H

#include <stddef.h>
#include <stdint.h>

/* Like strcmp(), but in the order of the user's language (LC_COLLATE). Where the system does
 * not know it, letters with accents stand with their plain ones, and capitals with the small
 * ones. 0 only if both are the same. */
int tti_compare_texts(const char *a, const char *b);

/* To sort many texts: each is prepared once, and then only bytes are compared. That needs
 * memory while it is being sorted. If there is not enough, or no language, there are no keys,
 * and the texts are compared as above. The order is the same, apart from very rare texts for
 * which the system itself has two orders (glibc: strcoll() and strxfrm()). */
typedef struct {
    char *bytes; /* NULL: no keys */
    size_t *starts;
    int are_names;
} tti_keys;
/* text_of() says what the text with this number is, from 0 to count - 1. are_names: they are
 * sorted as tt_compare_names() does it. */
void tti_keys_make(tti_keys *keys, int count, const char *(*text_of)(const void *all, int number),
                   const void *all, int are_names);
void tti_keys_free(tti_keys *keys);
/* Like tti_compare_texts() of both texts, or tt_compare_names(). */
int tti_keys_compare(const tti_keys *keys, int a, const char *text_a, int b, const char *text_b);

/* The numbers at the beginning, with comma or point. What is no number comes last. */
int tti_compare_numbers(const char *a, const char *b);
/* A small letter without its accent. */
int32_t tti_plain_letter(int32_t letter);
/* Forgets the language. The next comparison looks for it again. */
void tti_compare_stop(void);

#endif
