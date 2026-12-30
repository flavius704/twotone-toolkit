#include "system_font.h"
#include "twotone.h"

#ifdef TWOTONE_TRUETYPE

#include "field.h"
#include "item.h"

#include <dlfcn.h>
#include <fontconfig/fontconfig.h>
#include <ft2build.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include FT_FREETYPE_H

/* The two libraries are loaded when a program asks for a system font for the
 * first time. Linking them would cost every program 100 KB and more. They stay
 * loaded until the program ends: other parts of it may use them, too. */
static struct {
    FcBool (*Init)(void);
    FcPattern *(*NameParse)(const FcChar8 *);
    FcBool (*PatternAddBool)(FcPattern *, const char *, FcBool);
    FcBool (*ConfigSubstitute)(FcConfig *, FcPattern *, FcMatchKind);
    void (*DefaultSubstitute)(FcPattern *);
    FcPattern *(*FontMatch)(FcConfig *, FcPattern *, FcResult *);
    FcResult (*PatternGetString)(const FcPattern *, const char *, int, FcChar8 **);
    FcResult (*PatternGetInteger)(const FcPattern *, const char *, int, int *);
    void (*PatternDestroy)(FcPattern *);
    FcPattern *(*PatternCreate)(void);
    FcBool (*PatternAddString)(FcPattern *, const char *, const FcChar8 *);
    FcResult (*PatternGetBool)(const FcPattern *, const char *, int, FcBool *);
    FcResult (*PatternGetCharSet)(const FcPattern *, const char *, int, FcCharSet **);
    FcBool (*CharSetHasChar)(const FcCharSet *, FcChar32);
    FcObjectSet *(*ObjectSetCreate)(void);
    FcBool (*ObjectSetAdd)(FcObjectSet *, const char *);
    void (*ObjectSetDestroy)(FcObjectSet *);
    FcFontSet *(*FontList)(FcConfig *, FcPattern *, FcObjectSet *);
    void (*FontSetDestroy)(FcFontSet *);

    FT_Error (*Init_FreeType)(FT_Library *);
    FT_Error (*Done_FreeType)(FT_Library);
    FT_Error (*New_Face)(FT_Library, const char *, FT_Long, FT_Face *);
    FT_Error (*Done_Face)(FT_Face);
    FT_Error (*Select_Charmap)(FT_Face, FT_Encoding);
    FT_Error (*Request_Size)(FT_Face, FT_Size_Request);
    FT_UInt (*Get_Char_Index)(FT_Face, FT_ULong);
    FT_Error (*Load_Glyph)(FT_Face, FT_UInt, FT_Int32);
} use;

static int loaded; /* 1: yes; -1: tried in vain */
static FT_Library freetype;

/* Letters that were drawn once are kept. A place is free if its code is 0. */
enum { PLACES = 512, PLACES_USED_MOST = 384 };

typedef struct {
    int32_t code;
    int scale;
    tti_letter letter;
    unsigned char *bits; /* of the letter, or NULL */
} place;

typedef struct {
    int32_t code;
    int width;
} width_place;

enum { SCALE_MOST = 3 };

struct tti_outlines {
    FT_Face face;
    int scale; /* the size that is set at the moment is for this one */
    char *name;
    place *places;
    int used;
    width_place widths[PLACES]; /* a newer one takes the place of an older one */
};

enum { FONTS_MOST = 64 };
static tti_font fonts[FONTS_MOST]; /* free if outlines is NULL */

/* ISO C has no conversion from an object to a function, POSIX demands that the
 * bytes can be copied. */
static int find_function(void *library, const char *name, void *function)
{
    void *found = dlsym(library, name);

    memcpy(function, &found, sizeof found);
    return found != NULL;
}

static void *open_library(const char *name, const char *other_name)
{
    void *library = dlopen(name, RTLD_LAZY | RTLD_LOCAL);

    return library != NULL ? library : dlopen(other_name, RTLD_LAZY | RTLD_LOCAL);
}

