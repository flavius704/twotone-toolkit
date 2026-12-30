#include "pieces.h"
#include "twotone.h"

#include <stdlib.h>
#include <string.h>

enum { BLOCK_LEAST = 64, BLOCK_USUAL = 65536 };

/* ---- Blocks ---- */

tti_block *tti_block_new(int64_t size)
{
    tti_block *block;

    if ((uint64_t)size > SIZE_MAX / 2)
        return NULL;
    block = malloc(sizeof *block + (size_t)size);
    if (block == NULL)
        return NULL;
    block->next = NULL;
    block->users = 1;
    block->size = size;
    block->used = 0;
    return block;
}

void tti_block_leave(tti_block *block)
{
    if (block != NULL && --block->users == 0)
        free(block);
}

/* Puts these bytes into the spare block, or into a new one. They are not in the text yet. */
static const char *write_bytes(tti_pieces *text, const char *bytes, int64_t length)
{
    tti_block *spare = text->spare;
    char *place;

    if (spare == NULL || spare->size - spare->used < length) {
        int64_t size = spare == NULL ? BLOCK_LEAST : 2 * spare->size;
        size = size > BLOCK_USUAL ? BLOCK_USUAL : size;
        spare = tti_block_new(size < length ? length : size);
        if (spare == NULL)
            return NULL;
        tti_block_leave(text->spare);
        text->spare = spare;
    }
    place = spare->bytes + spare->used;
    if (length > 0)
        memcpy(place, bytes, (size_t)length);
    spare->used += length;
    return place;
}

/* ---- The list ---- */

static int64_t end_of(const tti_pieces *text, int64_t piece)
{
    return piece + 1 < text->count ? text->pieces[piece + 1].at : text->length;
}

/* The piece in which this byte is. At the end of the text, there is none: the count. */
static int64_t piece_with(const tti_pieces *text, int64_t at)
{
    int64_t first = 0;
    int64_t last = text->count;

    if (at >= text->length)
        return text->count;
    while (last - first > 1) {
        int64_t middle = first + (last - first) / 2;
        if (text->pieces[middle].at <= at)
            first = middle;
        else
            last = middle;
    }
    return first;
}

int tti_pieces_reserve(tti_pieces *text, int64_t more)
{
    int64_t room = text->count + more;
    tti_piece *larger;

    if (room <= text->room)
        return 0;
    if (room < text->room + text->room / 2)
        room = text->room + text->room / 2;
    if ((uint64_t)room > SIZE_MAX / 2 / sizeof *larger)
        return TT_ERROR_MEMORY;
    larger = realloc(text->pieces, (size_t)room * sizeof *larger);
    if (larger == NULL)
        return TT_ERROR_MEMORY;
    text->pieces = larger;
    text->room = room;
    return 0;
}

/* Writes a piece at this place of the list, or makes the one before it longer. There is
 * room. Returns the next place. */
static int64_t put(tti_pieces *text, int64_t place, tti_piece piece)
{
    if (place > 0) {
        const tti_piece *before = &text->pieces[place - 1];
        if (before->block == piece.block && before->bytes + (piece.at - before->at) == piece.bytes)
            return place;
    }
    piece.block->users++;
    text->pieces[place] = piece;
    return place + 1;
}

int tti_pieces_add(tti_pieces *text, tti_block *block, const char *bytes, int64_t length)
{
    int error = tti_pieces_reserve(text, 1);

    if (error != 0 || length <= 0)
        return error;
    text->count = put(text, text->count, (tti_piece){text->length, bytes, block});
    text->length += length;
    return 0;
}

int tti_pieces_append(tti_pieces *text, const char *bytes, int64_t length)
{
    const char *place;

    if (length <= 0)
        return 0;
    place = write_bytes(text, bytes, length);
    return place == NULL ? TT_ERROR_MEMORY : tti_pieces_add(text, text->spare, place, length);
}

int tti_pieces_part(const tti_pieces *text, int64_t from, int64_t to, tti_pieces *part)
{
    int64_t first = piece_with(text, from);
    int64_t last = piece_with(text, to);
    int error;

    if (from >= to)
        return 0;
    error = tti_pieces_reserve(part, last - first + 1);
    if (error != 0)
        return error;
    for (int64_t i = first; i < text->count && text->pieces[i].at < to; i++) {
        const tti_piece *piece = &text->pieces[i];
        int64_t start = piece->at < from ? from : piece->at;
        int64_t end = end_of(text, i) > to ? to : end_of(text, i);
        tti_pieces_add(part, piece->block, piece->bytes + (start - piece->at), end - start);
    }
    return 0;
}

