#include "pdf.h"
#include "pdf_font.h"
#include "twotone.h"

#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

/* A point is 1/72 of an inch, and an inch has 25400 thousandths of a millimetre. */
enum { POINTS = 72, INCH = 25400 };
/* So many places after the point: for places on the page, and for factors. */
enum { FINE = 3, FINEST = 9 };
enum { PER_ONE = 1000, THOUSAND_MILLION = 1000000000 };

/* What has numbers in the file. */
typedef struct {
    int *numbers;
    int count, room;
} number_list;

struct tti_pdf {
    tti_pdf_file file;
    tti_pdf_fonts fonts;
    int tree, resources;
    number_list pages, pictures;
    int width, height; /* of the page */
    int is_across;     /* it lies like that on its paper */
    number_list parts; /* of the page */

    /* What was said last in the part that is being written. */
    const tti_placed *placed;
    int64_t unit; /* how many thousand-millionths of a point a unit of the program is */
    int in_text;
    int face, size, font;
    int64_t text_x, text_y; /* where the last text started, thousandths of a unit */
    int32_t colour;
    int64_t line; /* its width, thousandths of a unit */
};

static void fail(tti_pdf *pdf, int error)
{
    if (pdf->file.error == 0)
        pdf->file.error = error;
}

static void add_number(tti_pdf *pdf, number_list *list, int number)
{
    if (list->count == list->room) {
        int room = 2 * list->room + 64;
        int *larger = realloc(list->numbers, (size_t)room * sizeof *larger);
        if (larger == NULL) {
            fail(pdf, TT_ERROR_MEMORY);
            return;
        }
        list->numbers = larger;
        list->room = room;
    }
    list->numbers[list->count++] = number;
}

tti_pdf *tti_pdf_new(FILE *file, const tti_faces *faces)
{
    tti_pdf *pdf = calloc(1, sizeof *pdf);

    if (pdf == NULL)
        return NULL;
    pdf->file.file = file;
    pdf->fonts.faces = faces;
    pdf->tree = tti_pdf_number(&pdf->file);
    pdf->resources = tti_pdf_number(&pdf->file);
    /* Bytes above 127 tell programs that send files that this one is no text. */
    tti_put(&pdf->file, "%%PDF-1.4\n%%\xE2\xE3\xCF\xD3\n");
    return pdf;
}

void tti_pdf_free(tti_pdf *pdf)
{
    if (pdf == NULL)
        return;
    tti_pdf_fonts_free(&pdf->fonts);
    free(pdf->file.places);
    free(pdf->pages.numbers);
    free(pdf->pictures.numbers);
    free(pdf->parts.numbers);
    free(pdf);
}

int tti_pdf_error(const tti_pdf *pdf, int *system_error)
{
    *system_error = pdf->file.system_error;
    return pdf->file.error;
}

/* ---- Numbers ---- */

static int64_t points(int64_t length) { return tti_ratio(length, POINTS * PER_ONE, INCH); }

static void put_point(tti_pdf *pdf, int64_t length)
{
    tti_put_decimal(&pdf->file, points(length), FINE);
}

static void put_fine(tti_pdf *pdf, int64_t thousandths)
{
    tti_put_decimal(&pdf->file, thousandths, FINE);
}

/* ---- Text ---- */

static void leave_text(tti_pdf *pdf)
{
    if (pdf->in_text)
        tti_put(&pdf->file, "ET\n");
    pdf->in_text = 0;
}

static void set_colour(tti_pdf *pdf, int32_t colour)
{
    if (pdf->colour == colour)
        return;
    pdf->colour = colour;
    for (int stroke = 0; stroke < 2; stroke++) {
        for (int shift = 16; shift >= 0; shift -= 8)
            tti_put_decimal(&pdf->file, tti_ratio(colour >> shift & 0xFF, PER_ONE, 255), FINE);
        tti_put(&pdf->file, stroke ? "RG\n" : "rg ");
    }
}

/* The start of the text, where its letters stand. Places in it count from the last one. */
static void go_to(tti_pdf *pdf, int64_t x, int64_t y)
{
    if (!pdf->in_text) {
        /* y goes down on our page, and the letters must not stand on their heads. */
        tti_put(&pdf->file, "BT 1 0 0 -1 0 0 Tm\n");
        pdf->in_text = 1;
        pdf->text_x = pdf->text_y = 0;
    }
    put_fine(pdf, x - pdf->text_x);
    put_fine(pdf, pdf->text_y - y);
    tti_put(&pdf->file, "Td");
    pdf->text_x = x;
    pdf->text_y = y;
}

