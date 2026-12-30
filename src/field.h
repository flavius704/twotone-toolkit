/* Text fields, number fields and text areas: what the user does with them. */
#ifndef TTI_FIELD_H
#define TTI_FIELD_H

#include "breaks.h"
#include "editor.h"
#include "picture.h"
#include "reading.h"

/* Bytes. A text area has no limit but the memory. */
enum { TTI_FIELD_MOST = 10000, TTI_LOG_MOST = 1000000, TTI_PLACES_MOST = 9 };

typedef struct {
    int is_known;
    int64_t cursor, mark;
    int changes;
    int possible, others;
} tti_told;

typedef struct tti_field {
    tti_editor editor;
    int read_only;
    int revealed;   /* a password that the user wants to see now */
    int wrong;      /* the program says that the text is not valid */
    int places;     /* of a number: digits after the comma */
    int is_changed; /* a number that is being typed, and does not count yet */
    int shift;      /* of one line: how far it is scrolled, logical units */
    tti_breaks breaks;    /* of an area or a log: its rows */
    tti_reading *reading; /* of an area: a file that is still being read, or NULL */
    int lines_most; /* of a log: more are not kept */
    int kept;       /* of a log: how many it has */
    int64_t wish_x; /* Up and Down stay in the same column; -1: none yet */
    int row_height; /* of an area; 0: what suits the font */
    int64_t across, widest; /* of an area without word wrap: how far it is scrolled to the
                             * side, and how wide its text is, as far as that is known */
    tti_told told;  /* of an area: what TT_EVENT_CURSOR has told last */
} tti_field;

/* NULL if there is no memory. */
tti_field *tti_field_new(int kind);
void tti_field_free(tti_field *field); /* NULL is allowed */

int tti_field_is(int item); /* is this item one of these? */
/* The program sets the text, or a number. 0, or an error. */
int tti_field_set(int item, const char *text);
/* The same with "", but also if it is empty already: nothing can be undone then. */
int tti_field_empty(int item);
int tti_field_set_number(int item, int value);
/* A log: adds a line at the end. 0, or an error. */
int tti_field_log(int item, const char *text);
void tti_field_clear_log(int item);
/* The item may have another width now. */
void tti_field_fit(int item);

void tti_field_draw(tti_picture *picture, int item, int state);

/* What the user could do with it now: TT_EDIT_UNDO and so on. */
int tti_field_possible(int item);
/* Does one of them, if it is possible. */
void tti_field_edit(int item, int command);
/* The program has changed the text with the editor. */
void tti_field_changed(int item);
/* For the rows of a change that adds so many bytes. */
int tti_field_has_room(int item, int64_t added);
/* May the user change it now? Not before all of a file is there. */
int tti_field_is_fixed(int item);
/* 1 if the field used the key. text is what the key types, or "". */
int tti_field_key(int item, int key, int modifiers, const char *text);
/* The user has come here with the keyboard. */
void tti_field_enter(int item);
/* The user goes elsewhere. */
void tti_field_leave(int item);
void tti_field_hide(int item); /* a password is dots again */
/* What was typed into a number counts now. Nothing happens to other fields. */
void tti_field_finish(int item);
/* Or it never counts: the number shows its value again, and a password only dots. */
void tti_field_give_up(int item);
/* The pointer. clicks is 1, 2 or 3. */
void tti_field_press(int item, int x, int y, int clicks);
/* The right button: what is selected there stays selected. */
void tti_field_point(int item, int x, int y);
/* Where the cursor is now. It need not be seen. */
tti_rect tti_field_cursor(int item);
void tti_field_drag(int item, int x, int y);
void tti_field_release(int item);
/* The middle button: puts in what was selected last. */
void tti_field_middle(int item, int x, int y);
/* What comes from the clipboard. The text may be changed. */
void tti_field_paste(int item, tti_pieces *text);
/* More than so many bytes need not be read for it: it would be refused. */
int64_t tti_field_paste_most(int item);
/* Tells the user. */
void tti_field_paste_failed(int item, int error);

/* TTI_BELOW and TTI_ABOVE for the buttons beside a number, TTI_ABOVE for the eye of a
 * password, or TTI_NOWHERE. */
int tti_field_button_at(int item, int x, int y);
void tti_field_press_button(int item, int button);
/* One step up or down. */
void tti_field_step(int item, int up);

/* "19,5" from 195 with one place. */
enum { TTI_NUMBER_SIZE = 24 };
void tti_number_write(int value, int places, char *text);
/* Understands comma and point. 1 if it is a number that fits. */
int tti_number_read(const char *text, int places, int *value);

#endif
