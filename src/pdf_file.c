#include "pdf_file.h"
#include "font.h"
#include "twotone.h"

#include <errno.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdlib.h>

static void fail(tti_pdf_file *pdf, int error)
{
    if (pdf->error == 0) {
        pdf->error = error;
        pdf->system_error = error == TT_ERROR_SYSTEM ? errno : 0;
    }
}

void tti_put(tti_pdf_file *pdf, const char *format, ...)
{
    va_list values;
    int count;

    if (pdf->error != 0)
        return;
    va_start(values, format);
    count = vfprintf(pdf->file, format, values);
    va_end(values);
    if (count < 0)
        fail(pdf, TT_ERROR_SYSTEM);
    else
        pdf->at += count;
}

void tti_put_bytes(tti_pdf_file *pdf, const void *bytes, size_t length)
{
    if (pdf->error != 0 || length == 0)
        return;
    if (fwrite(bytes, 1, length, pdf->file) != length)
        fail(pdf, TT_ERROR_SYSTEM);
    else
        pdf->at += (int64_t)length;
}

void tti_put_decimal(tti_pdf_file *pdf, int64_t number, int places)
{
    int64_t one = 1;

    for (int i = 0; i < places; i++)
        one *= 10;
    while (places > 0 && number % 10 == 0) {
        number /= 10;
        one /= 10;
        places--;
    }
    if (number < 0)
        tti_put(pdf, "-");
    number = number < 0 ? -number : number;
    if (places == 0)
        tti_put(pdf, "%" PRId64 " ", number);
    else
        tti_put(pdf, "%" PRId64 ".%0*" PRId64 " ", number / one, places, number % one);
}

int64_t tti_ratio(int64_t a, int64_t b, int64_t c)
{
    int64_t whole = a / c;
    int64_t rest = a % c;

    /* rest is smaller than c, so this fits if b * c does. */
    return whole * b + (2 * rest * b + (rest * b < 0 ? -c : c)) / (2 * c);
}

void tti_put_title(tti_pdf_file *pdf, const char *text)
{
    int32_t code;

    tti_put(pdf, "<FEFF");
    while ((code = tti_next_character(&text)) != 0) {
        if (code < 0)
            code = 0xFFFD;
        if (code >= 0x10000)
            tti_put(pdf, "%04X%04X", (unsigned)(0xD7C0 + (code >> 10)),
                    (unsigned)(0xDC00 + (code & 0x3FF)));
        else
            tti_put(pdf, "%04X", (unsigned)code);
    }
    tti_put(pdf, ">");
}

/* ---- Objects ---- */

int tti_pdf_number(tti_pdf_file *pdf)
{
    if (pdf->error != 0)
        return 0;
    if (pdf->count + 1 >= pdf->room) {
        int room = 2 * pdf->room + 256;
        int64_t *larger = pdf->room > INT32_MAX / 4
                              ? NULL
                              : realloc(pdf->places, (size_t)room * sizeof *larger);
        if (larger == NULL) {
            fail(pdf, TT_ERROR_MEMORY);
            return 0;
        }
        pdf->places = larger;
        pdf->room = room;
    }
    pdf->places[++pdf->count] = 0;
    return pdf->count;
}

void tti_pdf_object(tti_pdf_file *pdf, int number)
{
    if (pdf->error != 0)
        return;
    pdf->places[number] = pdf->at;
    tti_put(pdf, "%d 0 obj\n", number);
}

/* How long it gets is known only at its end, so that is an object of its own behind it. */
void tti_pdf_stream(tti_pdf_file *pdf, int number, const char *words)
{
    pdf->length_number = tti_pdf_number(pdf);
    tti_pdf_object(pdf, number);
    tti_put(pdf, "<< %s/Length %d 0 R >>\nstream\n", words, pdf->length_number);
    pdf->stream = pdf->at;
}

void tti_pdf_stream_end(tti_pdf_file *pdf)
{
    int64_t length = pdf->at - pdf->stream;

    tti_put(pdf, "\nendstream\nendobj\n");
    tti_pdf_object(pdf, pdf->length_number);
    tti_put(pdf, "%" PRId64 "\nendobj\n", length);
}

void tti_pdf_file_end(tti_pdf_file *pdf, int catalog, int info)
{
    static const int64_t farthest = 9999999999; /* the list has ten digits for a place */
    int64_t start = pdf->at;

    if (pdf->error != 0)
        return;
    if (start > farthest) {
        errno = EFBIG;
        fail(pdf, TT_ERROR_SYSTEM);
        return;
    }
    tti_put(pdf, "xref\n0 %d\n0000000000 65535 f \n", pdf->count + 1);
    for (int i = 1; i <= pdf->count; i++)
        tti_put(pdf, "%010" PRId64 " 00000 n \n", pdf->places[i]);
    tti_put(pdf, "trailer\n<< /Size %d /Root %d 0 R /Info %d 0 R >>\nstartxref\n%" PRId64
                 "\n%%%%EOF\n", pdf->count + 1, catalog, info, start);
    if (pdf->error == 0 && fflush(pdf->file) != 0)
        fail(pdf, TT_ERROR_SYSTEM);
}
