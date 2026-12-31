/* Makes PDF files without a window, and looks at them from inside: the numbers in the file, the
 * places of its objects, and the fonts that were cut down. check_pdf.py looks at them from
 * outside, with other people's programs.
 * Usage: test_pdf [FOLDER FONT TEXT_FILE NAME]: writes the text into FOLDER/NAME.pdf */
#include "check.h"
#include "font.h"
#include "pdf.h"
#include "pdf_font.h"
#include "random.h"
#include "truetype.h"
#include "twotone.h"
#ifdef TWOTONE_TRUETYPE
#include "font_libraries.h"
#endif

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const tti_placed a4 = {180000, 267000, 20000, 15000, 180000};

static void add_text(tti_drawing *drawing, int face, int size, int x, int y, const char *text,
                     int length)
{
    tti_drawing_add(drawing, &(tti_drawn){.what = TTI_DRAWN_TEXT,
                                          .numbers = {face, size, 0, x, y},
                                          .length = length,
                                          .bytes = (const unsigned char *)text});
}

/* ---- Numbers ---- */

static const char *decimal(int64_t number, int places)
{
    static char text[100];
    tti_pdf_file pdf = {.file = tmpfile()};
    size_t length;

    tti_put_decimal(&pdf, number, places);
    rewind(pdf.file);
    length = fread(text, 1, sizeof text - 1, pdf.file);
    text[length] = '\0';
    CHECK(pdf.at == (int64_t)length && pdf.error == 0);
    fclose(pdf.file);
    return text;
}

static void check_numbers(void)
{
    CHECK(strcmp(decimal(0, 3), "0 ") == 0);
    CHECK(strcmp(decimal(12500, 3), "12.5 ") == 0);
    CHECK(strcmp(decimal(-12005, 3), "-12.005 ") == 0);
    CHECK(strcmp(decimal(-5, 3), "-0.005 ") == 0);
    CHECK(strcmp(decimal(7000, 3), "7 ") == 0);
    CHECK(strcmp(decimal(750000000, 9), "0.75 ") == 0);
    CHECK(tti_ratio(10, 1, 4) == 3 && tti_ratio(-10, 1, 4) == -3 && tti_ratio(9, 1, 4) == 2);
    CHECK(tti_ratio(180000, INT64_C(1000000000) * 72, INT64_C(25400) * 180000) == 2834646);
    CHECK(tti_ratio(INT64_C(3000000000000), 1000, 3000) == INT64_C(1000000000000));
}

/* ---- Text ---- */

static void check_text(void)
{
    tti_faces faces = {0};
    tti_face *face;
    int number;

    CHECK(tti_faces_find(&faces, "", &number) == 0);
    face = faces.all[number];
    CHECK(tti_walk_width(face, 16, "abc", 3) == 24 && tti_walk_width(face, 32, "abc", 3) == 48);
    CHECK(tti_walk_width(face, 1000, "a", 1) == 500 && tti_walk_width(face, 1, "a", 1) == 1);
    CHECK(tti_walk_width(face, 16, "\t", 1) == 64 && tti_walk_width(face, 16, "ab\tc", 4) == 72);
    CHECK(tti_walk_width(face, 16, "12345678\t", 9) == 128);
    /* An accent has no width, an invalid byte and a zero are boxes. */
    CHECK(tti_walk_width(face, 16, "e\xCC\x8C", 3) == 8);
    CHECK(tti_walk_width(face, 16, "\xFF\0a", 3) == 24);
    CHECK(tti_walk_width(face, 16, "\xC4", 1) == 8);
    CHECK(tti_walk_fitting(face, 16, "one two three", 13, 1000) == 13);
    CHECK(tti_walk_fitting(face, 16, "one two three", 13, 8 * 7) == 8);
    CHECK(tti_walk_fitting(face, 16, "one two three", 13, 8 * 6) == 4);
    CHECK(tti_walk_fitting(face, 16, "onetwothree", 11, 8 * 6) == 6);
    CHECK(tti_walk_fitting(face, 16, "one", 3, 0) == 1);
    CHECK(tti_walk_fitting(face, 16, "", 0, 9) == 0);
    CHECK(tti_walk_fitting(face, 16, "\xC4\x85\xC4\x85", 4, 8) == 2);
    CHECK(tti_walk_fitting(face, 1000000, "one", 3, 2147483647) == 3);
    tti_faces_free(&faces);
}

