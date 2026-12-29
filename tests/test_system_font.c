/* System fonts, whatever this system has. Ends with 77 if it has none. */
#include "check.h"
#include "font.h"
#include "look.h"
#include "picture.h"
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
    CHECK(tti_fitting_bytes(font, text, width) == (int)strlen(text));
    CHECK(tti_fitting_bytes(font, text, width - 1) == (int)strlen(text) - 1);
    CHECK(tti_fitting_bytes(font, text, 0) == 0);
    /* The layout keeps enough room for every scale, but not much too much. */
    for (int scale = 1; scale <= 3; scale++) {
        int drawn = tti_drawn_width(font, text, (int)strlen(text), scale);
        CHECK(drawn <= width && drawn >= width - 2 * (int)strlen(text));
    }
    CHECK(tti_text_width(font, "") == 0);
    /* Some systems have only fonts whose letters are all equally wide. */
    CHECK(tti_letter_width(font, 'W') >= tti_letter_width(font, 'i'));
    /* Letters that no font has, broken text, control characters: boxes. */
    CHECK(!tti_system_letter(font, 0x10FFFD, 1)->found);
    CHECK(!tti_system_letter(font, -1, 1)->found);
    CHECK(!tti_system_letter(font, '\n', 1)->found);
    CHECK(tti_letter_width(font, 0x10FFFD) == 10);
    CHECK(tti_letter_width(font, -1) == 10);
}

static int is_ink(const tti_picture *picture, int x, int y)
{
    return x >= 0 && y >= 0 && x < picture->width && y < picture->height &&
           (picture->bits[y * picture->stride + x / 8] >> (x % 8) & 1);
}

static int count_ink(const tti_picture *picture)
{
    int ink = 0;

    for (int y = 0; y < picture->height; y++)
        for (int x = 0; x < picture->width; x++)
            ink += is_ink(picture, x, y);
    return ink;
}

/* What tti_text() draws is what FreeType drew, pixel by pixel, in its place. */
static void check_drawing(void)
{
    const tti_font *font = open_font("serif:italic", 40);
    static drawn first, second;
    int heights[4] = {0};

    for (int scale = 1; scale <= 3; scale++) {
        tti_picture picture = {0};
        int differences = 0;
        int expected = 0;
        CHECK(tti_picture_resize(&picture, 200 * scale, 80 * scale, scale) == 0);
        tti_text(&picture, font, 20, 10, "fg", TTI_INK);
        draw(font, 'f', scale, &first);
        draw(font, 'g', scale, &second);
        heights[scale] = second.letter.height;
        for (int y = 0; y < picture.height; y++) {
            for (int x = 0; x < picture.width; x++) {
                int ink = 0;
                for (int i = 0; i < 2; i++) {
                    const drawn *one = i == 0 ? &first : &second;
                    int column = x - 20 * scale - one->letter.left -
                                 (i == 1 ? first.letter.advance : 0);
                    int row = y - 10 * scale - one->letter.top;
                    if (column >= 0 && column < one->letter.width && row >= 0 &&
                        row < one->letter.height)
                        ink |= one->bits[row * one->letter.stride + column / 8] >>
                                   (7 - column % 8) & 1;
                }
                expected += ink;
                differences += ink != is_ink(&picture, x, y);
            }
        }
        CHECK(expected > 100 && differences == 0);
        /* A letter that is missing leaves a box. */
        tti_fill(&picture, (tti_rect){0, 0, 200, 80}, TTI_PAPER);
        tti_text(&picture, font, 20, 10, "\xF4\x8F\xBF\xBD", TTI_INK);
        CHECK(count_ink(&picture) > 100 * scale);
        tti_picture_free(&picture);
    }
    CHECK(heights[2] >= 2 * heights[1] - 5 && heights[2] <= 2 * heights[1] + 5);
    CHECK(heights[3] >= 3 * heights[1] - 8 && heights[3] <= 3 * heights[1] + 8);
}

/* In a font whose file ends in the middle, letters are empty. Every one has to be
 * seen, as itself or as a box. In a process of its own, because fontconfig reads its
 * settings once. */
static int check_damaged(void)
{
    static drawn letter;
    const tti_font *font;
    int boxes = 0;

    if (tti_system_font("sans", 20, &font) != 0) {
        /* That is an answer, too, but then the letters are not tested. */
        printf("The damaged font was refused: its letters are not tested.\n");
        return 0;
    }
    for (int32_t code = 33; code < 127; code++) {
        int ink = 0;
        draw(font, code, 1, &letter);
        for (size_t i = 0; i < sizeof letter.bits; i++)
            ink |= letter.bits[i];
        CHECK(!letter.letter.found || ink != 0);
        CHECK(tti_letter_width(font, code) > 0);
        boxes += !letter.letter.found;
    }
    CHECK(boxes > 0);
    CHECK(tti_system_letter(font, ' ', 1)->found);
    return CHECK_RESULT();
}

static void run_damaged(const char *program)
{
    char command[2000];

    snprintf(command, sizeof command,
             "d=$(mktemp -d) && f=$(fc-match -f '%%{file}' sans:scalable=true) && "
             "dd if=\"$f\" of=\"$d/cut.ttf\" bs=1024 count=$(($(wc -c < \"$f\") / 2048)) 2> "
             "/dev/null && "
             "printf '<fontconfig><dir>%%s</dir><cachedir>%%s</cachedir></fontconfig>' "
             "\"$d\" \"$d\" > \"$d/fonts.conf\" && "
             "FONTCONFIG_FILE=\"$d/fonts.conf\" '%s' --damaged; r=$?; rm -r \"$d\"; exit $r",
             program);
    CHECK(system(command) == 0);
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

int main(int count, char **arguments)
{
    const tti_font *font;
    int error;

    if (count > 1)
        return check_damaged();
    error = tti_system_font("sans", 16, &font);

    if (error != 0) {
        printf("No system fonts: %s\n", tt_error_text(error));
        return 77;
    }
    check_lithuanian("sans", 12);
    check_lithuanian("sans:bold", 20);
    check_lithuanian("serif", 40);
    check_lithuanian("monospace", 16);
    check_widths();
    check_drawing();
    run_damaged(arguments[0]);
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