static int load_libraries(void)
{
    void *fc = open_library("libfontconfig.so.1", "libfontconfig.so");
    void *ft = open_library("libfreetype.so.6", "libfreetype.so");

    return fc != NULL && ft != NULL &&
           find_function(fc, "FcInit", &use.Init) &&
           find_function(fc, "FcNameParse", &use.NameParse) &&
           find_function(fc, "FcPatternAddBool", &use.PatternAddBool) &&
           find_function(fc, "FcConfigSubstitute", &use.ConfigSubstitute) &&
           find_function(fc, "FcDefaultSubstitute", &use.DefaultSubstitute) &&
           find_function(fc, "FcFontMatch", &use.FontMatch) &&
           find_function(fc, "FcPatternGetString", &use.PatternGetString) &&
           find_function(fc, "FcPatternGetInteger", &use.PatternGetInteger) &&
           find_function(fc, "FcPatternDestroy", &use.PatternDestroy) &&
           find_function(fc, "FcPatternCreate", &use.PatternCreate) &&
           find_function(fc, "FcPatternAddString", &use.PatternAddString) &&
           find_function(fc, "FcPatternGetBool", &use.PatternGetBool) &&
           find_function(fc, "FcPatternGetCharSet", &use.PatternGetCharSet) &&
           find_function(fc, "FcCharSetHasChar", &use.CharSetHasChar) &&
           find_function(fc, "FcObjectSetCreate", &use.ObjectSetCreate) &&
           find_function(fc, "FcObjectSetAdd", &use.ObjectSetAdd) &&
           find_function(fc, "FcObjectSetDestroy", &use.ObjectSetDestroy) &&
           find_function(fc, "FcFontList", &use.FontList) &&
           find_function(fc, "FcFontSetDestroy", &use.FontSetDestroy) &&
           find_function(ft, "FT_Init_FreeType", &use.Init_FreeType) &&
           find_function(ft, "FT_Done_FreeType", &use.Done_FreeType) &&
           find_function(ft, "FT_New_Face", &use.New_Face) &&
           find_function(ft, "FT_Done_Face", &use.Done_Face) &&
           find_function(ft, "FT_Select_Charmap", &use.Select_Charmap) &&
           find_function(ft, "FT_Request_Size", &use.Request_Size) &&
           find_function(ft, "FT_Get_Char_Index", &use.Get_Char_Index) &&
           find_function(ft, "FT_Load_Glyph", &use.Load_Glyph);
}

int tti_can_list_fonts(void)
{
    if (loaded == 0)
        loaded = load_libraries() ? 1 : -1;
    return loaded > 0;
}

static int start(void)
{
    if (!tti_can_list_fonts())
        return TT_ERROR_NOT_SUPPORTED;
    if (freetype == NULL && use.Init_FreeType(&freetype) != 0) {
        freetype = NULL;
        return TT_ERROR_MEMORY;
    }
    /* The settings are shared with whatever else uses fontconfig in this program:
     * a second copy would take 280 KB and twice the time. So they are never given
     * back, but they are also loaded only once. */
    return use.Init() ? 0 : TT_ERROR_SYSTEM;
}

/* A font often has names in several languages, and fontconfig puts the user's one first. A
 * saved name has to stay the same, so it is always the English one, if there is one. */
static const char *english(const FcPattern *font, const char *what, const char *languages)
{
    FcChar8 *text = NULL;
    FcChar8 *language;

    for (int i = 0; use.PatternGetString(font, languages, i, &language) == FcResultMatch; i++)
        if (strcmp((const char *)language, "en") == 0 &&
            use.PatternGetString(font, what, i, &text) == FcResultMatch)
            return (const char *)text;
    return use.PatternGetString(font, what, 0, &text) == FcResultMatch ? (const char *)text : "";
}

static const char *family_of(const FcPattern *font)
{
    return english(font, FC_FAMILY, FC_FAMILYLANG);
}

static const char *style_of(const FcPattern *font)
{
    return english(font, FC_STYLE, FC_STYLELANG);
}

static int is_yes(const FcPattern *font, const char *what)
{
    FcBool answer = FcFalse;

    return use.PatternGetBool(font, what, 0, &answer) == FcResultMatch && answer;
}