/* ---- The whole file ---- */

static char *read_all(FILE *file, long *length)
{
    char *bytes;

    fseek(file, 0, SEEK_END);
    *length = ftell(file);
    rewind(file);
    bytes = calloc(1, (size_t)*length + 1);
    if (bytes == NULL || fread(bytes, 1, (size_t)*length, file) != (size_t)*length)
        exit(2);
    return bytes;
}

static int occurs(const char *bytes, long length, const char *what)
{
    int count = 0;
    size_t size = strlen(what);

    for (long i = 0; i + (long)size <= length; i++)
        count += memcmp(bytes + i, what, size) == 0;
    return count;
}

/* The list at the end has to lead to each object, and no place can be left out. */
static void check_objects(const char *bytes, long length)
{
    const char *end = bytes + length;
    const char *start = NULL;
    long list = 0;
    int count = 0;

    for (const char *c = end - 9; c > bytes && start == NULL; c--)
        if (memcmp(c, "startxref", 9) == 0)
            start = c;
    CHECK(start != NULL && sscanf(start, "startxref %ld", &list) == 1);
    CHECK(sscanf(bytes + list, "xref 0 %d", &count) == 1 && count > 5);
    list = strstr(bytes + list, "f \n") + 3 - bytes;
    for (int i = 1; i < count; i++) {
        char expected[40];
        long at = strtol(bytes + list + 20 * (i - 1), NULL, 10);
        snprintf(expected, sizeof expected, "%d 0 obj\n", i);
        CHECK(at > 0 && at < length && strncmp(bytes + at, expected, strlen(expected)) == 0);
    }
}

static void check_file(void)
{
    enum { PAGES = 1000 };
    tti_faces faces = {0};
    tti_drawing drawing = {0};
    FILE *file = tmpfile();
    tti_pdf *pdf = tti_pdf_new(file, &faces);
    char *bytes;
    long length;
    int number, system_error;

    CHECK(tti_faces_find(&faces, "", &number) == 0);
    for (int i = 0; i < PAGES; i++) {
        char text[100];
        tti_drawing_clear(&drawing);
        snprintf(text, sizeof text, "Page (%d) \\ \xC4\x85", i);
        for (int line = 0; line < 60; line++)
            add_text(&drawing, number, 16, 0, line * 16, text, (int)strlen(text));
        tti_pdf_page(pdf, 210000, 297000);
        tti_pdf_draw(pdf, &drawing, &a4);
        tti_pdf_page_end(pdf);
    }
    tti_pdf_finish(pdf, "Test (\xC4\x85)");
    CHECK(tti_pdf_error(pdf, &system_error) == 0);
    bytes = read_all(file, &length);
    CHECK(strncmp(bytes, "%PDF-1.4\n", 9) == 0 && strcmp(bytes + length - 6, "%%EOF\n") == 0);
    CHECK(occurs(bytes, length, "/Type /Page /Parent") == PAGES);
    CHECK(occurs(bytes, length, "/MediaBox [0 0 595.276 841.89 ]") == PAGES);
    CHECK(occurs(bytes, length, "[(Page \\(999\\) \\\\ \x80)]TJ") == 60);
    CHECK(occurs(bytes, length, "/Title <FEFF005400650073007400200028010500") == 1);
    check_objects(bytes, length);
    /* About as much as the text, and the font once. */
    CHECK(length < PAGES * 60 * 45);
    free(bytes);
    tti_pdf_free(pdf);
    fclose(file);
    tti_faces_free(&faces);
    tti_drawing_free(&drawing);
}

/* A disk that is full. */
static void check_full(void)
{
    FILE *file = fopen("/dev/full", "wb");
    tti_faces faces = {0};
    tti_pdf *pdf;
    int system_error;

    if (file == NULL)
        return;
    pdf = tti_pdf_new(file, &faces);
    tti_pdf_page(pdf, 210000, 297000);
    tti_pdf_page_end(pdf);
    tti_pdf_finish(pdf, "");
    CHECK(tti_pdf_error(pdf, &system_error) == TT_ERROR_SYSTEM && system_error != 0);
    tti_pdf_free(pdf);
    fclose(file);
}

/* A page that stands on its head: that is said before anything else on it. If it also lies across,
 * that comes first, and the paper stands. */
