/* A picture as a PNG file, which other programs take from the clipboard. */
#ifndef TTI_PNG_H
#define TTI_PNG_H

#include "pieces.h"

/* Puts the file at the end. What the program gives is checked already, see
 * tti_image_acceptable(). 0 or an error. */
int tti_png_write(tti_pieces *to, int format, int width, int height, int stride,
                  const unsigned char *pixels);

#endif
