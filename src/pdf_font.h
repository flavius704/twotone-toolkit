/* The fonts of a PDF file. Each letter that is used gets a byte in one of them, its own if it
 * can, so that a page needs about as much room as its text. When 220 are used, the next font
 * begins. All of them are written at the end, when it is known which letters they have. */
#ifndef TTI_PDF_FONT_H
#define TTI_PDF_FONT_H

#include "face.h"
#include "pdf_file.h"

typedef struct {
    int face;
    int number; /* of its object */
    tti_shape letters[256]; /* for each byte. Code 0: not used */
} tti_pdf_font;

typedef struct {
    int32_t code;
    int face; /* and 1, so that 0 is an unused place */
    int font;
    int byte;
} tti_pdf_letter;

typedef struct {
    const tti_faces *faces;
    tti_pdf_font *all;
    int count, room;
    tti_pdf_letter *letters; /* a table to look them up in */
    int letters_used, letters_room;
    int is_failed;
} tti_pdf_fonts;

/* The font, which has the name /F and its number, and the byte in it. */
tti_pdf_letter tti_pdf_find_letter(tti_pdf_fonts *fonts, int face, tti_shape shape);
/* Writes them. Their objects have numbers then. */
void tti_pdf_write_fonts(tti_pdf_file *pdf, tti_pdf_fonts *fonts);
void tti_pdf_fonts_free(tti_pdf_fonts *fonts);

#endif
