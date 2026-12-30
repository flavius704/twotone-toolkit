#include "edit_menu.h"
#include "field.h"
#include "item.h"
#include "toolkit.h"
#include "twotone.h"
#include "window.h"

/* A 0 is a line. The keys are only shown here: the field itself understands them. */
static const struct {
    int command;
    const char *text;
    int key, modifiers;
} rows[] = {
    {TT_EDIT_UNDO, "Undo", 'z', TT_CTRL},
    {0, "", 0, 0},
    {TT_EDIT_CUT, "Cut", 'x', TT_CTRL},
    {TT_EDIT_COPY, "Copy", 'c', TT_CTRL},
    {TT_EDIT_PASTE, "Paste", 'v', TT_CTRL},
    {TT_EDIT_DELETE, "Delete", TT_KEY_DELETE, 0},
    {0, "", 0, 0},
    {TT_EDIT_SELECT_ALL, "Select All", 'a', TT_CTRL},
};
enum { ROWS = sizeof rows / sizeof rows[0] };

/* All fields of a window share one menu, which is made when it is needed first. */
static int find_menu(int root)
{
    int menu;

    for (int i = tti_items[root].first; i >= 0; i = tti_items[i].next)
        if (tti_items[i].kind == TTI_CONTEXT && tti_items[i].edits)
            return i;
    menu = tti_add(TTI_CONTEXT, root, "");
    if (menu >= 0)
        tti_items[menu].edits = 1;
    return menu;
}

/* 0 if there is no memory. Then the next time goes on with what is missing. */
static int make_rows(int menu)
{
    int count = 0;

    for (int i = tti_items[menu].first; i >= 0; i = tti_items[i].next)
        count++;
    for (; count < ROWS; count++) {
        int kind = rows[count].command == 0 ? TTI_MENU_LINE : TTI_MENU_ENTRY;
        int entry = tti_add(kind, menu, rows[count].text);
        if (entry < 0)
            return 0;
        tti_items[entry].edits = 1;
        tti_items[entry].value = rows[count].command;
        tti_items[entry].keys[0].key = rows[count].key;
        tti_items[entry].keys[0].modifiers = rows[count].modifiers;
    }
    return 1;
}

int tti_edit_menu(int field)
{
    int menu = find_menu(tti_windows[tti_items[field].window].item);
    int possible = tti_field_possible(field);

    if (menu < 0 || !make_rows(menu))
        return -1;
    tti_items[menu].belongs_to = field;
    for (int i = tti_items[menu].first; i >= 0; i = tti_items[i].next)
        tti_items[i].disabled = (possible & tti_items[i].value) == 0;
    return menu;
}

void tti_edit_menu_chosen(int entry)
{
    tti_field_edit(tti_items[tti_items[entry].parent].belongs_to, tti_items[entry].value);
}