/* Names come out of the font files, so they can be anything. */
static int is_name(const char *text)
{
    int32_t code;

    while ((code = tti_next_character(&text)) != 0)
        if (code < 32 || code == 127)
            return 0;
    return 1;
}

/* A font that can show a text and has a name that is not ambiguous. Of a font that can have
 * any weight, fontconfig also tells the usual ones, and those are what we take. Most fonts of a
 * system can be for one foreign script alone: without plain letters, every text of ours would
 * be boxes. */
static int is_for_texts(const FcPattern *font)
{
    const char *family = family_of(font);
    const char *style = style_of(font);
    FcCharSet *letters;

    return is_yes(font, FC_SCALABLE) && !is_yes(font, "color") && !is_yes(font, "variable") &&
           use.PatternGetCharSet(font, FC_CHARSET, 0, &letters) == FcResultMatch &&
           use.CharSetHasChar(letters, 'a') && use.CharSetHasChar(letters, 'Z') &&
           family[0] != '\0' && is_name(family) && is_name(style) && strchr(style, ':') == NULL &&
           strlen(TTI_EXACT) + strlen(family) + 1 + strlen(style) <= TTI_TITLE_MOST;
}

/* The fonts of this family, or all. NULL if there is not enough memory. */
static FcFontSet *list_fonts(const char *family)
{
    static const char *const wanted[] = {
        FC_FAMILY, FC_FAMILYLANG, FC_STYLE, FC_STYLELANG, FC_FILE, FC_INDEX, FC_SCALABLE,
        FC_SPACING, FC_SLANT, FC_WIDTH, FC_WEIGHT, FC_CHARSET, FC_FONTVERSION,
        "color", "variable"}; /* older ones have no name for these */
    FcPattern *pattern = use.PatternCreate();
    FcObjectSet *set = use.ObjectSetCreate();
    FcFontSet *fonts = NULL;
    int is_complete = pattern != NULL && set != NULL;

    if (is_complete && family != NULL)
        is_complete = use.PatternAddString(pattern, FC_FAMILY, (const FcChar8 *)family);
    for (size_t i = 0; is_complete && i < sizeof wanted / sizeof *wanted; i++)
        is_complete = use.ObjectSetAdd(set, wanted[i]);
    if (is_complete)
        fonts = use.FontList(NULL, pattern, set);
    if (set != NULL)
        use.ObjectSetDestroy(set);
    if (pattern != NULL)
        use.PatternDestroy(pattern);
    return fonts;
}

static int number_of(const FcPattern *font, const char *what, int otherwise)
{
    int number = otherwise;

    return use.PatternGetInteger(font, what, 0, &number) == FcResultMatch ? number : otherwise;
}

/* The same font can be there twice. It has to be the same one each time: the newest, and then
 * the first file. */
static int is_better(const FcPattern *font, const FcPattern *best)
{
    int version = number_of(font, FC_FONTVERSION, 0);
    int best_version = number_of(best, FC_FONTVERSION, 0);
    FcChar8 *file, *best_file;
    int order;

    if (version != best_version)
        return version > best_version;
    if (use.PatternGetString(font, FC_FILE, 0, &file) != FcResultMatch ||
        use.PatternGetString(best, FC_FILE, 0, &best_file) != FcResultMatch)
        return 0;
    order = strcmp((const char *)file, (const char *)best_file);
    return order < 0 || (order == 0 && number_of(font, FC_INDEX, 0) < number_of(best, FC_INDEX, 0));
}

static int compare_names(const FcPattern *a, const FcPattern *b)
{
    int order = strcmp(family_of(a), family_of(b));

    return order != 0 ? order : strcmp(style_of(a), style_of(b));
}

/* By their names, and of the same ones the better first. */
static int compare_fonts(const void *a, const void *b)
{
    const FcPattern *first = *(FcPattern *const *)a;
    const FcPattern *second = *(FcPattern *const *)b;
    int order = compare_names(first, second);

    return order != 0 ? order : is_better(second, first) - is_better(first, second);
}

