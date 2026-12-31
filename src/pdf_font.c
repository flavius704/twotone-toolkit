#include "pdf_font.h"
#include "truetype.h"
#include "twotone.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

/* ---- A byte for each letter ---- */

/* Bytes that have a meaning of their own in a text, or are easily lost, are left out. Plain
 * letters keep their byte. */
static int free_byte(const tti_pdf_font *font, int32_t code)
{
    enum { OTHERS_FIRST = 128, SECOND_END = 32, SECOND_FIRST = 14 };

    if (code >= 32 && code < 127)
        return font->letters[code].code == 0 ? (int)code : -1;
    for (int i = OTHERS_FIRST; i < 256; i++)
        if (font->letters[i].code == 0)
            return i;
    for (int i = SECOND_FIRST; i < SECOND_END; i++)
        if (font->letters[i].code == 0)
            return i;
    return -1;
}

static tti_pdf_letter *find_place(tti_pdf_letter *letters, int room, int face, int32_t code)
{
    unsigned at = ((unsigned)code * 64u + (unsigned)face) * 2654435761u >> 8;

    while (letters[at % (unsigned)room].face != 0 &&
           (letters[at % (unsigned)room].code != code ||
            letters[at % (unsigned)room].face != face + 1))
        at++;
    return &letters[at % (unsigned)room];
}

/* Room for one more in the table, which is never more than half full. */
static int make_room(tti_pdf_fonts *fonts)
{
    int room = fonts->letters_room == 0 ? 1024 : 2 * fonts->letters_room;
    tti_pdf_letter *larger;

    if (2 * (fonts->letters_used + 1) <= fonts->letters_room)
        return 1;
    larger = calloc((size_t)room, sizeof *larger);
    if (larger == NULL)
        return 0;
    for (int i = 0; i < fonts->letters_room; i++) {
        const tti_pdf_letter *old = &fonts->letters[i];
        if (old->face != 0)
            *find_place(larger, room, old->face - 1, old->code) = *old;
    }
    free(fonts->letters);
    fonts->letters = larger;
    fonts->letters_room = room;
    return 1;
}

static int add_font(tti_pdf_fonts *fonts, int face)
{
    if (fonts->count == fonts->room) {
        int room = 2 * fonts->room + 4;
        tti_pdf_font *larger = realloc(fonts->all, (size_t)room * sizeof *larger);
        if (larger == NULL)
            return 0;
        fonts->all = larger;
        fonts->room = room;
    }
    fonts->all[fonts->count++] = (tti_pdf_font){.face = face};
    return 1;
}

/* The last font of this face is the only one that can have a place. */
static int find_font(tti_pdf_fonts *fonts, int face, int32_t code, int *byte)
{
    for (int i = fonts->count - 1; i >= 0; i--) {
        if (fonts->all[i].face != face)
            continue;
        *byte = free_byte(&fonts->all[i], code);
        if (*byte >= 0)
            return i;
        break;
    }
    if (!add_font(fonts, face))
        return -1;
    *byte = free_byte(&fonts->all[fonts->count - 1], code);
    return fonts->count - 1;
}

tti_pdf_letter tti_pdf_find_letter(tti_pdf_fonts *fonts, int face, tti_shape shape)
{
    static const tti_pdf_letter none;
    tti_pdf_letter *place;
    int font, byte;

    if (fonts->is_failed || !make_room(fonts)) {
        fonts->is_failed = 1;
        return none;
    }
    place = find_place(fonts->letters, fonts->letters_room, face, shape.code);
    if (place->face != 0)
        return *place;
    font = find_font(fonts, face, shape.code, &byte);
    if (font < 0) {
        fonts->is_failed = 1;
        return none;
    }
    *place = (tti_pdf_letter){shape.code, face + 1, font, byte};
    fonts->letters_used++;
    fonts->all[font].letters[byte] = shape;
    return *place;
}

void tti_pdf_fonts_free(tti_pdf_fonts *fonts)
{
    free(fonts->all);
    free(fonts->letters);
    *fonts = (tti_pdf_fonts){0};
}

/* ---- What all of them have ---- */

