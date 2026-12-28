#include "system_font.h"
#include "twotone.h"

#ifdef TWOTONE_TRUETYPE

#include "item.h"

#include <dlfcn.h>
#include <fontconfig/fontconfig.h>
#include <ft2build.h>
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
           find_function(ft, "FT_Init_FreeType", &use.Init_FreeType) &&
           find_function(ft, "FT_Done_FreeType", &use.Done_FreeType) &&
           find_function(ft, "FT_New_Face", &use.New_Face) &&
           find_function(ft, "FT_Done_Face", &use.Done_Face) &&
           find_function(ft, "FT_Select_Charmap", &use.Select_Charmap) &&
           find_function(ft, "FT_Request_Size", &use.Request_Size) &&
           find_function(ft, "FT_Get_Char_Index", &use.Get_Char_Index) &&
           find_function(ft, "FT_Load_Glyph", &use.Load_Glyph);
}

static int start(void)
{
    if (loaded == 0)
        loaded = load_libraries() ? 1 : -1;
    if (loaded < 0)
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

/* The font file that fits the name best. There is always one, unless the system
 * has no fonts at all. */
static int open_face(const char *name, FT_Face *face)
{
    FcPattern *wanted = use.NameParse((const FcChar8 *)name);
    FcPattern *found = NULL;
    FcChar8 *file = NULL;
    FcResult result;
    int index = 0;
    int error = TT_ERROR_NOT_SUPPORTED;

    if (wanted == NULL)
        return TT_ERROR_VALUE; /* or no memory; fontconfig does not say */
    use.PatternAddBool(wanted, FC_SCALABLE, FcTrue);
    use.PatternAddBool(wanted, "color", FcFalse); /* older ones have no name for it */
    if (use.ConfigSubstitute(NULL, wanted, FcMatchPattern)) {
        use.DefaultSubstitute(wanted);
        found = use.FontMatch(NULL, wanted, &result);
    }
    if (found != NULL && use.PatternGetString(found, FC_FILE, 0, &file) == FcResultMatch) {
        use.PatternGetInteger(found, FC_INDEX, 0, &index);
        error = use.New_Face(freetype, (const char *)file, index, face) == 0 ? 0
                                                                             : TT_ERROR_SYSTEM;
    }
    if (error == 0 && (!FT_IS_SCALABLE(*face) ||
                       use.Select_Charmap(*face, FT_ENCODING_UNICODE) != 0)) {
        use.Done_Face(*face);
        error = TT_ERROR_SYSTEM;
    }
    if (found != NULL)
        use.PatternDestroy(found);
    use.PatternDestroy(wanted);
    return error;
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
    for (int i = 0; i < tti_item_count; i++)
        if (tti_items[i].kind != 0 && tti_items[i].font == font)
            return 1;
    return 0;
}

/* A place for one more font. If there is none, those that no item uses go. */
static tti_font *free_font(void)
{
    for (int round = 0; round < 2; round++) {
        for (int i = 0; i < FONTS_MOST; i++)
            if (fonts[i].outlines == NULL)
                return &fonts[i];
        for (int i = 0; i < FONTS_MOST; i++)
            if (!is_used(&fonts[i]))
                forget_font(&fonts[i]);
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

void tti_system_fonts_forget(void) {}

#endif