static void check_turned(int is_across)
{
    tti_faces faces = {0};
    tti_drawing drawing = {0};
    FILE *file = tmpfile();
    tti_pdf *pdf = tti_pdf_new(file, &faces);
    const char *turn;
    char *bytes;
    long length;
    int number, system_error;

    CHECK(tti_faces_find(&faces, "", &number) == 0);
    add_text(&drawing, number, 16, 0, 0, "turned", 6);
    tti_pdf_page(pdf, is_across ? 297000 : 210000, is_across ? 210000 : 297000);
    if (is_across)
        tti_pdf_across(pdf);
    tti_pdf_turn(pdf);
    tti_pdf_draw(pdf, &drawing, &a4);
    tti_pdf_page_end(pdf);
    tti_pdf_finish(pdf, "");
    CHECK(tti_pdf_error(pdf, &system_error) == 0);
    bytes = read_all(file, &length);
    CHECK(occurs(bytes, length, "/MediaBox [0 0 595.276 841.89 ]") == 1);
    turn = bytes;
    if (is_across) {
        turn = strstr(bytes, "0 1 -1 0 595.276 0 cm");
        CHECK(turn != NULL && strstr(turn, "-1 0 0 -1 841.89 595.276 cm") != NULL);
    } else {
        CHECK(occurs(bytes, length, "-1 0 0 -1 595.276 841.89 cm") == 1);
    }
    turn = strstr(bytes, "-1 0 0 -1 ");
    CHECK(turn != NULL && strstr(turn, "[(turned)]TJ") != NULL);
    check_objects(bytes, length);
    free(bytes);
    tti_pdf_free(pdf);
    fclose(file);
    tti_faces_free(&faces);
    tti_drawing_free(&drawing);
}

/* More letters than fit into one font, and every kind of thing that can be drawn, with numbers
 * that make no sense. */
static void check_much(void)
{
    static const int32_t odd[] = {0, 1, -1, 2147483647, -2147483647 - 1, 100000, 7};
    tti_faces faces = {0};
    tti_drawing drawing = {0};
    FILE *file = tmpfile();
    tti_pdf *pdf = tti_pdf_new(file, &faces);
    char *bytes;
    long length;
    int number, system_error;

    CHECK(tti_faces_find(&faces, "", &number) == 0);
    for (int code = 0x80; code < 0x800; code++)
        add_text(&drawing, number, 16, 0, 0,
                 (char[]){(char)(0xC0 | code >> 6), (char)(0x80 | (code & 0x3F))}, 2);
    for (int i = 0; i < 7 * 7 * 7; i++) {
        int32_t a = odd[i % 7], b = odd[i / 7 % 7], c = odd[i / 49];
        int32_t size = c < 0 ? 0 : c;
        tti_drawing_add(&drawing, &(tti_drawn){.what = TTI_DRAWN_LINE,
                                               .numbers = {a, b, c, a, size, 0xABCDEF}});
        tti_drawing_add(&drawing, &(tti_drawn){.what = TTI_DRAWN_BOX,
                                               .numbers = {a, b, size, size, i % 3 - 1, 0}});
        tti_drawing_add(&drawing, &(tti_drawn){.what = TTI_DRAWN_UNITS,
                                               .numbers = {a < 0 ? 0 : a, a <= 0 ? 0 : size}});
        add_text(&drawing, number, size % 1000000 + 1, a, b, "x\ty", 3);
    }
    tti_drawing_add(&drawing, &(tti_drawn){.what = TTI_DRAWN_PICTURE,
                                           .numbers = {0, 0, 10, 10, 9, 1, 0},
                                           .length = 2,
                                           .bytes = (const unsigned char *)"\xFF\x80"});
    tti_pdf_page(pdf, 210000, 297000);
    tti_pdf_draw(pdf, &drawing, &a4);
    tti_pdf_page_end(pdf);
    tti_pdf_finish(pdf, "");
    CHECK(tti_pdf_error(pdf, &system_error) == 0);
    bytes = read_all(file, &length);
    CHECK(occurs(bytes, length, "/Subtype /Type3") == 1920 / 146 + 1);
    CHECK(occurs(bytes, length, "/ImageMask true") == 1);
    check_objects(bytes, length);
    free(bytes);
    tti_pdf_free(pdf);
    fclose(file);
    tti_faces_free(&faces);
    tti_drawing_free(&drawing);
}

/* ---- One page with everything on it ---- */