static void set_font(tti_pdf *pdf, const tti_face *face, int font, int size)
{
    if (pdf->font == font && pdf->size == size)
        return;
    tti_put(&pdf->file, "/F%d ", font);
    put_fine(pdf, tti_ratio((int64_t)size * PER_ONE, face->em, face->line));
    tti_put(&pdf->file, "Tf");
    pdf->font = font;
    pdf->size = size;
}

/* Letters of one font stand together in brackets. A tab moves on, in thousandths of the size,
 * after a space that a program finds when it copies the text. */
static void draw_text(tti_pdf *pdf, const tti_drawn *drawn)
{
    const int32_t *n = drawn->numbers;
    tti_face *face = pdf->fonts.faces->all[n[0]];
    tti_walk walk = tti_walk_start(face, (const char *)drawn->bytes, (int)drawn->length);
    int is_open = 0;

    set_colour(pdf, n[2]);
    go_to(pdf, (int64_t)n[3] * PER_ONE,
          (int64_t)n[4] * PER_ONE + tti_ratio((int64_t)n[1] * PER_ONE, face->ascent, face->line));
    while (tti_walk_next(&walk)) {
        int is_tab = walk.code == '\t';
        tti_shape shape = is_tab ? tti_face_shape(face, ' ') : walk.shape;
        tti_pdf_letter letter = tti_pdf_find_letter(&pdf->fonts, n[0], shape);
        if (!is_open || letter.font != pdf->font) {
            if (is_open)
                tti_put(&pdf->file, ")]TJ");
            set_font(pdf, face, letter.font, n[1]);
            tti_put(&pdf->file, "[(");
            is_open = 1;
        }
        if (letter.byte == '(' || letter.byte == ')' || letter.byte == '\\')
            tti_put(&pdf->file, "\\");
        tti_put_bytes(&pdf->file, &(unsigned char){(unsigned char)letter.byte}, 1);
        if (is_tab && walk.advance != shape.advance) {
            tti_put(&pdf->file, ")");
            tti_put_decimal(&pdf->file,
                            tti_ratio(shape.advance - walk.advance, PER_ONE * PER_ONE, face->em),
                            FINE);
            tti_put(&pdf->file, "(");
        }
    }
    tti_put(&pdf->file, is_open ? ")]TJ\n" : "\n");
}

/* ---- Lines and boxes ---- */

/* 0 is as thin as it can still be seen on paper: a tenth of a millimetre, whatever the units
 * are. That is 0.283 points. */
static int64_t line_width(const tti_pdf *pdf, int32_t width)
{
    enum { THINNEST = 283465 };

    return width > 0 ? (int64_t)width * PER_ONE
                     : tti_ratio(THINNEST, (int64_t)PER_ONE * PER_ONE,
                                 pdf->unit > 0 ? pdf->unit : 1);
}

static void set_line(tti_pdf *pdf, int64_t width)
{
    if (pdf->line == width)
        return;
    put_fine(pdf, width);
    tti_put(&pdf->file, "w ");
    pdf->line = width;
}

static void draw_line(tti_pdf *pdf, const tti_drawn *drawn)
{
    const int32_t *n = drawn->numbers;

    leave_text(pdf);
    set_colour(pdf, n[5]);
    set_line(pdf, line_width(pdf, n[4]));
    tti_put(&pdf->file, "%d %d m %d %d l S\n", (int)n[0], (int)n[1], (int)n[2], (int)n[3]);
}

/* The line of a box lies inside of it. */
static void draw_box(tti_pdf *pdf, const tti_drawn *drawn)
{
    const int32_t *n = drawn->numbers;
    int64_t line = n[4] < 0 ? 0 : line_width(pdf, n[4]);
    int is_filled = n[4] < 0 || 2 * line >= (int64_t)n[2] * PER_ONE ||
                    2 * line >= (int64_t)n[3] * PER_ONE;

    leave_text(pdf);
    set_colour(pdf, n[5]);
    if (is_filled)
        line = 0;
    else
        set_line(pdf, line);
    put_fine(pdf, (int64_t)n[0] * PER_ONE + line / 2);
    put_fine(pdf, (int64_t)n[1] * PER_ONE + line / 2);
    put_fine(pdf, (int64_t)n[2] * PER_ONE - line);
    put_fine(pdf, (int64_t)n[3] * PER_ONE - line);
    tti_put(&pdf->file, is_filled ? "re f\n" : "re S\n");
}

