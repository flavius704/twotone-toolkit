#include "drawing.h"
#include "font.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

/* ---- The record ---- */

typedef struct {
    int32_t what;
    int32_t numbers[TTI_DRAWN_NUMBERS];
    int64_t length;
} head;

/* So that the next head can be read where it is. */
static size_t padded(size_t length) { return (length + 7) / 8 * 8; }

unsigned char *tti_drawing_add_room(tti_drawing *drawing, const tti_drawn *drawn)
{
    head start = {.what = drawn->what, .length = drawn->length};
    size_t needed;
    unsigned char *place;

    /* A large picture can be more than a 32-bit system can count. */
    if ((uint64_t)drawn->length > SIZE_MAX / 4) {
        drawing->is_failed = 1;
        return NULL;
    }
    needed = sizeof start + padded((size_t)drawn->length);
    if (drawing->room - drawing->used < needed) {
        size_t room = 2 * drawing->room + needed + 4096;
        unsigned char *larger = room < needed ? NULL : realloc(drawing->bytes, room);
        if (larger == NULL) {
            drawing->is_failed = 1;
            return NULL;
        }
        drawing->bytes = larger;
        drawing->room = room;
    }
    memcpy(start.numbers, drawn->numbers, sizeof start.numbers);
    memcpy(drawing->bytes + drawing->used, &start, sizeof start);
    place = drawing->bytes + drawing->used + sizeof start;
    drawing->used += needed;
    return place;
}

void tti_drawing_add(tti_drawing *drawing, const tti_drawn *drawn)
{
    unsigned char *place = tti_drawing_add_room(drawing, drawn);

    if (place != NULL && drawn->length > 0)
        memcpy(place, drawn->bytes, (size_t)drawn->length);
}

int tti_drawing_next(const tti_drawing *drawing, size_t *at, tti_drawn *drawn)
{
    head start;

    if (*at == drawing->used)
        return 0;
    memcpy(&start, drawing->bytes + *at, sizeof start);
    drawn->what = start.what;
    memcpy(drawn->numbers, start.numbers, sizeof start.numbers);
    drawn->length = start.length;
    drawn->bytes = drawing->bytes + *at + sizeof start;
    *at += sizeof start + padded((size_t)start.length);
    return 1;
}

void tti_drawing_clear(tti_drawing *drawing)
{
    drawing->used = 0;
    drawing->is_failed = 0;
}

void tti_drawing_free(tti_drawing *drawing)
{
    free(drawing->bytes);
    *drawing = (tti_drawing){0};
}

/* ---- Text ---- */

enum { TAB_SPACES = 8 };

tti_walk tti_walk_start(tti_face *face, const char *text, int length)
{
    return (tti_walk){.face = face, .text = text, .end = text + length};
}

int tti_walk_next(tti_walk *walk)
{
    walk->at += walk->advance;
    if (walk->text == walk->end)
        return 0;
    if (*walk->text == '\t') {
        int64_t step = (int64_t)TAB_SPACES * tti_face_shape(walk->face, ' ').advance;
        walk->text++;
        walk->code = '\t';
        walk->advance = step == 0 ? 0 : step - walk->at % step;
        return 1;
    }
    walk->code = tti_next_within(&walk->text, walk->end);
    walk->shape = tti_face_shape(walk->face, walk->code < 0 ? TTI_NO_LETTER : walk->code);
    walk->code = walk->shape.code;
    walk->advance = walk->shape.advance;
    return 1;
}

int tti_walk_width(tti_face *face, int size, const char *text, int length)
{
    tti_walk walk = tti_walk_start(face, text, length);
    int64_t width;

    while (tti_walk_next(&walk))
        ;
    width = (walk.at * size + face->line - 1) / face->line;
    return width > INT_MAX ? INT_MAX : (int)width;
}

int tti_walk_fitting(tti_face *face, int size, const char *text, int length, int width)
{
    tti_walk walk = tti_walk_start(face, text, length);
    int64_t room = (int64_t)width * face->line / size;
    const char *after_space = NULL;
    const char *before = text;

    while (tti_walk_next(&walk)) {
        int is_space = walk.code == ' ' || walk.code == '\t';
        /* Spaces at the end of a line may stand over its edge: nobody sees them. */
        if (!is_space && walk.at + walk.advance > room && before > text)
            return (int)((after_space != NULL ? after_space : before) - text);
        if (is_space)
            after_space = walk.text;
        before = walk.text;
    }
    return length;
}