/* Every kind of thing in a place of its own. Whoever changes how pages are written has to look at
 * the new file, and stores it only if it is right:
 *     test_pdf STORED DRAWN; pdftoppm -r 96 -png DRAWN page */
static void draw_everything(tti_drawing *drawing, int number)
{
    static const unsigned char arrow[] = {0x10, 0x30, 0x7F, 0xFF, 0x7F, 0x30, 0x10, 0x00};
    static const unsigned char colours[] = {255, 0, 0, 0, 255, 0, 0, 0, 255, 0, 0, 0};
    static const char *const texts[] = {
        "The Quick Wood Elf (\\) \xC4\x84\xC4\x8D\xC4\x97", "tab\tstop\t|", "12345678\t|",
        "no letter: \xF0\x9F\x98\x80, no text: \xFF"};

    for (int i = 0; i < 4; i++)
        add_text(drawing, number, 16 << (i == 0), 0, 40 * i, texts[i], (int)strlen(texts[i]));
    for (int i = 0; i < 4; i++) {
        tti_drawing_add(drawing, &(tti_drawn){.what = TTI_DRAWN_BOX,
                                              .numbers = {i * 60, 160, 50, 30, i * 4 - 1, 0}});
        tti_drawing_add(drawing, &(tti_drawn){.what = TTI_DRAWN_LINE,
                                              .numbers = {i * 60, 200, i * 60 + 50, 230, i * 3,
                                                          0x0080FF}});
    }
    tti_drawing_add(drawing, &(tti_drawn){.what = TTI_DRAWN_PICTURE,
                                          .numbers = {0, 240, 80, 40, 8, 8, 0xFF0000},
                                          .length = sizeof arrow,
                                          .bytes = arrow});
    tti_drawing_add(drawing, &(tti_drawn){.what = TTI_DRAWN_PICTURE,
                                          .numbers = {100, 240, 40, 40, 2, 2, -1},
                                          .length = sizeof colours,
                                          .bytes = colours});
    /* Half as large, and from here on in other units. */
    tti_drawing_add(drawing, &(tti_drawn){.what = TTI_DRAWN_UNITS, .numbers = {1360, 2018}});
    add_text(drawing, number, 16, 0, 600, "half as large", 13);
    tti_drawing_add(drawing, &(tti_drawn){.what = TTI_DRAWN_BOX,
                                          .numbers = {0, 620, 100, 60, 4, 0}});
}

static void check_page(const char *stored, const char *drawn)
{
    tti_faces faces = {0};
    tti_drawing drawing = {0};
    FILE *file = fopen(drawn, "w+b");
    FILE *right = fopen(stored, "rb");
    tti_pdf *pdf = file == NULL ? NULL : tti_pdf_new(file, &faces);
    char *bytes, *right_bytes;
    long length, right_length;
    int number, error;

    if (pdf == NULL || tti_faces_find(&faces, "", &number) != 0) {
        CHECK(!"the file can be made");
        return;
    }
    draw_everything(&drawing, number);
    tti_pdf_page(pdf, 210000, 297000);
    tti_pdf_draw(pdf, &drawing, &a4);
    tti_pdf_page_end(pdf);
    tti_pdf_finish(pdf, "Page (1)");
    CHECK(tti_pdf_error(pdf, &error) == 0 && fflush(file) == 0);
    CHECK(right != NULL);
    if (right != NULL) {
        bytes = read_all(file, &length);
        right_bytes = read_all(right, &right_length);
        CHECK(length == right_length && memcmp(bytes, right_bytes, (size_t)length) == 0);
        free(bytes);
        free(right_bytes);
        fclose(right);
    }
    tti_pdf_free(pdf);
    fclose(file);
    tti_faces_free(&faces);
    tti_drawing_free(&drawing);
}

/* ---- The cut-down font ---- */

#ifdef TWOTONE_TRUETYPE

static const char letters_text[] = "The Quick Wood Elf 0123 (\\) \xC4\x84\xC4\x8C\xC4\x98\xC4\x96"
                                   "\xC4\xAE\xC5\xA0\xC5\xB2\xC5\xAA\xC5\xBD\xC4\x85\xC4\x8D"
                                   "\xC4\x99\xC4\x97\xC4\xAF\xC5\xA1\xC5\xB3\xC5\xAB\xC5\xBE";