/* ---- Pictures ---- */

/* They are objects of their own, so they come before the part of the page that shows them. */
static void write_pictures(tti_pdf *pdf, const tti_drawing *drawing)
{
    size_t at = 0;
    tti_drawn drawn;

    while (tti_drawing_next(drawing, &at, &drawn)) {
        char words[200];
        int number;
        if (drawn.what != TTI_DRAWN_PICTURE)
            continue;
        number = tti_pdf_number(&pdf->file);
        snprintf(words, sizeof words, "/Type /XObject /Subtype /Image /Width %d /Height %d %s ",
                 (int)drawn.numbers[4], (int)drawn.numbers[5],
                 drawn.numbers[6] < 0 ? "/ColorSpace /DeviceRGB /BitsPerComponent 8"
                                      : "/ImageMask true /BitsPerComponent 1 /Decode [1 0]");
        tti_pdf_stream(&pdf->file, number, words);
        tti_put_bytes(&pdf->file, drawn.bytes, (size_t)drawn.length);
        tti_pdf_stream_end(&pdf->file);
        add_number(pdf, &pdf->pictures, number);
    }
}

static void draw_picture(tti_pdf *pdf, const tti_drawn *drawn, int number)
{
    const int32_t *n = drawn->numbers;

    leave_text(pdf);
    if (n[6] >= 0)
        set_colour(pdf, n[6]);
    /* A picture fills the square from 0 to 1, with its first row at the top. */
    tti_put(&pdf->file, "q %d 0 0 -%d %d %" PRId64 " cm /P%d Do Q\n", (int)n[2], (int)n[3],
            (int)n[0], (int64_t)n[1] + n[3], number);
}

/* ---- Pages ---- */

/* From here on, the program's units count, with 0 in the upper left corner of the area. */
static void set_units(tti_pdf *pdf, int32_t width, int32_t height)
{
    const tti_placed *p = pdf->placed;
    int64_t shown_height = tti_ratio(p->height, p->shown_width, p->width);

    if (width <= 0 || height <= 0) /* 96 of them are an inch */
        pdf->unit = tti_ratio(p->shown_width, (int64_t)THOUSAND_MILLION * 3 / 4, p->width);
    else if ((int64_t)p->width * height <= (int64_t)p->height * width)
        pdf->unit = tti_ratio(p->shown_width, (int64_t)THOUSAND_MILLION * POINTS,
                              (int64_t)INCH * width);
    else
        pdf->unit = tti_ratio(shown_height, (int64_t)THOUSAND_MILLION * POINTS,
                              (int64_t)INCH * height);
    leave_text(pdf);
    tti_put(&pdf->file, "Q q ");
    put_point(pdf, p->x);
    put_point(pdf, (int64_t)pdf->height - p->y - shown_height);
    put_point(pdf, p->shown_width);
    put_point(pdf, shown_height);
    tti_put(&pdf->file, "re W n ");
    tti_put_decimal(&pdf->file, pdf->unit, FINEST);
    tti_put(&pdf->file, "0 0 ");
    tti_put_decimal(&pdf->file, -pdf->unit, FINEST);
    put_point(pdf, p->x);
    put_point(pdf, (int64_t)pdf->height - p->y);
    tti_put(&pdf->file, "cm 1 J\n"); /* the ends of lines are round */
    pdf->colour = 0;
    pdf->line = PER_ONE;
    pdf->font = -1;
}

void tti_pdf_page(tti_pdf *pdf, int width, int height)
{
    pdf->width = width;
    pdf->height = height;
    pdf->parts.count = 0;
    pdf->is_across = 0;
}

/* Everything after it is turned, and then moved by so much. */
static void turn(tti_pdf *pdf, const char *how, int x, int y)
{
    int part = tti_pdf_number(&pdf->file);

    add_number(pdf, &pdf->parts, part);
    tti_pdf_stream(&pdf->file, part, "");
    tti_put(&pdf->file, "%s ", how);
    put_point(pdf, x);
    put_point(pdf, y);
    tti_put(&pdf->file, "cm");
    tti_pdf_stream_end(&pdf->file);
}

void tti_pdf_across(tti_pdf *pdf)
{
    pdf->is_across = 1;
    turn(pdf, "0 1 -1 0", pdf->height, 0);
}

