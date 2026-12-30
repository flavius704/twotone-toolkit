/* Fonts of the system, found by fontconfig and drawn by FreeType. */
#ifndef TTI_SYSTEM_FONT_H
#define TTI_SYSTEM_FONT_H

#include "font.h"

enum { TTI_SYSTEM_FONT_LEAST = 8, TTI_SYSTEM_FONT_MOST = 200 }; /* height of a line */

/* An exact name is this, and then the family, ':' and the style. */
#define TTI_EXACT "exact:"

/* Finds the font that fits this name best, as `fc-match` would, or exactly the one with an
 * exact name. The font stays valid as long as an item uses it. 0, or an error. */
int tti_system_font(const char *name, int height, const tti_font **font);

/* A letter of a system font. It stays valid until the next call. */
const tti_letter *tti_system_letter(const tti_font *font, int32_t code, int scale);

/* For the layout, in logical units: never less than at any scale. */
int tti_system_letter_width(const tti_font *font, int32_t code);

/* Forgets those that no item uses any more. */
void tti_system_fonts_tidy(void);

void tti_system_fonts_forget(void);

/* Can this system tell which fonts it has? 1 or 0. */
int tti_can_list_fonts(void);
/* All fonts for texts, for the font chooser. It can take long, so it is called in a thread, but
 * only after tti_can_list_fonts() has said yes. The first text is the exact name of the font
 * that fits the given name, or "". Then come three texts for each font, once: four numbers (1 if
 * all its letters have the same width, slant, width and weight, as fontconfig counts them), the
 * family and the style. NULL if there is not enough memory. */
char *tti_system_fonts_text(const char *name, size_t *length);

#endif