/* Says which letter each byte is. Without it, "ąčę" could not be copied or found. */
static void write_meanings(tti_pdf_file *pdf, int number, const tti_pdf_font *font)
{
    enum { BLOCK = 100 }; /* more are not allowed in one */
    int bytes[256];
    int count = 0;

    for (int i = 0; i < 256; i++)
        if (font->letters[i].code != 0)
            bytes[count++] = i;
    tti_pdf_stream(pdf, number, "");
    tti_put(pdf, "/CIDInit /ProcSet findresource begin\n12 dict begin\nbegincmap\n"
                 "/CIDSystemInfo << /Registry (Adobe) /Ordering (UCS) /Supplement 0 >> def\n"
                 "/CMapName /Adobe-Identity-UCS def\n/CMapType 2 def\n"
                 "1 begincodespacerange\n<00> <FF>\nendcodespacerange\n");
    for (int i = 0; i < count; i++) {
        int32_t code = font->letters[bytes[i]].code;
        if (i % BLOCK == 0)
            tti_put(pdf, "%d beginbfchar\n", count - i < BLOCK ? count - i : BLOCK);
        if (code >= TTI_NO_LETTER)
            code = 0xFFFD;
        if (code >= 0x10000)
            tti_put(pdf, "<%02X> <%04X%04X>\n", (unsigned)bytes[i],
                    (unsigned)(0xD7C0 + (code >> 10)), (unsigned)(0xDC00 + (code & 0x3FF)));
        else
            tti_put(pdf, "<%02X> <%04X>\n", (unsigned)bytes[i], (unsigned)code);
        if (i % BLOCK == BLOCK - 1 || i == count - 1)
            tti_put(pdf, "endbfchar\n");
    }
    tti_put(pdf, "endcmap\nCMapName currentdict /CMap defineresource pop\nend\nend");
    tti_pdf_stream_end(pdf);
}

/* With units of the font for 1000 of the file, or 0: the font has the same units. */
static void write_widths(tti_pdf_file *pdf, const tti_pdf_font *font, int units)
{
    int first = 0;
    int last = 255;

    while (first < 255 && font->letters[first].code == 0)
        first++;
    while (last > first && font->letters[last].code == 0)
        last--;
    tti_put(pdf, "/FirstChar %d /LastChar %d\n/Widths [", first, last);
    for (int i = first; i <= last; i++) {
        int advance = font->letters[i].code == 0 ? 0 : font->letters[i].advance;
        if (units == 0)
            tti_put_decimal(pdf, 3 * (int64_t)advance, 0);
        else
            tti_put_decimal(pdf, tti_ratio(advance, 1000000, units), 3);
        if (i % 16 == 15)
            tti_put(pdf, "\n");
    }
    tti_put(pdf, "]\n");
}

/* ---- Letters as shapes: PDF calls it Type 3 ---- */

typedef struct {
    tti_pdf_file *pdf;
    long left, right, bottom, top;
    int is_empty;
    int is_open; /* a part of the shape */
} shape_writer;

static void see(shape_writer *w, long x, long y)
{
    if (w->is_empty) {
        w->left = w->right = x;
        w->bottom = w->top = y;
        w->is_empty = 0;
    }
    w->left = x < w->left ? x : w->left;
    w->right = x > w->right ? x : w->right;
    w->bottom = y < w->bottom ? y : w->bottom;
    w->top = y > w->top ? y : w->top;
}

static void see_point(void *to, long x, long y) { see(to, x, y); }

static void see_curve(void *to, long x1, long y1, long x2, long y2, long x, long y)
{
    see(to, x1, y1);
    see(to, x2, y2);
    see(to, x, y);
}

static void write_move(void *to, long x, long y)
{
    shape_writer *w = to;

    tti_put(w->pdf, "%s%ld %ld m\n", w->is_open ? "h\n" : "", x, y);
    w->is_open = 1;
}

static void write_line(void *to, long x, long y)
{
    tti_put(((shape_writer *)to)->pdf, "%ld %ld l\n", x, y);
}

static void write_curve(void *to, long x1, long y1, long x2, long y2, long x, long y)
{
    tti_put(((shape_writer *)to)->pdf, "%ld %ld %ld %ld %ld %ld c\n", x1, y1, x2, y2, x, y);
}

static void write_shape(tti_pdf_file *pdf, int number, tti_face *face, tti_shape shape)
{
    shape_writer w = {.pdf = pdf, .is_empty = 1};
    tti_pen look = {see_point, see_point, see_curve, &w};
    tti_pen write = {write_move, write_line, write_curve, &w};

    tti_face_draw(face, shape, &look);
    tti_pdf_stream(pdf, number, "");
    tti_put(pdf, "%ld 0 %ld %ld %ld %ld d1\n", 3L * shape.advance, w.left, w.bottom, w.right,
            w.top);
    if (!w.is_empty) {
        tti_face_draw(face, shape, &write);
        tti_put(pdf, "h f");
    }
    tti_pdf_stream_end(pdf);
}

