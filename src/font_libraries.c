#include "system_font.h"
#include "twotone.h"

#ifdef TWOTONE_TRUETYPE

#include "font_libraries.h"

#include <dlfcn.h>
#include <string.h>

tti_font_functions tti_use;
FT_Library tti_freetype;
static int loaded; /* 1: yes; -1: tried in vain */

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
           find_function(fc, "FcInit", &tti_use.Init) &&
           find_function(fc, "FcNameParse", &tti_use.NameParse) &&
           find_function(fc, "FcPatternAddBool", &tti_use.PatternAddBool) &&
           find_function(fc, "FcConfigSubstitute", &tti_use.ConfigSubstitute) &&
           find_function(fc, "FcDefaultSubstitute", &tti_use.DefaultSubstitute) &&
           find_function(fc, "FcFontMatch", &tti_use.FontMatch) &&
           find_function(fc, "FcPatternGetString", &tti_use.PatternGetString) &&
           find_function(fc, "FcPatternGetInteger", &tti_use.PatternGetInteger) &&
           find_function(fc, "FcPatternDestroy", &tti_use.PatternDestroy) &&
           find_function(fc, "FcPatternCreate", &tti_use.PatternCreate) &&
           find_function(fc, "FcPatternAddString", &tti_use.PatternAddString) &&
           find_function(fc, "FcPatternGetBool", &tti_use.PatternGetBool) &&
           find_function(fc, "FcPatternGetCharSet", &tti_use.PatternGetCharSet) &&
           find_function(fc, "FcCharSetHasChar", &tti_use.CharSetHasChar) &&
           find_function(fc, "FcObjectSetCreate", &tti_use.ObjectSetCreate) &&
           find_function(fc, "FcObjectSetAdd", &tti_use.ObjectSetAdd) &&
           find_function(fc, "FcObjectSetDestroy", &tti_use.ObjectSetDestroy) &&
           find_function(fc, "FcFontList", &tti_use.FontList) &&
           find_function(fc, "FcFontSetDestroy", &tti_use.FontSetDestroy) &&
           find_function(ft, "FT_Init_FreeType", &tti_use.Init_FreeType) &&
           find_function(ft, "FT_Done_FreeType", &tti_use.Done_FreeType) &&
           find_function(ft, "FT_New_Face", &tti_use.New_Face) &&
           find_function(ft, "FT_Done_Face", &tti_use.Done_Face) &&
           find_function(ft, "FT_Select_Charmap", &tti_use.Select_Charmap) &&
           find_function(ft, "FT_Request_Size", &tti_use.Request_Size) &&
           find_function(ft, "FT_Get_Char_Index", &tti_use.Get_Char_Index) &&
           find_function(ft, "FT_Load_Glyph", &tti_use.Load_Glyph) &&
           find_function(ft, "FT_Get_Advance", &tti_use.Get_Advance) &&
           find_function(ft, "FT_Load_Sfnt_Table", &tti_use.Load_Sfnt_Table) &&
           find_function(ft, "FT_Outline_Decompose", &tti_use.Outline_Decompose) &&
           find_function(ft, "FT_Get_FSType_Flags", &tti_use.Get_FSType_Flags) &&
           find_function(ft, "FT_Get_Postscript_Name", &tti_use.Get_Postscript_Name);
}

int tti_can_list_fonts(void)
{
    if (loaded == 0)
        loaded = load_libraries() ? 1 : -1;
    return loaded > 0;
}

int tti_font_libraries_start(void)
{
    if (!tti_can_list_fonts())
        return TT_ERROR_NOT_SUPPORTED;
    if (tti_freetype == NULL && tti_use.Init_FreeType(&tti_freetype) != 0) {
        tti_freetype = NULL;
        return TT_ERROR_MEMORY;
    }
    /* The settings are shared with whatever else uses fontconfig in this program:
     * a second copy would take 280 KB and twice the time. So they are never given
     * back, but they are also loaded only once. */
    return tti_use.Init() ? 0 : TT_ERROR_SYSTEM;
}

void tti_font_libraries_stop(void)
{
    if (tti_freetype != NULL)
        tti_use.Done_FreeType(tti_freetype);
    tti_freetype = NULL;
}

#else

int tti_can_list_fonts(void) { return 0; }

#endif
