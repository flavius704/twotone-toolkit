/* Makes a small TrueType font out of a large one: only the letters that are used. */
#ifndef TTI_TRUETYPE_H
#define TTI_TRUETYPE_H

#include "face.h"

/* letters has 256 places: the shape for each byte, with code 0 where there is none. In the new
 * font, the byte finds the letter. 0, or an error; then the font is damaged, or there is no
 * memory. free() is for the caller. */
int tti_truetype_part(const tti_face *face, const tti_shape *letters, unsigned char **bytes,
                      size_t *length);

#endif