/* Exactly this one, or an error. */
static int find_exactly(const char *name, char **file, int *index)
{
    const char *family = name + strlen(TTI_EXACT);
    const char *style = strrchr(family, ':');
    const FcPattern *best = NULL;
    FcChar8 *found;
    FcFontSet *fonts;
    char *copy;

    *file = NULL;
    if (style == NULL)
        return TT_ERROR_SYSTEM; /* no font has such a name */
    copy = tti_text_copy(family);
    if (copy == NULL)
        return TT_ERROR_MEMORY;
    copy[style - family] = '\0';
    fonts = list_fonts(copy);
    for (int i = 0; fonts != NULL && i < fonts->nfont; i++)
        if (is_for_texts(fonts->fonts[i]) && strcmp(family_of(fonts->fonts[i]), copy) == 0 &&
            strcmp(style_of(fonts->fonts[i]), style + 1) == 0 &&
            (best == NULL || is_better(fonts->fonts[i], best)))
            best = fonts->fonts[i];
    if (best != NULL && use.PatternGetString(best, FC_FILE, 0, &found) == FcResultMatch) {
        *file = tti_text_copy((const char *)found);
        *index = number_of(best, FC_INDEX, 0);
    }
    if (fonts != NULL)
        use.FontSetDestroy(fonts);
    free(copy);
    return fonts == NULL || (best != NULL && *file == NULL) ? TT_ERROR_MEMORY
           : best == NULL                                   ? TT_ERROR_SYSTEM
                                                            : 0;
}

/* The one that fits the name best. There is always one, unless the system has no fonts at
 * all. NULL, or for PatternDestroy(). */
static FcPattern *match(const char *name)
{
    FcPattern *wanted = use.NameParse((const FcChar8 *)name);
    FcPattern *found = NULL;
    FcResult result;

    if (wanted == NULL)
        return NULL; /* or no memory; fontconfig does not say */
    use.PatternAddBool(wanted, FC_SCALABLE, FcTrue);
    use.PatternAddBool(wanted, "color", FcFalse);
    if (use.ConfigSubstitute(NULL, wanted, FcMatchPattern)) {
        use.DefaultSubstitute(wanted);
        found = use.FontMatch(NULL, wanted, &result);
    }
    use.PatternDestroy(wanted);
    return found;
}

static int find_best(const char *name, char **file, int *index)
{
    FcPattern *found = match(name);
    FcChar8 *path;

    *file = NULL;
    if (found == NULL)
        return TT_ERROR_VALUE;
    if (use.PatternGetString(found, FC_FILE, 0, &path) != FcResultMatch) {
        use.PatternDestroy(found);
        return TT_ERROR_NOT_SUPPORTED;
    }
    *file = tti_text_copy((const char *)path);
    *index = number_of(found, FC_INDEX, 0);
    use.PatternDestroy(found);
    return *file == NULL ? TT_ERROR_MEMORY : 0;
}

static int open_face(const char *name, FT_Face *face)
{
    char *file;
    int index = 0;
    int error = strncmp(name, TTI_EXACT, strlen(TTI_EXACT)) == 0
                    ? find_exactly(name, &file, &index)
                    : find_best(name, &file, &index);

    if (error == 0 && use.New_Face(freetype, file, index, face) != 0)
        error = TT_ERROR_SYSTEM;
    free(file);
    if (error == 0 && (!FT_IS_SCALABLE(*face) ||
                       use.Select_Charmap(*face, FT_ENCODING_UNICODE) != 0)) {
        use.Done_Face(*face);
        error = TT_ERROR_SYSTEM;
    }
    return error;
}

/* ---- A list of all fonts ---- */

typedef struct {
    char *text;
    size_t used, room;
    int is_failed;
} writer;

static void write_text(writer *to, const char *text)
{
    size_t size = strlen(text) + 1;

    if (to->room - to->used < size) {
        size_t room = 2 * to->room + size + 4096;
        char *larger = to->is_failed ? NULL : realloc(to->text, room);
        if (larger == NULL) {
            to->is_failed = 1;
            return;
        }
        to->text = larger;
        to->room = room;
    }
    memcpy(to->text + to->used, text, size);
    to->used += size;
}

