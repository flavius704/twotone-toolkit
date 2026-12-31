/* The tables are described in Apple's "TrueType Reference Manual" and in the OpenType
 * specification. All numbers in them are written with the highest byte first. A font file can
 * be damaged, or made by somebody who means harm: every place is checked before it is read. */
#include "truetype.h"
#include "twotone.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    unsigned char *bytes;
    size_t length, room;
    int is_failed;
} table;

enum { CMAP, CVT, FPGM, GLYF, HEAD, HHEA, HMTX, LOCA, MAXP, PREP, TABLES };
/* In the order that a font file needs. */
static const char *const names[TABLES] = {"cmap", "cvt ", "fpgm", "glyf", "head",
                                          "hhea", "hmtx", "loca", "maxp", "prep"};
enum { TABLE_MOST = 0x20000000 }; /* bytes. No font has that, and no sum of it is too large */
enum { HEAD_LEAST = 54, HHEA_LENGTH = 36, MAXP_LEAST = 32 };

typedef struct {
    const tti_face *face;
    table old[TABLES], new[TABLES];
    int old_count;           /* glyphs in the old font */
    int old_metrics;
    unsigned short *new_number; /* of each old glyph, or 0 */
    unsigned short *old_number; /* of each new one. 0 is our box */
    int count, room;
} work;

/* ---- Bytes ---- */

static unsigned get16(const table *t, size_t at)
{
    return at + 2 <= t->length ? (unsigned)t->bytes[at] << 8 | t->bytes[at + 1] : 0;
}

static uint32_t get32(const table *t, size_t at)
{
    return (uint32_t)get16(t, at) << 16 | get16(t, at + 2);
}

/* The next so many bytes of a new table, or NULL. */
static unsigned char *more(table *t, size_t length)
{
    if (t->room - t->length < length) {
        size_t room = 2 * t->room + length + 64;
        int fits = !t->is_failed && length < TABLE_MOST && t->room < TABLE_MOST;
        unsigned char *larger = fits ? realloc(t->bytes, room) : NULL;
        if (larger == NULL) {
            t->is_failed = 1;
            return NULL;
        }
        t->bytes = larger;
        t->room = room;
    }
    t->length += length;
    return t->bytes + t->length - length;
}

static void add(table *t, const void *bytes, size_t length)
{
    unsigned char *place = more(t, length);

    if (place != NULL && length > 0)
        memcpy(place, bytes, length);
}

static void add16(table *t, unsigned number)
{
    add(t, (unsigned char[]){(unsigned char)(number >> 8), (unsigned char)number}, 2);
}

static void add32(table *t, uint32_t number)
{
    add16(t, number >> 16);
    add16(t, number & 0xFFFF);
}

static void set16(table *t, size_t at, unsigned number)
{
    if (at + 2 > t->length)
        return;
    t->bytes[at] = (unsigned char)(number >> 8);
    t->bytes[at + 1] = (unsigned char)number;
}

static void set32(table *t, size_t at, uint32_t number)
{
    set16(t, at, number >> 16);
    set16(t, at + 2, number & 0xFFFF);
}

static void pad(table *t)
{
    while (t->length % 4 != 0 && !t->is_failed)
        add(t, "", 1);
}

/* ---- Glyphs ---- */

/* The number in the new font, which it gets now if it has none. 0 if that fails. */
static unsigned new_number_of(work *w, unsigned old)
{
    if (old >= (unsigned)w->old_count)
        return 0;
    if (w->new_number[old] != 0)
        return w->new_number[old];
    if (w->count == w->room) {
        int room = 2 * w->room + 256;
        unsigned short *larger = realloc(w->old_number, (size_t)room * sizeof *larger);
        if (larger == NULL)
            return 0;
        w->old_number = larger;
        w->room = room;
    }
    if (w->count >= 0xFFFF) /* not that one: their number has two bytes, too */
        return 0;
    w->old_number[w->count] = (unsigned short)old;
    w->new_number[old] = (unsigned short)w->count;
    return (unsigned)w->count++;
}

