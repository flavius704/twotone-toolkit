/* The file chooser: a small program of its own. It uses only the public functions of the
 * toolkit, so every program could have one like it. */
#ifndef TTI_CHOOSER_H
#define TTI_CHOOSER_H

#include "twotone.h"

typedef struct tti_chooser tti_chooser;

/* Opens the dialog. 0, or an error, and then there is nothing to free. */
int tti_chooser_open(tti_chooser **chooser, int window, int what, const char *title,
                     const char *start, const char *filters);
void tti_chooser_free(tti_chooser *chooser);
int tti_chooser_dialog(const tti_chooser *chooser);
/* The question that it has asked itself, or 0. */
int tti_chooser_message(const tti_chooser *chooser);

enum { TTI_NOT_YET, TTI_CHOSEN_ONE, TTI_GIVEN_UP };
/* Something has happened in the dialog, or in a question of its own. */
int tti_chooser_event(tti_chooser *chooser, const tt_event *event);
/* Is this one of its descriptors? */
int tti_chooser_reads(const tti_chooser *chooser, int fd);
void tti_chooser_focused(tti_chooser *chooser);
/* The path that was chosen, as the system wrote it: perhaps no UTF-8. */
const char *tti_chooser_path(const tti_chooser *chooser);

/* A folder that the program wants to see among the places. */
int tti_chooser_add_place(const char *path);
void tti_chooser_stop(void);

#endif
