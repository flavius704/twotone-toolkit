#include "check.h"
#include "font.h"

#include <string.h>

static void check_utf8(void)
{
    const char *good = "aą€😀";
    const char *text = good;
    const char *broken[] = {
        "\x80", "\xC3", "\xC0\x80", "\xE2\x82", "\xE0\x80\x80", "\xED\xA0\x80",
        "\xF4\x90\x80\x80", "\xF8\x88\x80\x80\x80", "\xFF", "\xF0\x9F\x98",
    };

    CHECK(tti_next_character(&text) == 'a');
    CHECK(tti_next_character(&text) == 0x105);
    CHECK(tti_next_character(&text) == 0x20AC);
    CHECK(tti_next_character(&text) == 0x1F600);
    CHECK(tti_next_character(&text) == 0);
    CHECK(tti_next_character(&text) == 0); /* does not walk past the end */
    CHECK(text == good + strlen(good));
    CHECK(tti_text_length(good) == 4);

    for (size_t i = 0; i < sizeof broken / sizeof *broken; i++) {
        text = broken[i];
        CHECK(tti_next_character(&text) == -1);
        CHECK(text == broken[i] + 1); /* loses one byte, not the rest */
    }
    CHECK(tti_text_length("a\xFF" "b") == 3);
}

static void check_letters(const tti_font *font)
{
    const char *lithuanian = "ĄČĘĖĮŠŲŪŽąčęėįšųūž€„“";
    int32_t code;

    for (int i = 1; i < font->letters; i++)
        CHECK(font->codes[i - 1] < font->codes[i]);
    for (code = 32; code < 127; code++)
        CHECK(tti_font_letter(font, code) != NULL);
    while ((code = tti_next_character(&lithuanian)) != 0)
        CHECK(tti_font_letter(font, code) != NULL);
    CHECK(tti_font_letter(font, -1) == NULL);
    CHECK(tti_font_letter(font, '\n') == NULL);
    CHECK(tti_font_letter(font, 127) == NULL);
    CHECK(tti_font_letter(font, 0x1F600) == NULL);
    CHECK(tti_font_letter(font, 0x10041) == NULL); /* not cut to 16 bits */
}

int main(void)
{
    check_utf8();
    check_letters(&tti_font_normal);
    check_letters(&tti_font_bold);
    check_letters(&tti_font_large);
    return CHECK_RESULT();
}