static void choose_letters(tti_face *face, tti_shape *letters)
{
    const char *text = letters_text;
    int32_t code;
    int other = 128;

    memset(letters, 0, 256 * sizeof *letters);
    while ((code = tti_next_character(&text)) > 0)
        letters[code < 128 ? code : other++] = tti_face_shape(face, code);
}

static int same_outline(FT_Face a, unsigned glyph_a, FT_Face b, unsigned glyph_b)
{
    const FT_Outline *first = &a->glyph->outline;
    const FT_Outline *second = &b->glyph->outline;

    return tti_use.Load_Glyph(a, glyph_a, FT_LOAD_NO_SCALE) == 0 &&
           tti_use.Load_Glyph(b, glyph_b, FT_LOAD_NO_SCALE) == 0 &&
           a->glyph->advance.x == b->glyph->advance.x && first->n_points == second->n_points &&
           first->n_contours == second->n_contours &&
           (first->n_points == 0 ||
            (memcmp(first->points, second->points,
                    (size_t)first->n_points * sizeof *first->points) == 0 &&
             memcmp(first->tags, second->tags, (size_t)first->n_points) == 0));
}

/* What FreeType reads in the small font has to be what it reads in the large one. */
static void check_part(void)
{
    char name[] = "/tmp/twotone-pdf-XXXXXX";
    tti_shape letters[256];
    tti_faces faces = {0};
    unsigned char *bytes;
    size_t length;
    FT_Face small;
    FILE *file;
    int number;

    if (tti_faces_find(&faces, "sans", &number) != 0 ||
        !tti_face_is_embeddable(faces.all[number])) {
        fprintf(stderr, "No TrueType font here: that part is left out\n");
        tti_faces_free(&faces);
        return;
    }
    choose_letters(faces.all[number], letters);
    CHECK(tti_truetype_part(faces.all[number], letters, &bytes, &length) == 0);
    file = fdopen(mkstemp(name), "wb");
    CHECK(fwrite(bytes, 1, length, file) == length && fclose(file) == 0);
    CHECK(tti_use.New_Face(tti_freetype, name, 0, &small) == 0);
    CHECK(small->num_charmaps == 2);
    for (int map = 0; map < small->num_charmaps; map++) {
        int is_symbols = small->charmaps[map]->platform_id == 3;
        small->charmap = small->charmaps[map];
        for (int i = 0; i < 256; i++) {
            unsigned glyph = tti_use.Get_Char_Index(small, (FT_ULong)(is_symbols ? 0xF000 + i : i));
            CHECK((glyph != 0) == (letters[i].glyph != 0));
            CHECK(glyph == 0 || same_outline(faces.all[number]->system,
                                             (unsigned)letters[i].glyph, small, glyph));
        }
    }
    CHECK(tti_use.Load_Glyph(small, 0, FT_LOAD_NO_SCALE) == 0 &&
          small->glyph->outline.n_points == 8);
    tti_use.Done_Face(small);
    unlink(name);
    free(bytes);
    tti_faces_free(&faces);
}

static long large_number(void) { return (long)next_number() << 15 | next_number(); }

/* A font that says of every second letter that it is the whole table of letters. Taking each of
 * them would need as much memory as there is. */
static void check_shared(const tti_faces *faces, int number, char *bytes, long length,
                         const char *name, int fd)
{
    FT_Face good = faces->all[number]->system;
    tti_face face = *faces->all[number];
    unsigned char *table = NULL, *head = NULL, *letters_table = NULL, *part;
    size_t loca = 0, all = 0, size = 0;
    tti_shape letters[256] = {{0}};
    long place = -1;
    FT_Face shared;

    CHECK(tti_face_table(&face, "loca", &table, &loca) == 0 &&
          tti_face_table(&face, "head", &head, &size) == 0 &&
          tti_face_table(&face, "glyf", &letters_table, &all) == 0);
    for (long i = 0; i + (long)loca <= length && place < 0; i++)
        if (memcmp(bytes + i, table, loca) == 0)
            place = i;
    if (place >= 0 && head[51] == 1) { /* with places of 4 bytes */
        for (size_t i = 0; i + 4 <= loca; i += 4)
            for (int byte = 0; byte < 4; byte++)
                bytes[(size_t)place + i + (size_t)byte] =
                    i / 4 % 2 ? (char)((all & ~(size_t)3) >> (24 - 8 * byte)) : 0;
        CHECK(pwrite(fd, bytes, (size_t)length, 0) == length);
        if (tti_use.New_Face(tti_freetype, name, 0, &shared) == 0) {
            face.system = shared;
            for (int i = 1; i < 256; i++)
                letters[i] = (tti_shape){i, 2 * i % (int)good->num_glyphs, 500};
            CHECK(tti_truetype_part(&face, letters, &part, &size) != 0);
            tti_use.Done_Face(shared);
        }
    }
    free(table);
    free(head);
    free(letters_table);
}