/* A letter such as Ą can be made of others. Those have to come along, under their new numbers. */
static int take_parts(work *w, size_t start, size_t length)
{
    enum { WORDS = 1, SCALE = 8, MORE_PARTS = 0x20, TWO_SCALES = 0x40, MATRIX = 0x80 };
    table *to = &w->new[GLYF];
    size_t at = 10;
    unsigned flags;

    do {
        unsigned number;
        if (at + 4 > length)
            return 0;
        flags = get16(to, start + at);
        number = new_number_of(w, get16(to, start + at + 2));
        if (number == 0)
            return 0;
        set16(to, start + at + 2, number);
        at += 4 + (flags & WORDS ? 4 : 2);
        at += flags & SCALE ? 2 : flags & TWO_SCALES ? 4 : flags & MATRIX ? 8 : 0;
    } while (flags & MORE_PARTS);
    return at <= length;
}

enum { BOX_MOST = 200 }; /* bytes, for the first glyph, which is ours */

/* 0 if the font is damaged. */
static int take_glyph(work *w, unsigned old)
{
    int is_long = get16(&w->old[HEAD], 50) != 0;
    size_t entry = is_long ? 4 : 2;
    const table *loca = &w->old[LOCA];
    table *to = &w->new[GLYF];
    size_t from, end, start = to->length;

    if ((old + 2) * entry > loca->length)
        return 0;
    from = is_long ? get32(loca, old * 4) : 2 * (size_t)get16(loca, old * 2);
    end = is_long ? get32(loca, old * 4 + 4) : 2 * (size_t)get16(loca, old * 2 + 2);
    if (from > end || end > w->old[GLYF].length || (end > from && end - from < 10))
        return 0;
    if (from == end) /* a space */
        return 1;
    /* Each glyph is taken once. So together they can only be larger than the old table if it says
     * of many of them that they are the same large one. */
    if (start + (end - from) > w->old[GLYF].length + 4 * (size_t)w->count + BOX_MOST)
        return 0;
    add(to, w->old[GLYF].bytes + from, end - from);
    if (to->is_failed || ((get16(to, start) & 0x8000) && !take_parts(w, start, end - from)))
        return 0;
    pad(to);
    return 1;
}

/* The box for letters that the font does not have: the first glyph of every font. */
typedef struct {
    int count;
    int points[8][2];
} box;

static void box_point(void *to, long x, long y)
{
    box *b = to;

    if (b->count < 8) {
        b->points[b->count][0] = (int)(x / 3);
        b->points[b->count++][1] = (int)(y / 3);
    }
}

static void box_curve(void *to, long x1, long y1, long x2, long y2, long x, long y)
{
    (void)x1, (void)y1, (void)x2, (void)y2;
    box_point(to, x, y); /* there is none */
}

static void add_box(work *w)
{
    table *to = &w->new[GLYF];
    box b = {0};
    tti_pen pen = {box_point, box_point, box_curve, &b};

    tti_face_draw((tti_face *)w->face, (tti_shape){0}, &pen);
    add16(to, 2); /* outlines */
    add16(to, (unsigned)b.points[0][0]);
    add16(to, (unsigned)b.points[2][1]);
    add16(to, (unsigned)b.points[1][0]);
    add16(to, (unsigned)b.points[0][1]);
    add16(to, 3); /* the last points of both */
    add16(to, 7);
    add16(to, 0); /* no instructions */
    for (int i = 0; i < 8; i++)
        add(to, "\1", 1); /* a corner, whose place takes two bytes each way */
    for (int axis = 0; axis < 2; axis++)
        for (int i = 0; i < 8; i++)
            add16(to, (unsigned)(b.points[i][axis] - (i == 0 ? 0 : b.points[i - 1][axis])));
    pad(to);
}

/* ---- Tables ---- */

