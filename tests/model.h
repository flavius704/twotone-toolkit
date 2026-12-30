/* A text in one row of memory, for comparing with what the library keeps in pieces. */
#ifndef MODEL_H
#define MODEL_H

#include "check.h"
#include "editor.h"
#include "random.h"

#include <stdlib.h>
#include <string.h>

static inline int below(int most)
{
    return (int)(((unsigned)next_number() << 15 | (unsigned)next_number()) % (unsigned)most);
}

enum { LONG_LINE = 32 * 1024, STEPS = 40 };

typedef struct {
    char *bytes;
    int64_t length;
} model;

static inline model copy_of(const model *old)
{
    model copy = {malloc((size_t)old->length + 1), old->length};

    if (copy.bytes == NULL)
        abort();
    memcpy(copy.bytes, old->bytes, (size_t)old->length);
    return copy;
}

static inline void replace(model *text, int64_t from, int64_t to, const model *fresh)
{
    int64_t length = text->length - (to - from) + fresh->length;
    char *bytes = malloc((size_t)length + 1);

    if (bytes == NULL)
        abort();
    memcpy(bytes, text->bytes, (size_t)from);
    memcpy(bytes + from, fresh->bytes, (size_t)fresh->length);
    memcpy(bytes + from + fresh->length, text->bytes + to, (size_t)(text->length - to));
    free(text->bytes);
    *text = (model){bytes, length};
}

/* Letters, words, all kinds of line breaks, and bytes that are nothing. How often a line
 * ends decides what kind of text it is. */
static inline model random_text(int64_t length, int line)
{
    static const char *const pieces[] = {
        "a",        "word ", " ",  "\t",   "\xC5\xA1", "s\xCC\x8C", "\xFF", "\xC5",
        "\xE2\x82", "\x01",  "\r", "\x80", "\xF0\x9F\x91\xA9\xE2\x80\x8D\xF0\x9F\x94\xA7"};
    model text = {malloc((size_t)length + 1), 0};

    if (text.bytes == NULL)
        abort();
    while (text.length < length) {
        const char *piece = pieces[below(100) < 80 ? below(3) : below(13)];
        int size = (int)strlen(piece);
        if (below(line) == 0) {
            piece = below(4) == 0 ? "\r\n" : "\n";
            size = (int)strlen(piece);
        } else if (below(300) == 0) {
            piece = "";
            size = 1; /* a zero */
        }
        if (text.length + size > length)
            break;
        memcpy(text.bytes + text.length, piece, (size_t)size);
        text.length += size;
    }
    return text;
}

static inline tti_pieces in_pieces(const model *text)
{
    tti_pieces pieces = {0};

    for (int64_t at = 0; at < text->length;) {
        int64_t length = 1 + below(50000);
        if (length > text->length - at)
            length = text->length - at;
        CHECK(tti_pieces_append(&pieces, text->bytes + at, length) == 0);
        at += length;
    }
    return pieces;
}

#endif