/* The exact name of what the program uses now, which can be as vague as "sans". */
static void write_current(writer *to, const char *name)
{
    char exact[TTI_TITLE_MOST + 1] = "";
    FcPattern *found;

    if (name[0] != '\0' && strncmp(name, TTI_EXACT, strlen(TTI_EXACT)) != 0) {
        found = match(name);
        if (found != NULL) {
            snprintf(exact, sizeof exact, TTI_EXACT "%s:%s", family_of(found), style_of(found));
            use.PatternDestroy(found);
        }
        name = exact;
    }
    write_text(to, name);
}

char *tti_system_fonts_text(const char *name, size_t *length)
{
    writer to = {0};
    FcFontSet *fonts = use.Init() ? list_fonts(NULL) : NULL;
    const FcPattern *last = NULL;

    if (fonts == NULL)
        return NULL;
    if (fonts->nfont > 0)
        qsort(fonts->fonts, (size_t)fonts->nfont, sizeof(FcPattern *), compare_fonts);
    write_current(&to, name);
    for (int i = 0; i < fonts->nfont; i++) {
        const FcPattern *font = fonts->fonts[i];
        char numbers[4 * 12];
        if (!is_for_texts(font) || (last != NULL && compare_names(last, font) == 0))
            continue;
        last = font;
        /* FC_DUAL: Chinese and Japanese letters are twice as wide, the others all the same. */
        snprintf(numbers, sizeof numbers, "%d %d %d %d",
                 number_of(font, FC_SPACING, FC_PROPORTIONAL) >= FC_DUAL,
                 number_of(font, FC_SLANT, FC_SLANT_ROMAN),
                 number_of(font, FC_WIDTH, FC_WIDTH_NORMAL),
                 number_of(font, FC_WEIGHT, FC_WEIGHT_NORMAL));
        write_text(&to, numbers);
        write_text(&to, family_of(font));
        write_text(&to, style_of(font));
    }
    use.FontSetDestroy(fonts);
    if (to.is_failed) {
        free(to.text);
        return NULL;
    }
    *length = to.used;
    return to.text;
}

static void forget_letters(struct tti_outlines *outlines)
{
    for (int i = 0; i < PLACES; i++)
        free(outlines->places[i].bits);
    memset(outlines->places, 0, PLACES * sizeof *outlines->places);
    outlines->used = 0;
}

static void forget_font(tti_font *font)
{
    forget_letters(font->outlines);
    use.Done_Face(font->outlines->face);
    free(font->outlines->places);
    free(font->outlines->name);
    free(font->outlines);
    memset(font, 0, sizeof *font);
}

static int is_used(const tti_font *font)
{
    for (int i = 0; i < tti_item_count; i++) {
        const tti_item *item = &tti_items[i];
        if (item->kind != 0 && (item->font == font ||
                                (item->field != NULL && item->field->breaks.font == font)))
            return 1;
    }
    return 0;
}

void tti_system_fonts_tidy(void)
{
    for (int i = 0; i < FONTS_MOST; i++)
        if (fonts[i].outlines != NULL && !is_used(&fonts[i]))
            forget_font(&fonts[i]);
}

/* A place for one more font. If there is none, those that no item uses go. */
static tti_font *free_font(void)
{
    for (int round = 0; round < 2; round++) {
        for (int i = 0; i < FONTS_MOST; i++)
            if (fonts[i].outlines == NULL)
                return &fonts[i];
        tti_system_fonts_tidy();
    }
    return NULL;
}

int tti_system_font(const char *name, int height, const tti_font **font)
{
    struct tti_outlines *outlines;
    tti_font *new_font;
    int error = start();

    if (error != 0)
        return error;
    for (int i = 0; i < FONTS_MOST; i++) {
        if (fonts[i].outlines != NULL && fonts[i].height == height &&
            strcmp(fonts[i].outlines->name, name) == 0) {
            *font = &fonts[i];
            return 0;
        }
    }
    new_font = free_font();
    if (new_font == NULL)
        return TT_ERROR_FULL;
    outlines = calloc(1, sizeof *outlines);
    if (outlines == NULL)
        return TT_ERROR_MEMORY;
    outlines->places = calloc(PLACES, sizeof *outlines->places);
    outlines->name = tti_text_copy(name);
    error = outlines->places == NULL || outlines->name == NULL
                ? TT_ERROR_MEMORY
                : open_face(name, &outlines->face);
    if (error != 0) {
        free(outlines->places);
        free(outlines->name);
        free(outlines);
        return error;
    }
    new_font->height = height;
    new_font->outlines = outlines;
    *font = new_font;
    return 0;
}

