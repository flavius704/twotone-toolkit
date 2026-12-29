/* What was copied or selected, here or in another program. */
#ifndef TTI_CLIPBOARD_H
#define TTI_CLIPBOARD_H

/* The usual clipboard, and what the middle button puts in. */
enum { TTI_CLIPBOARD, TTI_SELECTED, TTI_CLIPBOARDS };

/* We offer this text to everybody. */
void tti_clipboard_offer(int which, const char *bytes, int length);
/* Asks whoever has the clipboard. The answer goes to this item, later or never. */
void tti_clipboard_ask(int which, int item);
/* The user went on: an answer that comes only now would surprise. */
void tti_clipboard_forget_question(void);
void tti_clipboard_stop(void);

/* For the carriers. */

/* What we offer, or NULL. */
const char *tti_clipboard_text(int which, int *length);
/* Another program offers something now. */
void tti_clipboard_lost(int which);
/* The answer, in parts. Returns 0 if no more is wanted. */
int tti_clipboard_part(const char *bytes, int length);
/* That was all. If it is not complete, it is thrown away. */
void tti_clipboard_end(int is_complete);

#endif
