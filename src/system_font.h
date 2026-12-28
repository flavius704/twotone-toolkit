/* Fonts of the system, found by fontconfig and drawn by FreeType. */
#ifndef TTI_SYSTEM_FONT_H
#define TTI_SYSTEM_FONT_H

#include "font.h"

enum { TTI_SYSTEM_FONT_LEAST = 8, TTI_SYSTEM_FONT_MOST = 200 }; /* height of a line */

/* Finds the font that fits this name best, as `fc-match` would. The font stays
 * valid as long as an item uses it. 0, or an error. */
int tti_system_font(const char *name, int height, const tti_font **font);

/* A letter of a system font. It stays valid until the next call. */
const tti_letter *tti_system_letter(const tti_font *font, int32_t code, int scale);

/* For the layout, in logical units: never less than at any scale. */
int tti_system_letter_width(const tti_font *font, int32_t code);

void tti_system_fonts_forget(void);

#endif
