#include "font.h"
#include "system_font.h"

#include <limits.h>
#include <string.h>

const tti_font *tti_font_doubled(void)
{
    static tti_font doubled;

    doubled = tti_font_normal;
    doubled.width *= 2;
    doubled.height *= 2;
    doubled.times = 2;
    return &doubled;
}

int tti_built_in_size(int size)
{
    int middle = (tti_font_normal.height + tti_font_large.height) / 2;

    return size < middle ? tti_font_normal.height : tti_font_large.height;
}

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
            return font->bits + (size_t)middle * (size_t)(font->height / font->times *
                                                          (font->width / font->times / 8));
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

int32_t tti_next_within(const char **text, const char *end)
{
    char last[5] = {0};
    const char *at = last;
    int32_t code;

    if (end == NULL)
        return tti_next_character(text);
    if (*text < end && **text == '\0') {
        (*text)++;
        return -1;
    }
    if (end - *text >= 4)
        return tti_next_character(text);
    memcpy(last, *text, (size_t)(end - *text));
    code = tti_next_character(&at);
    *text += at - last;
    return code;
}

int tti_text_length(const char *text)
{
    int length = 0;

    while (tti_next_character(&text) != 0 && length < INT_MAX)
        length++;
    return length;
}

int tti_is_mark(int32_t code)
{
    return code >= 0x300 &&
           (code <= 0x36F || (code >= 0x483 && code <= 0x489) ||
            (code >= 0x1AB0 && code <= 0x1AFF) || (code >= 0x1DC0 && code <= 0x1DFF) ||
            (code >= 0x20D0 && code <= 0x20FF) || (code >= 0xFE20 && code <= 0xFE2F));
}

int tti_plain_letters(const char *text, const char *end)
{
    enum { TOGETHER = 32 };
    const char *at = text;

    while (end - at >= TOGETHER) {
        unsigned others = 0;
        /* Without a way out in the middle, a compiler can do all of them at once. */
        for (int i = 0; i < TOGETHER; i++)
            others |= (unsigned char)(at[i] - ' ') >= 0x7F - ' ';
        if (others)
            break;
        at += TOGETHER;
    }
    return (int)(at - text);
}

int tti_letter_width(const tti_font *font, int32_t code)
{
    if (font->outlines != NULL)
        return tti_system_letter_width(font, code);
    return tti_is_mark(code) && tti_font_letter(font, code) != NULL ? 0 : font->width;
}

int tti_fitting_bytes(const tti_font *font, const char *text, int room)
{
    const char *at = text;
    int width = 0;

    for (;;) {
        const char *next = at;
        int32_t code = tti_next_character(&next);
        if (code == 0 || (width += tti_letter_width(font, code)) > room)
            return (int)(at - text);
        at = next;
    }
}

static int width_until(const tti_font *font, const char *text, const char *end)
{
    int width = 0;
    int32_t code;

    while (width < TTI_TEXT_WIDTH_MOST && (code = tti_next_within(&text, end)) != 0)
        width += tti_letter_width(font, code);
    return width < TTI_TEXT_WIDTH_MOST ? width : TTI_TEXT_WIDTH_MOST;
}

int tti_drawn_width(const tti_font *font, const char *text, int bytes, int scale)
{
    const char *end = text + bytes;
    int pixels = 0;

    while (pixels < TTI_TEXT_WIDTH_MOST && text < end) {
        int32_t code = tti_next_within(&text, end);
        pixels += font->outlines == NULL ? tti_letter_width(font, code) * scale
                                         : tti_system_letter(font, code, scale)->advance;
    }
    return (pixels + scale - 1) / scale;
}

int tti_text_width(const tti_font *font, const char *text)
{
    return width_until(font, text, NULL);
}

int tti_part_width(const tti_font *font, const char *text, int bytes)
{
    return width_until(font, text, text + bytes);
}

const char *tti_line(const tti_font *font, const char *text, int room, int *bytes)
{
    const char *at = text;
    const char *space = NULL;
    int width = 0;

    for (;;) {
        const char *here = at;
        int32_t code = tti_next_character(&at);
        if (code == 0 || code == '\n') {
            *bytes = (int)(here - text);
            return code == 0 ? NULL : at;
        }
        width = width < TTI_TEXT_WIDTH_MOST ? width + tti_letter_width(font, code) : width;
        /* A space may stick out: nobody sees it. */
        if (code == ' ')
            space = here;
        else if (width > room && space != NULL) {
            *bytes = (int)(space - text);
            return space + 1;
        }
    }
}
