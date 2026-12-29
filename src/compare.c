#include "compare.h"
#include "font.h"

#include <langinfo.h>
#include <locale.h>
#include <stdlib.h>
#include <string.h>

/* The plain small letter for U+00C0 to U+017F. */
static const char plain_letters[] = "aaaaaaaceeeeiiii" "dnooooo*ouuuuyts"
                                    "aaaaaaaceeeeiiii" "dnooooo/ouuuuyty"
                                    "aaaaaaccccccccdd" "ddeeeeeeeeeegggg"
                                    "gggghhhhiiiiiiii" "iiiijjkkklllllll"
                                    "lllnnnnnnnnnoooo" "oooorrrrrrssssss"
                                    "ssttttttuuuuuuuu" "uuuuwwyyyzzzzzzs";

int32_t tti_plain_letter(int32_t letter)
{
    if (letter >= 'A' && letter <= 'Z')
        return letter + 32;
    if (letter >= 0xC0 && letter < 0x180)
        return plain_letters[letter - 0xC0];
    if (letter >= 0x391 && letter <= 0x3A9) /* Greek */
        return letter + 32;
    if (letter >= 0x410 && letter < 0x430) /* Cyrillic */
        return letter + 32;
    return letter;
}

/* Without a language: letters with accents stand with their plain ones, and capitals with
 * the small ones; only if all is the same otherwise, that counts, too. */
static int compare_letters(const char *a, const char *b)
{
    const char *first = a;
    const char *second = b;

    while (*first != '\0' && *second != '\0') {
        int32_t x = tti_plain_letter(tti_next_character(&first));
        int32_t y = tti_plain_letter(tti_next_character(&second));
        if (x != y)
            return x < y ? -1 : 1;
    }
    if (*first != '\0' || *second != '\0')
        return *first == '\0' ? -1 : 1;
    return strcmp(a, b);
}

/* ---- The order of the user's language ---- */

#ifdef TWOTONE_HAS_STRCOLL_L

static locale_t language;
static int is_language_read;

/* What the user has set, as setlocale(LC_COLLATE, "") would find it. The settings of the
 * program itself are left alone. */
static const char *name_of_language(void)
{
    static const char *const names[] = {"LC_ALL", "LC_COLLATE", "LANG"};

    for (int i = 0; i < 3; i++) {
        const char *name = getenv(names[i]);
        if (name != NULL && name[0] != '\0')
            return name;
    }
    return "C";
}

/* Some systems know the name, but still compare bytes. Our own order is better then. One
 * pair in another order than that of the bytes is enough: Latin letters, or for Korean and
 * Japanese, where all capitals come first, their own signs. */
static int knows_letters(locale_t which)
{
    static const char *const pairs[][2] = {{"a", "B"},
                                           {"\xEA\xB0\x80", "\xE4\xBC\xBD"},
                                           {"\xE4\xBA\x9C", "\xE4\xB8\x80"}};

    if (strcmp(nl_langinfo_l(CODESET, which), "UTF-8") != 0)
        return 0;
    for (size_t i = 0; i < sizeof pairs / sizeof *pairs; i++)
        if (strcoll_l(pairs[i][0], pairs[i][1], which) < 0)
            return 1;
    return 0;
}

static void read_language(void)
{
    is_language_read = 1;
    language = newlocale(LC_COLLATE_MASK | LC_CTYPE_MASK, name_of_language(), (locale_t)0);
    if (language != (locale_t)0 && !knows_letters(language)) {
        freelocale(language);
        language = (locale_t)0;
    }
}

void tti_compare_stop(void)
{
    if (language != (locale_t)0)
        freelocale(language);
    language = (locale_t)0;
    is_language_read = 0;
}

static int is_valid(const char *text)
{
    int32_t code;

    while ((code = tti_next_character(&text)) > 0)
        ;
    return code == 0;
}

/* What is no valid text has no order in any language, and comes last. */
static int compare_in_language(const char *a, const char *b)
{
    int is_a = is_valid(a);
    int is_b = is_valid(b);

    return is_a && is_b ? strcoll_l(a, b, language) : is_b - is_a;
}

int tti_compare_texts(const char *a, const char *b)
{
    int result = 0;

    if (!is_language_read)
        read_language();
    if (language != (locale_t)0)
        result = compare_in_language(a, b);
    return result != 0 ? result : compare_letters(a, b);
}

/* What stands before a key, so that broken texts come last. */
static const char VALID = 1, BROKEN = 2;