/* A small font: its tables are answered instead of those of the real one. Glyph 3 is made of 1
 * and 2, and is the last one, so that whoever reads too far reads outside. */
enum { GLYF, HEAD, HHEA, HMTX, LOCA, MAXP, PREP, SMALL_TABLES };
static struct {
    unsigned char bytes[80];
    size_t length;
} small[SMALL_TABLES];

static void put16(int table, size_t at, unsigned number)
{
    small[table].bytes[at] = (unsigned char)(number >> 8);
    small[table].bytes[at + 1] = (unsigned char)number;
}

static void put_place(int entry, uint32_t place)
{
    int is_long = small[HEAD].bytes[51];

    if (is_long)
        put16(LOCA, (size_t)entry * 4, place >> 16);
    put16(LOCA, (size_t)entry * (is_long ? 4 : 2) + (is_long ? 2 : 0),
          is_long ? place & 0xFFFF : place / 2);
}

static FT_Error load_small(FT_Face face, FT_ULong tag, FT_Long from, FT_Byte *to, FT_ULong *length)
{
    static const char *const names[] = {"glyf", "head", "hhea", "hmtx", "loca", "maxp", "prep"};

    (void)face;
    (void)from;
    for (int i = 0; i < SMALL_TABLES; i++) {
        if (tag != FT_MAKE_TAG(names[i][0], names[i][1], names[i][2], names[i][3]))
            continue;
        if (small[i].length == 0)
            return 1;
        if (to != NULL)
            memcpy(to, small[i].bytes, *length);
        *length = small[i].length;
        return 0;
    }
    return 1;
}

static void make_small(int is_long)
{
    static const unsigned char part[][8] = {{0, 0x21, 0, 1}, {0, 1, 0, 2}}; /* 0x20: one more */
    static const size_t lengths[] = {12 + 12 + 12 + 28, 54, 36, 2 * 4 + 2 * 2, 0, 32, 0};
    static const uint32_t places[] = {0, 12, 24, 36, 64};

    memset(small, 0, sizeof small);
    for (int i = 0; i < SMALL_TABLES; i++)
        small[i].length = lengths[i];
    small[HEAD].bytes[51] = (unsigned char)is_long;
    small[LOCA].length = is_long ? 5 * 4 : 5 * 2;
    for (int i = 0; i < 5; i++)
        put_place(i, places[i]);
    put16(GLYF, 36, 0xFFFF); /* made of others */
    memcpy(small[GLYF].bytes + 46, part, sizeof part);
    put16(HHEA, 34, 2);
    put16(MAXP, 4, 4);
}