/* A font that says its line is tiny gets gigantic letters, which take seconds. */
static int is_reasonable(const tti_font *font, int scale)
{
    const FT_Size_Metrics *metrics = &font->outlines->face->size->metrics;
    int most = 4 * font->height * scale;

    return metrics->x_ppem <= most && metrics->y_ppem <= most;
}

/* The line, from the highest to the lowest point of the letters, gets the wanted
 * height. So a program can change the font without changing the layout. */
static int set_scale(const tti_font *font, int scale)
{
    FT_Size_RequestRec request = {0};

    if (font->outlines->scale == scale)
        return 1;
    request.type = FT_SIZE_REQUEST_TYPE_REAL_DIM;
    request.height = (FT_Long)font->height * scale * 64;
    if (use.Request_Size(font->outlines->face, &request) != 0)
        return 0;
    font->outlines->scale = is_reasonable(font, scale) ? scale : 0;
    return font->outlines->scale != 0;
}

/* Characters that show nothing, and are not missing. */
static int is_blank(int32_t code)
{
    static const struct {
        int32_t first, last;
    } blank[] = {{0x20, 0x20}, {0xA0, 0xA0}, {0xAD, 0xAD}, {0x34F, 0x34F}, {0x115F, 0x1160},
                 {0x1680, 0x1680}, {0x180B, 0x180F}, {0x2000, 0x200F}, {0x2028, 0x202F},
                 {0x205F, 0x206F}, {0x2800, 0x2800}, {0x3000, 0x3000}, {0x3164, 0x3164},
                 {0xFE00, 0xFE0F}, {0xFEFF, 0xFEFF}, {0xE0000, 0xE0FFF}};

    for (size_t i = 0; i < sizeof blank / sizeof *blank; i++)
        if (code >= blank[i].first && code <= blank[i].last)
            return 1;
    return 0;
}

static int has_ink(const tti_letter *letter)
{
    for (int row = 0; row < letter->height; row++)
        for (int column = 0; column < letter->width; column++)
            if (letter->bits[row * letter->stride + column / 8] << (column % 8) & 0x80)
                return 1;
    return 0;
}

/* FreeType counts in 64ths of a pixel. */
static int whole(FT_Pos sixty_fourths) { return (int)((sixty_fourths + 32) >> 6); }

/* Takes over the picture that FreeType has just made. 0 if that makes no sense. */
static int copy_letter(const tti_font *font, int scale, place *at)
{
    FT_GlyphSlot slot = font->outlines->face->glyph;
    const FT_Size_Metrics *metrics = &font->outlines->face->size->metrics;
    const FT_Bitmap *bitmap = &slot->bitmap;
    int line = font->height * scale;
    int above = whole(metrics->ascender);
    int below = -whole(metrics->descender);
    int stride = (int)((bitmap->width + 7) / 8);

    /* Font files are not to be trusted. */
    if (bitmap->rows > (unsigned)(8 * line) || bitmap->width > (unsigned)(8 * line) ||
        slot->advance.x < 0 || slot->advance.x > (FT_Pos)8 * line * 64)
        return 0;
    if (bitmap->rows > 0 && bitmap->width > 0) {
        if (bitmap->pixel_mode != FT_PIXEL_MODE_MONO || bitmap->pitch < stride)
            return 0;
        at->bits = malloc((size_t)bitmap->rows * (size_t)stride);
        if (at->bits == NULL)
            return 0;
        for (unsigned row = 0; row < bitmap->rows; row++)
            memcpy(at->bits + row * (size_t)stride,
                   bitmap->buffer + row * (size_t)bitmap->pitch, (size_t)stride);
    }
    at->letter.bits = at->bits;
    at->letter.stride = stride;
    at->letter.width = (int)bitmap->width;
    at->letter.height = (int)bitmap->rows;
    at->letter.left = slot->bitmap_left;
    at->letter.top = (line - above - below) / 2 + above - slot->bitmap_top;
    at->letter.advance = whole(slot->advance.x);
    /* In a damaged font, letters can be empty. That must be seen, too. */
    return is_blank(at->code) || has_ink(&at->letter);
}

