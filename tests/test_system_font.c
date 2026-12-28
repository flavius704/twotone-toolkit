/* System fonts, whatever this system has. Ends with 77 if it has none. */
#include "check.h"
#include "font.h"
#include "system_font.h"
#include "twotone.h"

#include <stdlib.h>
#include <string.h>

static const tti_font *open_font(const char *name, int height)
{
    const tti_font *font = NULL;

    CHECK(tti_system_font(name, height, &font) == 0);
    if (font == NULL)
        exit(1);
    return font;
}

/* A copy, because a letter is only valid until the next call. */
typedef struct {
    tti_letter letter;
    unsigned char bits[4000];
} drawn;

static void draw(const tti_font *font, int32_t code, int scale, drawn *copy)
{
    const tti_letter *letter = tti_system_letter(font, code, scale);
    size_t size = (size_t)letter->stride * (size_t)letter->height;

    memset(copy, 0, sizeof *copy);
    copy->letter = *letter;
    CHECK(size <= sizeof copy->bits);
    if (size > 0 && size <= sizeof copy->bits)
        memcpy(copy->bits, letter->bits, size);
}

static int same(const drawn *a, const drawn *b)
{
    return a->letter.width == b->letter.width && a->letter.height == b->letter.height &&
           a->letter.top == b->letter.top && memcmp(a->bits, b->bits, sizeof a->bits) == 0;
}

/* Every letter is there, has ink, stays near its line, and looks different from
 * the same letter without its mark. */
static void check_lithuanian(const char *name, int height)
{
    const tti_font *font = open_font(name, height);
    static drawn with, without;

    for (int scale = 1; scale <= 3; scale++) {
        const char *marked = "ĄČĘĖĮŠŲŪŽąčęėįšųūž";
        const char *plain = "ACEEISUUZaceeisuuz";
        int32_t code;
        while ((code = tti_next_character(&marked)) != 0) {
            draw(font, code, scale, &with);
            draw(font, tti_next_character(&plain), scale, &without);
            CHECK(with.letter.found && with.letter.width > 0 && with.letter.height > 0);
            CHECK(without.letter.found && !same(&with, &without));
            CHECK(with.letter.top >= -height * scale / 4);
            CHECK(with.letter.top + with.letter.height <= height * scale * 5 / 4);
            CHECK(tti_letter_width(font, code) > 0);
        }
    }
}

static void check_widths(void)
{
    const tti_font *font = open_font("sans", 20);
    const char *text = "Wide and thin: iiiiiiii";
    int width = tti_text_width(font, text);
    int added = 0;

    for (const char *at = text; *at != '\0'; at++)
        added += tti_letter_width(font, *at);
    CHECK(width == added);
    CHECK(tti_fitting_width(font, text, width) == width);
    CHECK(tti_fitting_width(font, text, width - 1) < width);
    CHECK(tti_fitting_width(font, text, 0) == 0);
    CHECK(tti_text_width(font, "") == 0);
    CHECK(tti_letter_width(font, 'W') > tti_letter_width(font, 'i'));
    /* Letters that no font has, broken text, control characters: boxes. */
    CHECK(!tti_system_letter(font, 0x10FFFD, 1)->found);
    CHECK(!tti_system_letter(font, -1, 1)->found);
    CHECK(!tti_system_letter(font, '\n', 1)->found);
    CHECK(tti_letter_width(font, 0x10FFFD) == 10);
    CHECK(tti_letter_width(font, -1) == 10);
}

/* More letters and more fonts than are kept at the same time. */
static void check_many(void)
{
    const tti_font *font = open_font("sans", 20);
    static drawn before, after;
    char name[40];

    draw(font, 'g', 2, &before);
    for (int32_t code = 32; code < 5000; code++)
        tti_system_letter(font, code, 1 + code % 3);
    draw(font, 'g', 2, &after);
    CHECK(before.letter.found && same(&before, &after));
    CHECK(open_font("sans", 20) == font); /* the same one again */
    for (int i = 0; i < 200; i++) {
        snprintf(name, sizeof name, "No Such Font %d", i);
        CHECK(tti_letter_width(open_font(name, 8 + i % 190), 'a') > 0);
    }
}

int main(void)
{
    const tti_font *font;
    int error = tti_system_font("sans", 16, &font);

    if (error != 0) {
        printf("No system fonts: %s\n", tt_error_text(error));
        return 77;
    }
    check_lithuanian("sans", 12);
    check_lithuanian("sans:bold", 20);
    check_lithuanian("serif", 40);
    check_lithuanian("monospace", 16);
    check_widths();
    check_many();
    /* Names that make no sense. fontconfig may refuse them. */
    tti_system_font(":::", 16, &font);
    tti_system_font("\xFF\xFE:size=abc:lang=zz", 16, &font);
    tti_system_font("sans:scalable=false:index=99", 16, &font);
    tti_system_fonts_forget();
    tti_system_fonts_forget();
    check_widths(); /* it starts again */
    tti_system_fonts_forget();
    return CHECK_RESULT();
}