static int load(work *w)
{
    for (int i = 0; i < TABLES; i++) {
        int is_needed = i != CMAP && i != CVT && i != FPGM && i != PREP;
        int error = i == CMAP ? 0
                              : tti_face_table(w->face, names[i], &w->old[i].bytes,
                                               &w->old[i].length);
        if (error == TT_ERROR_MEMORY || (error != 0 && is_needed))
            return error;
    }
    w->old_count = (int)get16(&w->old[MAXP], 4);
    w->old_metrics = (int)get16(&w->old[HHEA], 34);
    if (w->old[HEAD].length < HEAD_LEAST || w->old[HHEA].length < HHEA_LENGTH ||
        w->old[MAXP].length < MAXP_LEAST || w->old_count == 0 || w->old_metrics == 0 ||
        w->old[HMTX].length < (size_t)w->old_metrics * 4)
        return TT_ERROR_SYSTEM;
    w->new_number = calloc((size_t)w->old_count, sizeof *w->new_number);
    return w->new_number == NULL ? TT_ERROR_MEMORY : 0;
}

static void add_metrics(work *w, int number)
{
    const table *from = &w->old[HMTX];
    size_t old = w->old_number[number];
    size_t last = (size_t)w->old_metrics - 1;

    if (number == 0) {
        add16(&w->new[HMTX], (unsigned)(w->face->line / 2));
        add16(&w->new[HMTX], get16(&w->new[GLYF], 2)); /* its left edge */
    } else if (old <= last) {
        add16(&w->new[HMTX], get16(from, old * 4));
        add16(&w->new[HMTX], get16(from, old * 4 + 2));
    } else { /* from here on, all are as wide as the last one */
        add16(&w->new[HMTX], get16(from, last * 4));
        add16(&w->new[HMTX], get16(from, (last + 1) * 4 + (old - last - 1) * 2));
    }
}

static int add_glyphs(work *w)
{
    add_box(w);
    add32(&w->new[LOCA], 0);
    add32(&w->new[LOCA], (uint32_t)w->new[GLYF].length);
    add_metrics(w, 0);
    /* The list grows while it is worked off: parts of letters come at its end. */
    for (int i = 1; i < w->count; i++) {
        if (!take_glyph(w, w->old_number[i]))
            return w->new[GLYF].is_failed ? TT_ERROR_MEMORY : TT_ERROR_SYSTEM;
        add32(&w->new[LOCA], (uint32_t)w->new[GLYF].length);
        add_metrics(w, i);
    }
    return 0;
}

/* From the byte to the letter, in the two ways that programs look for it in a font that does
 * not say which letters it has: as a byte, and as a character from 0xF000 on. */
static void add_cmap(work *w, const unsigned short *numbers)
{
    enum { START = 4 + 2 * 8, FIRST_LENGTH = 6 + 256, SEGMENTS = 2, SECOND_LENGTH = 32 + 512 };
    table *to = &w->new[CMAP];

    add16(to, 0);
    add16(to, 2);
    add16(to, 1); /* Macintosh, Roman */
    add16(to, 0);
    add32(to, START);
    add16(to, 3); /* Windows, symbols */
    add16(to, 0);
    add32(to, START + FIRST_LENGTH);

    add16(to, 0); /* one byte for each. A number above 255 does not fit: see the other one */
    add16(to, FIRST_LENGTH);
    add16(to, 0);
    for (int i = 0; i < 256; i++)
        add(to, &(unsigned char){(unsigned char)(numbers[i] > 255 ? 0 : numbers[i])}, 1);

    add16(to, 4); /* in pieces: one for ours, and one that marks the end */
    add16(to, SECOND_LENGTH);
    add16(to, 0);
    add16(to, 2 * SEGMENTS);
    add16(to, 4); /* these three are for a quick search */
    add16(to, 1);
    add16(to, 0);
    add16(to, 0xF0FF);
    add16(to, 0xFFFF);
    add16(to, 0);
    add16(to, 0xF000);
    add16(to, 0xFFFF);
    add16(to, 0);
    add16(to, 1);
    add16(to, 4); /* the numbers follow, so many bytes behind this place */
    add16(to, 0);
    for (int i = 0; i < 256; i++)
        add16(to, numbers[i]);
}