/* FT_LOAD_TARGET_MONO fits the outlines to whole pixels, so that they stay clean
 * without greys. */
static int draw_letter(const tti_font *font, int scale, place *at)
{
    FT_Face face = font->outlines->face;
    FT_UInt index = use.Get_Char_Index(face, (FT_ULong)at->code);

    return index != 0 && set_scale(font, scale) &&
           use.Load_Glyph(face, index,
                          FT_LOAD_RENDER | FT_LOAD_TARGET_MONO | FT_LOAD_MONOCHROME) == 0 &&
           copy_letter(font, scale, at);
}

const tti_letter *tti_system_letter(const tti_font *font, int32_t code, int scale)
{
    static tti_letter nothing;
    struct tti_outlines *outlines = font->outlines;
    unsigned at;

    /* Control characters are a mistake in a text, and should look like one. */
    if (code < 32 || code == 127) {
        nothing.advance = font->height / 2 * scale;
        return &nothing;
    }
    at = (unsigned)code * 4 + (unsigned)scale;
    while (outlines->places[at % PLACES].code != 0) {
        const place *known = &outlines->places[at % PLACES];
        if (known->code == code && known->scale == scale)
            return &known->letter;
        at++;
    }
    if (outlines->used == PLACES_USED_MOST) {
        forget_letters(outlines);
        at = (unsigned)code * 4 + (unsigned)scale;
    }
    outlines->used++;
    outlines->places[at % PLACES].code = code;
    outlines->places[at % PLACES].scale = scale;
    outlines->places[at % PLACES].letter.found =
        draw_letter(font, scale, &outlines->places[at % PLACES]);
    if (!outlines->places[at % PLACES].letter.found)
        outlines->places[at % PLACES].letter.advance = font->height / 2 * scale; /* a box */
    return &outlines->places[at % PLACES].letter;
}

/* How far one letter is from the next differs a little between the scales, because
 * it is always a number of whole pixels. The layout is the same at every scale, so
 * it takes the widest. These are remembered: asking for a letter at three scales
 * is slow. */
int tti_system_letter_width(const tti_font *font, int32_t code)
{
    struct tti_outlines *outlines = font->outlines;
    width_place *at = &outlines->widths[(uint32_t)code % PLACES];
    int widest = 0;

    if (at->code == code && code != 0)
        return at->width;
    for (int scale = 1; scale <= SCALE_MOST; scale++) {
        int width = (tti_system_letter(font, code, scale)->advance + scale - 1) / scale;
        widest = width > widest ? width : widest;
    }
    at->code = code;
    at->width = widest;
    return widest;
}

void tti_system_fonts_forget(void)
{
    for (int i = 0; i < FONTS_MOST; i++)
        if (fonts[i].outlines != NULL)
            forget_font(&fonts[i]);
    if (freetype != NULL)
        use.Done_FreeType(freetype);
    freetype = NULL;
}

#else

int tti_can_list_fonts(void) { return 0; }

char *tti_system_fonts_text(const char *name, size_t *length)
{
    (void)name;
    (void)length;
    return NULL;
}

int tti_system_letter_width(const tti_font *font, int32_t code)
{
    (void)font;
    (void)code;
    return 0;
}

int tti_system_font(const char *name, int height, const tti_font **font)
{
    (void)name;
    (void)height;
    (void)font;
    return TT_ERROR_NOT_SUPPORTED;
}

const tti_letter *tti_system_letter(const tti_font *font, int32_t code, int scale)
{
    static const tti_letter nothing;

    (void)font;
    (void)code;
    (void)scale;
    return &nothing;
}

void tti_system_fonts_tidy(void) {}

void tti_system_fonts_forget(void) {}

#endif