void tti_pdf_turn(tti_pdf *pdf)
{
    turn(pdf, "-1 0 0 -1", pdf->width, pdf->height);
}

void tti_pdf_draw(tti_pdf *pdf, const tti_drawing *drawing, const tti_placed *placed)
{
    int part;
    int picture = pdf->pictures.count;
    size_t at = 0;
    tti_drawn drawn;

    if (drawing->is_failed)
        fail(pdf, TT_ERROR_MEMORY);
    write_pictures(pdf, drawing);
    if (pdf->file.error != 0)
        return;
    part = tti_pdf_number(&pdf->file);
    add_number(pdf, &pdf->parts, part);
    pdf->placed = placed;
    tti_pdf_stream(&pdf->file, part, "");
    tti_put(&pdf->file, "q ");
    set_units(pdf, 0, 0);
    while (tti_drawing_next(drawing, &at, &drawn)) {
        switch (drawn.what) {
        case TTI_DRAWN_UNITS: set_units(pdf, drawn.numbers[0], drawn.numbers[1]); break;
        case TTI_DRAWN_TEXT: draw_text(pdf, &drawn); break;
        case TTI_DRAWN_LINE: draw_line(pdf, &drawn); break;
        case TTI_DRAWN_BOX: draw_box(pdf, &drawn); break;
        case TTI_DRAWN_PICTURE: draw_picture(pdf, &drawn, picture++); break;
        default: break;
        }
    }
    leave_text(pdf);
    tti_put(&pdf->file, "Q");
    tti_pdf_stream_end(&pdf->file);
    if (pdf->fonts.is_failed)
        fail(pdf, TT_ERROR_MEMORY);
}

void tti_pdf_page_end(tti_pdf *pdf)
{
    int number = tti_pdf_number(&pdf->file);

    add_number(pdf, &pdf->pages, number);
    tti_pdf_object(&pdf->file, number);
    tti_put(&pdf->file, "<< /Type /Page /Parent %d 0 R /Resources %d 0 R /MediaBox [0 0 ",
            pdf->tree, pdf->resources);
    put_point(pdf, pdf->is_across ? pdf->height : pdf->width);
    put_point(pdf, pdf->is_across ? pdf->width : pdf->height);
    tti_put(&pdf->file, "]\n/Contents [");
    for (int i = 0; i < pdf->parts.count; i++)
        tti_put(&pdf->file, "%d 0 R ", pdf->parts.numbers[i]);
    tti_put(&pdf->file, "] >>\nendobj\n");
}

/* All pages share this list. */
static void write_resources(tti_pdf *pdf)
{
    tti_pdf_object(&pdf->file, pdf->resources);
    tti_put(&pdf->file, "<< /Font <<");
    for (int i = 0; i < pdf->fonts.count; i++)
        tti_put(&pdf->file, "/F%d %d 0 R\n", i, pdf->fonts.all[i].number);
    tti_put(&pdf->file, ">> /XObject <<");
    for (int i = 0; i < pdf->pictures.count; i++)
        tti_put(&pdf->file, "/P%d %d 0 R\n", i, pdf->pictures.numbers[i]);
    tti_put(&pdf->file, ">> >>\nendobj\n");
}

void tti_pdf_finish(tti_pdf *pdf, const char *title)
{
    int catalog, info;

    tti_pdf_write_fonts(&pdf->file, &pdf->fonts);
    write_resources(pdf);
    tti_pdf_object(&pdf->file, pdf->tree);
    tti_put(&pdf->file, "<< /Type /Pages /Count %d /Kids [", pdf->pages.count);
    for (int i = 0; i < pdf->pages.count; i++)
        tti_put(&pdf->file, "%d 0 R\n", pdf->pages.numbers[i]);
    tti_put(&pdf->file, "] >>\nendobj\n");
    catalog = tti_pdf_number(&pdf->file);
    tti_pdf_object(&pdf->file, catalog);
    tti_put(&pdf->file, "<< /Type /Catalog /Pages %d 0 R >>\nendobj\n", pdf->tree);
    info = tti_pdf_number(&pdf->file);
    tti_pdf_object(&pdf->file, info);
    tti_put(&pdf->file, "<< /Producer (TwoTone) /Title ");
    tti_put_title(&pdf->file, title);
    tti_put(&pdf->file, " >>\nendobj\n");
    tti_pdf_file_end(&pdf->file, catalog, info);
}
