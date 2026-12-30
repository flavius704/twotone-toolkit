/* What the files with the public functions share. */
#ifndef TTI_TOOLKIT_H
#define TTI_TOOLKIT_H

/* The place in tti_items for a handle, or an error. */
int tti_find(int handle);
/* The same for something that can hold other items. */
int tti_find_parent(int handle);
/* The same, but not if it is in one of the toolkit's own dialogs: those are not for the
 * program to change. */
int tti_find_own(int handle);
/* The same for something of this kind. */
int tti_find_kind(int handle, int kind);
/* A new item in this parent. parent can be an error: then that is returned. */
int tti_add(int kind, int parent, const char *text);
int tti_add_with_columns(int kind, int parent, const char *text, int columns);
int tti_handle_or_error(int item);
/* The text of an item for the program: see tt_text(). */
int tti_give_text(const char *text, char *buffer, int size);

/* Shows the user a message of our own, with an OK. The program hears nothing of it. */
void tti_say(int window, const char *text);

#endif