static void add_small_tables(work *w)
{
    static const int copied[] = {CVT, FPGM, HEAD, HHEA, MAXP, PREP};
    table *maxp = &w->new[MAXP];

    for (size_t i = 0; i < sizeof copied / sizeof *copied; i++)
        add(&w->new[copied[i]], w->old[copied[i]].bytes, w->old[copied[i]].length);
    set32(&w->new[HEAD], 8, 0);  /* the sum over everything comes at the end */
    set16(&w->new[HEAD], 50, 1); /* loca has long numbers */
    set16(&w->new[HHEA], 34, (unsigned)w->count);
    set16(maxp, 4, (unsigned)w->count);
    /* Our box has eight points and two outlines. */
    if (get16(maxp, 6) < 8)
        set16(maxp, 6, 8);
    if (get16(maxp, 8) < 2)
        set16(maxp, 8, 2);
}

static uint32_t sum_of(const table *t, size_t from)
{
    uint32_t sum = 0;

    for (size_t at = from; at < t->length; at += 4)
        sum += get32(t, at);
    return sum;
}

/* All tables behind each other, and before them a list of what is where. */
static int join(work *w, unsigned char **bytes, size_t *length)
{
    table file = {0};
    size_t place;
    size_t head = 0;
    unsigned count = 0;
    unsigned power = 0;

    for (int i = 0; i < TABLES; i++) {
        count += w->new[i].length > 0;
        if (w->new[i].is_failed)
            return TT_ERROR_MEMORY;
    }
    place = 12 + 16 * (size_t)count;
    add32(&file, 0x00010000);
    add16(&file, count);
    while (2u << power <= count)
        power++;
    add16(&file, 16u << power); /* for a quick search: the largest power of 2 in the count */
    add16(&file, power);
    add16(&file, 16 * count - (16u << power));
    for (int i = 0; i < TABLES; i++) {
        size_t real = w->new[i].length;
        if (real == 0)
            continue;
        pad(&w->new[i]);
        head = i == HEAD ? place : head;
        add(&file, names[i], 4);
        add32(&file, sum_of(&w->new[i], 0));
        add32(&file, (uint32_t)place);
        add32(&file, (uint32_t)real);
        place += w->new[i].length;
    }
    for (int i = 0; i < TABLES; i++)
        add(&file, w->new[i].bytes, w->new[i].length);
    if (file.is_failed) {
        free(file.bytes);
        return TT_ERROR_MEMORY;
    }
    set32(&file, head + 8, 0xB1B0AFBAu - sum_of(&file, 0));
    *bytes = file.bytes;
    *length = file.length;
    return 0;
}

int tti_truetype_part(const tti_face *face, const tti_shape *letters, unsigned char **bytes,
                      size_t *length)
{
    work w = {.face = face, .count = 1};
    unsigned short numbers[256] = {0};
    int error = load(&w);

    /* The box is the first one. */
    if (error == 0) {
        w.room = 256;
        w.old_number = calloc((size_t)w.room, sizeof *w.old_number);
        error = w.old_number == NULL ? TT_ERROR_MEMORY : 0;
    }
    for (int i = 0; i < 256 && error == 0; i++) {
        if (letters[i].code == 0 || letters[i].glyph == 0)
            continue;
        numbers[i] = (unsigned short)new_number_of(&w, (unsigned)letters[i].glyph);
        if (numbers[i] == 0)
            error = TT_ERROR_SYSTEM;
    }
    if (error == 0)
        error = add_glyphs(&w);
    if (error == 0) {
        add_cmap(&w, numbers);
        add_small_tables(&w);
        error = join(&w, bytes, length);
    }
    for (int i = 0; i < TABLES; i++) {
        free(w.old[i].bytes);
        free(w.new[i].bytes);
    }
    free(w.new_number);
    free(w.old_number);
    return error;
}