int tti_pieces_replace(tti_pieces *text, int64_t from, int64_t to, const tti_pieces *fresh)
{
    int64_t first = piece_with(text, from);
    int64_t last = piece_with(text, to); /* the first one that stays as it is */
    int64_t by = fresh->length - (to - from);
    int64_t place = first;
    tti_piece left = {0, NULL, NULL};
    tti_piece right = {0, NULL, NULL};
    int error = tti_pieces_reserve(text, fresh->count + 2);

    if (error != 0)
        return error;
    if (first < text->count && text->pieces[first].at < from) {
        left = text->pieces[first];
        left.block->users++;
    }
    /* The rest of the piece that is cut, or all of the next one: it may fit to what comes
     * before it now. */
    if (last < text->count) {
        const tti_piece *piece = &text->pieces[last];
        right = (tti_piece){to + by, piece->bytes + (to - piece->at), piece->block};
        right.block->users++;
        last++;
    }
    for (int64_t i = first; i < last; i++)
        tti_block_leave(text->pieces[i].block);
    memmove(text->pieces + first + fresh->count + 2, text->pieces + last,
            (size_t)(text->count - last) * sizeof *text->pieces);
    if (left.block != NULL)
        place = put(text, place, left);
    for (int64_t i = 0; i < fresh->count; i++) {
        tti_piece piece = fresh->pieces[i];
        piece.at += from;
        place = put(text, place, piece);
    }
    if (right.block != NULL)
        place = put(text, place, right);
    memmove(text->pieces + place, text->pieces + first + fresh->count + 2,
            (size_t)(text->count - last) * sizeof *text->pieces);
    text->count += place - last;
    text->length += by;
    for (int64_t i = place; i < text->count; i++)
        text->pieces[i].at += by;
    tti_block_leave(left.block);
    tti_block_leave(right.block);
    return 0;
}

void tti_pieces_free(tti_pieces *text)
{
    for (int64_t i = 0; i < text->count; i++)
        tti_block_leave(text->pieces[i].block);
    tti_block_leave(text->spare);
    free(text->pieces);
    memset(text, 0, sizeof *text);
}

/* The compiler must not leave this out because nobody reads the bytes again. */
static void wipe(tti_block *block)
{
    volatile char *at = block->bytes;

    for (int64_t i = 0; i < block->size; i++)
        at[i] = 0;
}

void tti_pieces_forget(tti_pieces *text)
{
    for (int64_t i = 0; i < text->count; i++)
        wipe(text->pieces[i].block);
    if (text->spare != NULL)
        wipe(text->spare);
    tti_pieces_free(text);
}

/* ---- Reading ---- */

const char *tti_pieces_at(const tti_pieces *text, int64_t at, int64_t *length)
{
    int64_t piece = piece_with(text, at);

    if (piece == text->count) {
        *length = 0;
        return "";
    }
    *length = end_of(text, piece) - at;
    return text->pieces[piece].bytes + (at - text->pieces[piece].at);
}

int64_t tti_pieces_copy(const tti_pieces *text, int64_t from, char *buffer, int64_t size)
{
    int64_t to = size < text->length - from ? from + size : text->length;
    int64_t at = from;

    for (int64_t i = piece_with(text, from); at < to; i++) {
        const tti_piece *piece = &text->pieces[i];
        int64_t end = end_of(text, i) < to ? end_of(text, i) : to;
        memcpy(buffer + (at - from), piece->bytes + (at - piece->at), (size_t)(end - at));
        at = end;
    }
    return at - from;
}

int64_t tti_pieces_find(const tti_pieces *text, int64_t from, int64_t to, char byte)
{
    while (from < to) {
        int64_t length;
        const char *bytes = tti_pieces_at(text, from, &length);
        const char *found;
        length = length < to - from ? length : to - from;
        found = memchr(bytes, byte, (size_t)length);
        if (found != NULL)
            return from + (found - bytes);
        from += length;
    }
    return -1;
}

int tti_pieces_equal(const tti_pieces *text, const char *bytes, int64_t length)
{
    if (text->length != length)
        return 0;
    for (int64_t i = 0; i < text->count; i++) {
        const tti_piece *piece = &text->pieces[i];
        if (memcmp(piece->bytes, bytes + piece->at, (size_t)(end_of(text, i) - piece->at)) != 0)
            return 0;
    }
    return 1;
}

/* Only the parts of it that are used take memory. */
static char row[TTI_VIEW_MOST + 1];

const char *tti_pieces_string(const tti_pieces *text, int64_t from, int length)
{
    row[tti_pieces_copy(text, from, row, length)] = '\0';
    return row;
}

const char *tti_pieces_view(const tti_pieces *text, int64_t from, int length)
{
    int64_t here;
    const char *bytes = tti_pieces_at(text, from, &here);

    return here >= length ? bytes : tti_pieces_string(text, from, length);
}