/* Each damage alone, so that each check has to find its own. */
static void check_each_damage(void)
{
    enum { NOTHING, LENGTH, NUMBER, PLACE, ONE_MORE };
    static const struct {
        const char *what;
        int kind, table, at; /* for a place, the entry in loca */
        uint32_t value;
    } damages[] = {{"nothing", NOTHING, 0, 0, 0},
                   {"nothing, and one table more", ONE_MORE, PREP, 0, 4},
                   {"a letter that ends behind all", PLACE, LOCA, 4, 66},
                   {"a letter far behind all", PLACE, LOCA, 4, 0xFFF0},
                   {"a letter near the end of all numbers", PLACE, LOCA, 4, 0xFFFFFFF0},
                   {"a letter that ends before it begins", PLACE, LOCA, 4, 34},
                   {"a letter of eight bytes", PLACE, LOCA, 3, 32},
                   {"a first part cut off", PLACE, LOCA, 4, 48},
                   {"a last part cut off", PLACE, LOCA, 4, 60},
                   {"parts without an end", NUMBER, GLYF, 54, 0x21},
                   {"a part that is not there", NUMBER, GLYF, 48, 4},
                   {"a part far from there", NUMBER, GLYF, 48, 0xFFFF},
                   {"places cut off", LENGTH, LOCA, 0, 8},
                   {"a short head", LENGTH, HEAD, 0, 53},
                   {"a short hhea", LENGTH, HHEA, 0, 35},
                   {"a short maxp", LENGTH, MAXP, 0, 31},
                   {"short widths", LENGTH, HMTX, 0, 7},
                   {"no widths", NUMBER, HHEA, 34, 0},
                   {"no letters", NUMBER, MAXP, 4, 0},
                   {"fewer letters", NUMBER, MAXP, 4, 3}};
    tti_shape letters[256] = {{0}};
    tti_faces faces = {0};
    int number;

    letters['x'] = (tti_shape){'x', 3, 500};
    letters['y'] = (tti_shape){'y', 2, 500};
    if (tti_faces_find(&faces, "sans", &number) != 0 || faces.all[number]->system == NULL) {
        fprintf(stderr, "No other font here: the damages one by one are left out\n");
        tti_faces_free(&faces);
        return;
    }
    for (size_t i = 0; i < 2 * sizeof damages / sizeof *damages; i++) {
        int kind = damages[i / 2].kind;
        int wanted = kind == NOTHING || kind == ONE_MORE ? 0 : TT_ERROR_SYSTEM;
        int table = damages[i / 2].table, at = damages[i / 2].at;
        uint32_t value = damages[i / 2].value;
        FT_Error (*real)(FT_Face, FT_ULong, FT_Long, FT_Byte *, FT_ULong *) =
            tti_use.Load_Sfnt_Table;
        unsigned char *part = NULL;
        size_t size;
        int error;
        make_small(i % 2);
        if (kind == LENGTH || kind == ONE_MORE)
            small[table].length = value;
        else if (kind == NUMBER)
            put16(table, (size_t)at, value);
        else if (kind == PLACE)
            put_place(at, value);
        tti_use.Load_Sfnt_Table = load_small;
        error = tti_truetype_part(faces.all[number], letters, &part, &size);
        tti_use.Load_Sfnt_Table = real;
        if (error != wanted)
            fprintf(stderr, "%s, %s places: %d\n", damages[i / 2].what, i % 2 ? "long" : "short",
                    error);
        CHECK(error == wanted);
        /* Seven tables, and for a quick search in them: 4 * 16, 2 times halved, 3 * 16 left. Or
         * eight: 8 * 16, 3 times, nothing left. */
        CHECK(error != 0 || (size > 12 &&
                             memcmp(part + 4, kind == NOTHING ? "\0\7\0\100\0\2\0\60"
                                                              : "\0\10\0\200\0\3\0\0", 8) == 0));
        if (error == 0)
            free(part);
    }
    tti_faces_free(&faces);
}

/* Font files that somebody has damaged. FreeType opens many of them nevertheless. */
static void check_damaged(void)
{
    enum { ROUNDS = 400 };
    char name[] = "/tmp/twotone-pdf-XXXXXX";
    tti_faces faces = {0};
    FT_Face good;
    char *bytes;
    long length;
    int fd = mkstemp(name);
    int opened = 0, made = 0;
    int number;

    CHECK(fd >= 0);
    if (tti_faces_find(&faces, "sans", &number) != 0 ||
        !tti_face_is_embeddable(faces.all[number]))
        goto out;
    good = faces.all[number]->system;
    length = (long)good->stream->size;
    bytes = malloc((size_t)length);
    CHECK(bytes != NULL && good->face_index == 0);
    /* If there is a function, the pointer can be an old one. */
    if (good->stream->read == NULL)
        memcpy(bytes, good->stream->base, (size_t)length);
    else
        CHECK(good->stream->read(good->stream, 0, (unsigned char *)bytes, (size_t)length) ==
              (unsigned long)length);
    for (int round = 0; round < ROUNDS; round++) {
        tti_shape letters[256];
        tti_face face = *faces.all[number];
        FT_Face damaged;
        unsigned char *part;
        size_t size;
        int count = 1 + (int)(next_number() % 8);
        long at[8];
        char old[8];
        for (int i = 0; i < count; i++) {
            /* Half of them in the tables at the beginning, or in what these say. */
            at[i] = (long)(large_number() % (i % 2 ? length : 4000));
            old[i] = bytes[at[i]];
            bytes[at[i]] = (char)next_number();
        }
        if (pwrite(fd, bytes, (size_t)length, 0) != length)
            exit(2);
        if (tti_use.New_Face(tti_freetype, name, 0, &damaged) == 0) {
            opened++;
            face.system = damaged;
            face.known = calloc(1024, sizeof *face.known);
            choose_letters(&face, letters);
            for (int i = 200; i < 256; i++)
                letters[i] = (tti_shape){i, (int)(large_number() % (damaged->num_glyphs + 1)), 500};
            if (round % 16 == 0) /* more than the font has */
                letters[200].glyph = 70000;
            if (tti_truetype_part(&face, letters, &part, &size) == 0) {
                made++;
                free(part);
            }
            free(face.known);
            tti_use.Done_Face(damaged);
        }
        while (count-- > 0)
            bytes[at[count]] = old[count];
    }
    check_shared(&faces, number, bytes, length, name, fd);
    CHECK(opened > ROUNDS / 4 && made > ROUNDS / 8);
    printf("of %d damaged fonts, FreeType opened %d, and %d were cut down\n", ROUNDS, opened, made);
    free(bytes);
out:
    close(fd);
    unlink(name);
    tti_faces_free(&faces);
}