static void write_as_shapes(tti_pdf_file *pdf, tti_face *face, const tti_pdf_font *font,
                            int meanings)
{
    int numbers[256] = {0};

    for (int i = 0; i < 256; i++) {
        if (font->letters[i].code == 0)
            continue;
        numbers[i] = tti_pdf_number(pdf);
        write_shape(pdf, numbers[i], face, font->letters[i]);
    }
    tti_pdf_object(pdf, font->number);
    tti_put(pdf, "<< /Type /Font /Subtype /Type3 /FontBBox [0 0 0 0]\n/FontMatrix [");
    for (int i = 0; i < 6; i++) /* one third of a unit */
        tti_put_decimal(pdf, i == 0 || i == 3 ? tti_ratio(1, 1000000000000, 3 * face->em) : 0, 12);
    tti_put(pdf, "]\n/Resources << >> /ToUnicode %d 0 R\n/Encoding << /Differences [", meanings);
    for (int i = 0; i < 256; i++)
        if (numbers[i] != 0)
            tti_put(pdf, "%d /l%d\n", i, i);
    tti_put(pdf, "] >>\n/CharProcs <<");
    for (int i = 0; i < 256; i++)
        if (numbers[i] != 0)
            tti_put(pdf, "/l%d %d 0 R\n", i, numbers[i]);
    tti_put(pdf, ">>\n");
    write_widths(pdf, font, 0);
    tti_put(pdf, ">>\nendobj\n");
}

/* ---- TrueType, as it is ---- */

/* The mark in front says that it is only a part. It has to differ between them. */
static void write_name(tti_pdf_file *pdf, const tti_face *face, int number)
{
    enum { MARK = 6, NAME_MOST = 100 };
    const char *name = tti_face_real_name(face);
    int count = 0;

    tti_put(pdf, "/");
    for (int i = 0; i < MARK; i++, number /= 26)
        tti_put(pdf, "%c", 'A' + number % 26);
    tti_put(pdf, "+");
    for (; *name != '\0' && count < NAME_MOST; name++) {
        if ((*name >= 'a' && *name <= 'z') || (*name >= 'A' && *name <= 'Z') ||
            (*name >= '0' && *name <= '9') || *name == '-') {
            tti_put(pdf, "%c", *name);
            count++;
        }
    }
    tti_put(pdf, "%s\n", count == 0 ? "Font" : "");
}

static void write_as_truetype(tti_pdf_file *pdf, const tti_face *face, const tti_pdf_font *font,
                              int meanings, const unsigned char *bytes, size_t length)
{
    int file = tti_pdf_number(pdf);
    int about = tti_pdf_number(pdf);
    int64_t ascent = tti_ratio(face->ascent, 1000, face->em);
    int64_t line = tti_ratio(face->line, 1000, face->em);
    char words[40];

    snprintf(words, sizeof words, "/Length1 %lu ", (unsigned long)length);
    tti_pdf_stream(pdf, file, words);
    tti_put_bytes(pdf, bytes, length);
    tti_pdf_stream_end(pdf);
    tti_pdf_object(pdf, about);
    tti_put(pdf, "<< /Type /FontDescriptor /FontName ");
    write_name(pdf, face, font->number);
    /* Flag 4: it says itself which letter belongs to which byte. */
    tti_put(pdf, "/Flags 4 /ItalicAngle 0 /StemV 80 /FontBBox [0 %ld %ld %ld]\n"
                 "/Ascent %ld /Descent %ld /CapHeight %ld /FontFile2 %d 0 R >>\nendobj\n",
            (long)(ascent - line), (long)line, (long)ascent, (long)ascent, (long)(ascent - line),
            (long)ascent, file);
    tti_pdf_object(pdf, font->number);
    tti_put(pdf, "<< /Type /Font /Subtype /TrueType /BaseFont ");
    write_name(pdf, face, font->number);
    tti_put(pdf, "/FontDescriptor %d 0 R /ToUnicode %d 0 R\n", about, meanings);
    write_widths(pdf, font, face->em);
    tti_put(pdf, ">>\nendobj\n");
}

void tti_pdf_write_fonts(tti_pdf_file *pdf, tti_pdf_fonts *fonts)
{
    for (int i = 0; i < fonts->count && pdf->error == 0; i++) {
        tti_pdf_font *font = &fonts->all[i];
        tti_face *face = fonts->faces->all[font->face];
        int meanings = tti_pdf_number(pdf);
        unsigned char *bytes = NULL;
        size_t length;

        font->number = tti_pdf_number(pdf);
        write_meanings(pdf, meanings, font);
        /* If its file is damaged, FreeType can perhaps still read the shapes. */
        if (tti_face_is_embeddable(face) &&
            tti_truetype_part(face, font->letters, &bytes, &length) == 0)
            write_as_truetype(pdf, face, font, meanings, bytes, length);
        else
            write_as_shapes(pdf, face, font, meanings);
        free(bytes);
    }
}
