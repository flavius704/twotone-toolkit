/* The menu that every field and text area has for the right button, without the program. */
#ifndef TTI_EDIT_MENU_H
#define TTI_EDIT_MENU_H

/* The menu for this field, with what is possible now. A place in tti_items, or -1 if there is
 * no memory for it. The table can have moved. */
int tti_edit_menu(int field);
/* The user has chosen this entry of it. */
void tti_edit_menu_chosen(int entry);

#endif
