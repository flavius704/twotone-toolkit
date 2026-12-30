/* A text of any size, as a list of pieces. Each one points to bytes in some block of
 * memory. A change only cuts and joins pieces: the bytes stay where they are, and are
 * shared by the text, by what can be undone and by the clipboard. */
#ifndef TTI_PIECES_H
#define TTI_PIECES_H

#include <stdint.h>

typedef struct tti_block {
    struct tti_block *next; /* only while a file is being read */
    int64_t users;
    int64_t size, used;
    char bytes[];
} tti_block;

typedef struct {
    int64_t at; /* where it is in the text */
    const char *bytes;
    tti_block *block;
} tti_piece;

/* All zeros is an empty text. */
typedef struct {
    tti_piece *pieces;
    int64_t count, room;
    int64_t length;   /* bytes of the text */
    tti_block *spare; /* where the next written bytes go, or NULL */
} tti_pieces;

/* With one user. NULL if there is no memory. */
tti_block *tti_block_new(int64_t size);
void tti_block_leave(tti_block *block); /* one user less. NULL is allowed */

/* All that can fail return 0 or an error, and after an error nothing has changed. */

void tti_pieces_free(tti_pieces *text); /* it is empty then */
/* The same, but nobody finds the bytes in the memory any more. Only for a text that
 * shares them with nobody. */
void tti_pieces_forget(tti_pieces *text);
/* At the end: a copy of these bytes, or bytes that are in a block already. */
int tti_pieces_append(tti_pieces *text, const char *bytes, int64_t length);
int tti_pieces_add(tti_pieces *text, tti_block *block, const char *bytes, int64_t length);
/* part, which is empty before, shares this part of the text. */
int tti_pieces_part(const tti_pieces *text, int64_t from, int64_t to, tti_pieces *part);
/* So many more pieces have room. Then replacing cannot fail. */
int tti_pieces_reserve(tti_pieces *text, int64_t more);
int tti_pieces_replace(tti_pieces *text, int64_t from, int64_t to, const tti_pieces *fresh);

/* The bytes at this place, and how many follow in one piece. */
const char *tti_pieces_at(const tti_pieces *text, int64_t at, int64_t *length);
/* Copies at most so many, and says how many. */
int64_t tti_pieces_copy(const tti_pieces *text, int64_t from, char *buffer, int64_t size);
/* The first such byte in this part, or -1. */
int64_t tti_pieces_find(const tti_pieces *text, int64_t from, int64_t to, char byte);
int tti_pieces_equal(const tti_pieces *text, const char *bytes, int64_t length);

/* A part of the text in one row. No zero follows. It is good until the next call. */
enum { TTI_VIEW_MOST = 128 * 1024 };
const char *tti_pieces_view(const tti_pieces *text, int64_t from, int length);
/* The same with a zero at the end. */
const char *tti_pieces_string(const tti_pieces *text, int64_t from, int length);

#endif