/* Adds a key at *used, and makes more room when there is not enough. 0, or -1. */
static int add_key(tti_keys *keys, size_t *used, size_t *size, const char *text)
{
    int is_right = is_valid(text);

    for (;;) {
        size_t left = *size - *used;
        size_t length = 0; /* of the key, without the byte before it and the zero after it */
        char *bytes;
        if (is_right)
            length = strxfrm_l(left > 1 ? keys->bytes + *used + 1 : NULL, text,
                               left > 1 ? left - 1 : 0, language);
        if (length > SIZE_MAX / 4 || *size > SIZE_MAX / 4)
            return -1;
        if (length + 2 <= left) {
            keys->bytes[*used] = is_right ? VALID : BROKEN;
            keys->bytes[*used + 1 + length] = '\0';
            *used += length + 2;
            return 0;
        }
        bytes = realloc(keys->bytes, 2 * *size + length + 2);
        if (bytes == NULL)
            return -1;
        keys->bytes = bytes;
        *size = 2 * *size + length + 2;
    }
}

void tti_keys_make(tti_keys *keys, int count, const char *(*text_of)(const void *all, int number),
                   const void *all)
{
    size_t used = 0;
    size_t size = (size_t)count * 32;

    *keys = (tti_keys){NULL, NULL};
    if (!is_language_read)
        read_language();
    if (language == (locale_t)0 || count < 2)
        return;
    keys->starts = malloc((size_t)count * sizeof *keys->starts);
    keys->bytes = malloc(size);
    for (int i = 0; i < count; i++) {
        size_t start = used;
        if (keys->starts == NULL || keys->bytes == NULL ||
            add_key(keys, &used, &size, text_of(all, i)) != 0) {
            tti_keys_free(keys);
            return;
        }
        keys->starts[i] = start;
    }
}

#else

void tti_compare_stop(void) {}
void tti_keys_make(tti_keys *keys, int count, const char *(*text_of)(const void *all, int number),
                   const void *all)
{
    (void)count, (void)text_of, (void)all;
    *keys = (tti_keys){NULL, NULL};
}
int tti_compare_texts(const char *a, const char *b) { return compare_letters(a, b); }

#endif

void tti_keys_free(tti_keys *keys)
{
    free(keys->bytes);
    free(keys->starts);
    *keys = (tti_keys){NULL, NULL};
}

int tti_keys_compare(const tti_keys *keys, int a, const char *text_a, int b, const char *text_b)
{
    int result = 0;

    if (keys->bytes != NULL)
        result = strcmp(keys->bytes + keys->starts[a], keys->bytes + keys->starts[b]);
    return result != 0 ? result : tti_compare_texts(text_a, text_b);
}

/* ---- Numbers ---- */

/* A number in a text, however long: no arithmetic, only its digits. */
typedef struct {
    int is_number, is_negative;
    const char *whole;    /* without zeros at the front */
    int length;
    const char *fraction; /* after the comma, may be without digits */
} number;

static int is_digit(char sign) { return sign >= '0' && sign <= '9'; }

static number read_number(const char *text)
{
    number result = {0, 0, "", 0, ""};

    while (*text == ' ')
        text++;
    if (*text == '-' || *text == '+')
        result.is_negative = *text++ == '-';
    result.is_number = is_digit(*text) || ((*text == ',' || *text == '.') && is_digit(text[1]));
    while (*text == '0')
        text++;
    result.whole = text;
    while (is_digit(text[result.length]))
        result.length++;
    text += result.length;
    if (*text == ',' || *text == '.')
        result.fraction = text + 1;
    return result;
}

static int is_zero(const number *n)
{
    const char *digit = n->fraction;

    while (*digit == '0')
        digit++;
    return n->length == 0 && !is_digit(*digit);
}

int tti_compare_numbers(const char *a, const char *b)
{
    number x = read_number(a);
    number y = read_number(b);
    int result;

    if (!x.is_number || !y.is_number)
        return x.is_number ? -1 : y.is_number ? 1 : tti_compare_texts(a, b);
    x.is_negative = x.is_negative && !is_zero(&x);
    y.is_negative = y.is_negative && !is_zero(&y);
    if (x.is_negative != y.is_negative)
        return x.is_negative ? -1 : 1;
    result = x.length != y.length ? (x.length < y.length ? -1 : 1)
                                  : memcmp(x.whole, y.whole, (size_t)x.length);
    while (result == 0 && (is_digit(x.fraction[0]) || is_digit(y.fraction[0]))) {
        char first = is_digit(x.fraction[0]) ? *x.fraction++ : '0';
        char second = is_digit(y.fraction[0]) ? *y.fraction++ : '0';
        result = first - second;
    }
    return x.is_negative ? -result : result;
}
