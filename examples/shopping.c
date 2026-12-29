/* A shopping list: write something, press Enter, take away what is in the basket.
 *
 *     cc shopping.c -o shopping $(pkg-config --cflags --libs twotone)
 *
 * The same program is here in C++, Python and Rust, too. */
#include <stdio.h>
#include <twotone.h>

static int field, add, list, removes, counted, quit;

static void show_count(void)
{
    char text[40];
    int count = tt_count(list);
    int chosen = -1;

    snprintf(text, sizeof text, count == 1 ? "%d thing" : "%d things", count);
    tt_set_text(counted, text);
    tt_value(list, &chosen);
    tt_set_enabled(removes, chosen >= 0);
}

static void add_thing(void)
{
    char text[10001]; /* a field holds 10,000 bytes at most */

    if (tt_text(field, text, sizeof text) <= 0)
        return; /* nothing is written there */
    tt_add(list, text);
    tt_set_text(field, "");
    tt_set_focus(field);
    show_count();
}

static void remove_thing(void)
{
    int chosen = -1;

    tt_value(list, &chosen);
    if (chosen >= 0)
        tt_remove(list, chosen);
    show_count();
}

static int build(void)
{
    int window = tt_window("Shopping list", TT_COLOURS_2);
    int menu = tt_menu(window, "File");
    int top, bottom;

    quit = tt_menu_item(menu, "Quit");
    tt_set_key(quit, 'q', TT_CTRL);

    /* The field takes the space that is left over, the button only what it needs. */
    top = tt_grid(window, 2);
    field = tt_field(top, "");
    tt_set_hint(field, "What do you need?");
    tt_weight(field, 1, 0);
    add = tt_button(top, "Add");

    list = tt_list(window);
    tt_set_size(list, 360, 200);

    bottom = tt_grid(window, 2);
    counted = tt_label(bottom, "");
    tt_weight(counted, 1, 0);
    removes = tt_button(bottom, "Remove");
    tt_set_key(removes, TT_KEY_DELETE, 0);

    show_count();
    tt_set_focus(field);
    /* A wrong handle is an error everywhere, so one look at the end is enough here. */
    return tt_show(window);
}

int main(void)
{
    tt_event event;
    int result = tt_init(TT_API_1);

    if (result == 0)
        result = tt_set_application("twotone-example-shopping");
    if (result == 0)
        result = build();
    while (result >= 0 && (result = tt_wait(&event, -1)) >= 0) {
        if (event.type == TT_EVENT_CLOSE || (event.type == TT_EVENT_PRESS && event.item == quit))
            break;
        if (event.type == TT_EVENT_PRESS && event.item == add)
            add_thing();
        else if (event.type == TT_EVENT_ACTIVATE && event.item == field)
            add_thing();
        else if (event.type == TT_EVENT_PRESS && event.item == removes)
            remove_thing();
        else if (event.type == TT_EVENT_CHANGE && event.item == list)
            show_count();
    }
    if (result < 0)
        fprintf(stderr, "shopping: %s\n", tt_error_text(result));
    tt_quit();
    return result < 0;
}
