/* What was copied or selected, here or in another program. */
#ifndef TTI_CLIPBOARD_H
#define TTI_CLIPBOARD_H

#include "pieces.h"

/* The usual clipboard, and what the middle button puts in. */
enum { TTI_CLIPBOARD, TTI_SELECTED, TTI_CLIPBOARDS };

/* We offer this to everybody: a text, or a picture as a PNG file. The clipboard
 * takes the content out of there, also after an error. 0 or an error. */
int tti_clipboard_give(int which, tti_pieces *content, int is_picture);
/* The same for this part of a text, which stays where it is. */
void tti_clipboard_offer(int which, const tti_pieces *text, int64_t from, int64_t to);
/* Asks whoever has the clipboard. The answer goes to this item, later or never. */
void tti_clipboard_ask(int which, int item);
/* The user went on: an answer that comes only now would surprise. */
void tti_clipboard_forget_question(void);
void tti_clipboard_stop(void);

/* For the carriers. */

/* What we offer, or NULL. */
const tti_pieces *tti_clipboard_content(int which);
int tti_clipboard_is_picture(int which);
/* Another program offers something now. */
void tti_clipboard_lost(int which);
/* The answer, in parts. Returns 0 if no more is wanted. */
int tti_clipboard_part(const char *bytes, int length);
/* That was all. If it is not complete, it is thrown away. */
void tti_clipboard_end(int is_complete);

#endif
