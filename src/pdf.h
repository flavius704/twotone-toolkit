/* Makes a PDF file from drawings, page after page. Text stays text, and lines stay lines. The
 * whole file is never in memory: only which letters were used, and where things are. */
#ifndef TTI_PDF_H
#define TTI_PDF_H

#include "drawing.h"
#include "pdf_file.h"

typedef struct tti_pdf tti_pdf;

/* The faces are those that the drawings mean, and have to stay until the end. The file stays
 * the caller's. NULL if there is no memory. */
tti_pdf *tti_pdf_new(FILE *file, const tti_faces *faces);
void tti_pdf_free(tti_pdf *pdf);

/* All lengths are thousandths of a millimetre, and y goes down from the upper edge. */
typedef struct {
    int width, height; /* of the area, as the program knows it */
    int x, y;          /* where it is on the page */
    int shown_width;   /* and how wide there: the same, or it is made smaller or larger */
} tti_placed;

void tti_pdf_page(tti_pdf *pdf, int width, int height);
/* The page lies across on paper that stands: its top is at the left edge of the paper. Before
 * tti_pdf_turn(), and before anything is drawn. */
void tti_pdf_across(tti_pdf *pdf);
void tti_pdf_turn(tti_pdf *pdf); /* the page stands on its head. Before anything is drawn */
void tti_pdf_draw(tti_pdf *pdf, const tti_drawing *drawing, const tti_placed *placed);
void tti_pdf_page_end(tti_pdf *pdf);
/* Writes the end of the file. title can be "". */
void tti_pdf_finish(tti_pdf *pdf, const char *title);
/* 0, or the first error of all this. For TT_ERROR_SYSTEM, *system_error is errno. */
int tti_pdf_error(const tti_pdf *pdf, int *system_error);

#endif
