/* Text areas and logs: rows of text that scroll. What the user does with them is in
 * field.c. */
#ifndef TTI_AREA_H
#define TTI_AREA_H

#include "field.h"
#include "item.h"

/* The editor has another text now, or has changed it. 0, or an error of the first one. */
int tti_area_set(int item);
void tti_area_changed(int item);
/* Before a change that adds so many bytes. 0, or an error; then nothing may change. */
int tti_area_reserve(int item, int64_t added);
/* Reads a file into it. 0, or an error. TT_EVENT_LOADED says when it is there. */
int tti_area_read(int item, int fd);
int tti_area_is_reading(int item);

/* Takes away so many bytes at the start, which end with a line break. The user goes on reading
 * the same rows, if they are still there. 0, or an error. */
int tti_area_drop(int item, int64_t length);

/* The item may have another width now. */
void tti_area_fit(int item);
/* It shows another part of the text now. */
void tti_area_scrolled(int item);
void tti_area_show_cursor(int item);
void tti_area_draw(tti_picture *picture, const tti_item *item, int state);

/* Places in the text: at this point, some rows from the cursor away, and where the row of
 * the cursor begins and ends. */
int64_t tti_area_place_at(int item, int x, int y);
int64_t tti_area_rows_away(int item, int rows);
int64_t tti_area_row_start(int item);
int64_t tti_area_row_end(int item);
int tti_area_is_log_at_end(const tti_item *item);
int tti_area_page(const tti_item *item); /* rows that can be seen */

/* Goes on with what takes long, for a few milliseconds. 1 if there is more to do. */
int tti_areas_work(void);

#endif