#else

static void check_part(void) {}
static void check_damaged(void) {}
static void check_each_damage(void) {}

#endif

/* ---- For check_pdf.py ---- */

/* The lowest and the highest point of a letter. */
typedef struct {
    long low, high;
} reach;

static void reach_point(void *to, long x, long y)
{
    reach *r = to;

    (void)x;
    r->low = y < r->low ? y : r->low;
    r->high = y > r->high ? y : r->high;
}

/* An H has no curves worth measuring, but some fonts round its corners. */
static void reach_curve(void *to, long x1, long y1, long x2, long y2, long x, long y)
{
    (void)x1, (void)y1, (void)x2, (void)y2;
    reach_point(to, x, y);
}

static int height_of_h(tti_face *face, int size)
{
    reach r = {0, 0};
    const tti_pen pen = {reach_point, reach_point, reach_curve, &r};

    tti_face_draw(face, tti_face_shape(face, 'H'), &pen);
    return (int)((r.high - r.low) * size / (3L * face->line));
}

static int write_file(const char *folder, const char *font, const char *text_file,
                      const char *name, int size)
{
    int rows = 960 / size;
    char path[1000];
    tti_faces faces = {0};
    tti_drawing drawing = {0};
    FILE *file = fopen(text_file, "rb");
    char *text;
    char *line;
    long length;
    tti_pdf *pdf;
    int number, system_error, error;
    int row = 0;

    if (file == NULL || tti_faces_find(&faces, font, &number) != 0)
        return 77;
    text = read_all(file, &length);
    fclose(file);
    snprintf(path, sizeof path, "%s/%s.pdf", folder, name);
    printf("%d %d\n", tti_walk_width(faces.all[number], size, text, (int)strcspn(text, "\n")),
           height_of_h(faces.all[number], size));
    file = fopen(path, "wb");
    if (file == NULL)
        return 2;
    pdf = tti_pdf_new(file, &faces);
    line = text;
    while (*line != '\0') {
        char *end = strchr(line, '\n');
        add_text(&drawing, number, size, 0, row * size, line, (int)(end - line));
        line = end + 1;
        if (++row < rows && *line != '\0')
            continue;
        tti_pdf_page(pdf, 210000, 297000);
        tti_pdf_draw(pdf, &drawing, &a4);
        tti_pdf_page_end(pdf);
        tti_drawing_clear(&drawing);
        row = 0;
    }
    tti_pdf_finish(pdf, name);
    error = tti_pdf_error(pdf, &system_error);
    printf("%s\n", tti_face_is_embeddable(faces.all[number]) ? "TrueType" : "Type 3");
    tti_pdf_free(pdf);
    fclose(file);
    tti_faces_free(&faces);
    tti_drawing_free(&drawing);
    free(text);
    return error == 0 ? 0 : 1;
}

int main(int argc, char **argv)
{
    if (argc == 6)
        return write_file(argv[1], argv[2], argv[3], argv[4], atoi(argv[5]));
    if (argc != 3)
        return 2;
    check_numbers();
    check_text();
    check_file();
    check_full();
    check_turned(0);
    check_turned(1);
    check_much();
    check_page(argv[1], argv[2]);
    check_part();
    check_each_damage();
    check_damaged();
    return CHECK_RESULT();
}
