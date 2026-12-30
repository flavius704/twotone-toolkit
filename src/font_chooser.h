/* The font chooser: like the file chooser, a small program of its own, which uses only the
 * public functions of the toolkit. */
#ifndef TTI_FONT_CHOOSER_H
#define TTI_FONT_CHOOSER_H

#include "twotone.h"

typedef struct tti_font_chooser tti_font_chooser;

/* Opens the dialog. 0, or an error, and then there is nothing to free. */
int tti_font_chooser_open(tti_font_chooser **chooser, int window, const char *title,
                          const char *name, int size, int flags);
void tti_font_chooser_free(tti_font_chooser *chooser);
int tti_font_chooser_dialog(const tti_font_chooser *chooser);
/* Something has happened in the dialog. The size when the user is content, 0 if they have
 * given up, or -1: not yet. */
int tti_font_chooser_event(tti_font_chooser *chooser, const tt_event *event);
int tti_font_chooser_reads(const tti_font_chooser *chooser, int fd);
/* A key that nobody wanted. 1 if it was one of ours. */
int tti_font_chooser_key(tti_font_chooser *chooser, const tt_event *event);
/* What was chosen, for tt_set_font(). */
const char *tti_font_chooser_name(const tti_font_chooser *chooser);

#endif
