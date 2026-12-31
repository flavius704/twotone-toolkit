/* The lowest layer of a PDF file: numbered objects one after another, and at the end the list
 * that says where each of them is. Nothing is kept in memory but that list. */
#ifndef TTI_PDF_FILE_H
#define TTI_PDF_FILE_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef struct {
    FILE *file;
    int64_t at;        /* bytes written */
    int64_t *places;   /* of the objects, from 1 */
    int count, room;
    int length_number; /* of the object for the length of the stream that is being written */
    int64_t stream;    /* where that starts */
    int error;         /* the first one, or 0. After it, nothing is written any more */
    int system_error;  /* errno, if the system did not take the bytes */
} tti_pdf_file;

#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
void tti_put(tti_pdf_file *pdf, const char *format, ...);
void tti_put_bytes(tti_pdf_file *pdf, const void *bytes, size_t length);
/* A number with so many places after the point: 12500 with 3 is 12.5. A space follows. */
void tti_put_decimal(tti_pdf_file *pdf, int64_t number, int places);
/* A text for people, in Unicode. */
void tti_put_title(tti_pdf_file *pdf, const char *text);

/* The number for an object that comes later, or 0 after an error. */
int tti_pdf_number(tti_pdf_file *pdf);
/* Here it comes. */
void tti_pdf_object(tti_pdf_file *pdf, int number);
/* An object that is followed by bytes. words belongs into its dictionary, and can be "". */
void tti_pdf_stream(tti_pdf_file *pdf, int number, const char *words);
void tti_pdf_stream_end(tti_pdf_file *pdf);
/* The list, and the end of the file. */
void tti_pdf_file_end(tti_pdf_file *pdf, int catalog, int info);

/* a * b / c, rounded, without an overflow in between as long as the result is a sane one. */
int64_t tti_ratio(int64_t a, int64_t b, int64_t c);

#endif
