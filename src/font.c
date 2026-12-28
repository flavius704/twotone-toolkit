#include "font.h"
#include "system_font.h"

#include <limits.h>

const unsigned char *tti_font_letter(const tti_font *font, int32_t code)
{
    int first = 0;
    int last = font->letters - 1;

    /* The font has pictures for control characters. In a text they are a
     * mistake, and should look like one. */
    if (code < 32 || code == 127)
        return NULL;
    while (first <= last) {
        int middle = first + (last - first) / 2;
        if (font->codes[middle] == code)
            return font->bits + (size_t)middle * (size_t)(font->height * (font->width / 8));
        if (font->codes[middle] < code)
            first = middle + 1;
        else
            last = middle - 1;
    }
    return NULL;
}

int32_t tti_next_character(const char **text)
{
    const unsigned char *bytes = (const unsigned char *)*text;
    int32_t code = bytes[0];
    int32_t least;
    int more;

    if (code == 0)
        return 0;
    *text += 1;
    if (code < 0x80)
        return code;
    if (code >= 0xC2 && code <= 0xDF) {
        more = 1;
        least = 0x80;
        code &= 0x1F;
    } else if (code >= 0xE0 && code <= 0xEF) {
        more = 2;
        least = 0x800;
        code &= 0x0F;
    } else if (code >= 0xF0 && code <= 0xF4) {
        more = 3;
        least = 0x10000;
        code &= 0x07;
    } else {
        return -1;
    }
    for (int i = 1; i <= more; i++) {
        if ((bytes[i] & 0xC0) != 0x80) /* also stops at the end of the text */
            return -1;
        code = code * 64 + (bytes[i] & 0x3F);
    }
    if (code < least || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF))
        return -1;
    *text += more;
    return code;
}

int tti_text_length(const char *text)
{
    int length = 0;

    while (tti_next_character(&text) != 0 && length < INT_MAX)
        length++;
    return length;
}

int tti_letter_width(const tti_font *font, int32_t code)
{
    const tti_letter *letter;

    if (font->outlines == NULL)
        return font->width;
    letter = tti_system_letter(font, code, 1);
    return letter->found ? letter->advance : font->height / 2; /* a box */
}

int tti_fitting_width(const tti_font *font, const char *text, int room)
{
    int width = 0;
    int32_t code;

    while ((code = tti_next_character(&text)) != 0) {
        int next = width + tti_letter_width(font, code);
        if (next > room)
            break;
        width = next;
    }
    return width;
}

int tti_text_width(const tti_font *font, const char *text)
{
    int width = 0;
    int32_t code;

    while (width < TTI_TEXT_WIDTH_MOST && (code = tti_next_character(&text)) != 0)
        width += tti_letter_width(font, code);
    return width < TTI_TEXT_WIDTH_MOST ? width : TTI_TEXT_WIDTH_MOST;
}
