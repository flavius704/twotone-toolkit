/* fontconfig and FreeType, for the files that use them. Only with TWOTONE_TRUETYPE. */
#ifndef TTI_FONT_LIBRARIES_H
#define TTI_FONT_LIBRARIES_H

#include <fontconfig/fontconfig.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_ADVANCES_H
#include FT_OUTLINE_H
#include FT_TRUETYPE_TABLES_H

/* The two libraries are loaded when a program asks for a system font for the
 * first time. Linking them would cost every program 100 KB and more. They stay
 * loaded until the program ends: other parts of it may use them, too. */
typedef struct {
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
    FT_Error (*Get_Advance)(FT_Face, FT_UInt, FT_Int32, FT_Fixed *);
    FT_Error (*Load_Sfnt_Table)(FT_Face, FT_ULong, FT_Long, FT_Byte *, FT_ULong *);
    FT_Error (*Outline_Decompose)(FT_Outline *, const FT_Outline_Funcs *, void *);
    FT_UShort (*Get_FSType_Flags)(FT_Face);
    const char *(*Get_Postscript_Name)(FT_Face);
} tti_font_functions;

extern tti_font_functions tti_use;
extern FT_Library tti_freetype; /* NULL before the first font and after the last */

/* Loads them if they are not there yet. 0, or an error. */
int tti_font_libraries_start(void);
void tti_font_libraries_stop(void);
/* The font with this name, as tt_set_font() knows them. 0, or an error. */
int tti_open_face(const char *name, FT_Face *face);

#endif
