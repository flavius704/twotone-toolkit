/* A program with documents: tabs, a submenu, a window for searching, and only one copy of
 * itself. Prints what happens. For tests/drive_documents.py. */
#include "twotone.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int window;
static int pages;
static int tool;

static void add_document(const char *name)
{
    int page = tt_page(pages, name);

    tt_set_focus(tt_area(page, "Some text\n"));
    tt_set_value(pages, tt_count(pages) - 1);
}

static void open_tool(void)
{
    tool = tt_tool_window(window, "Find");
    tt_set_focus(tt_field(tool, ""));
    tt_show(tool);
}

static void take_files(int handed, int count)
{
    char path[1000];

    for (int i = 0; i < count; i++) {
        tt_handed(handed, i, path, sizeof path);
        printf("handed %s\n", path);
        add_document(strrchr(path, '/') + 1);
    }
    tt_handed_done(handed);
    tt_present(window);
}

static void handle(const tt_event *event, int find)
{
    char text[200] = "";

    if (event->item != 0 && event->type != TT_EVENT_HANDED)
        tt_text(event->item, text, sizeof text);
    switch (event->type) {
    case TT_EVENT_PRESS:
        printf("press %s\n", text);
        if (event->item == find)
            open_tool();
        break;
    case TT_EVENT_CHANGE:
        printf("change %s\n", text);
        break;
    case TT_EVENT_TAB_CLOSE:
        printf("close %s\n", text);
        tt_remove_page(event->item);
        break;
    case TT_EVENT_TAB_NEW:
        printf("new\n");
        add_document("fresh");
        break;
    case TT_EVENT_HANDED:
        take_files(event->item, event->value);
        break;
    case TT_EVENT_CLOSE:
        printf("closed\n");
        tt_close(event->window);
        break;
    default:
        break;
    }
}

int main(int count, char **arguments)
{
    tt_event event;
    int find;
    int menu;
    int result = tt_init(TT_API_1);

    if (result == 0)
        result = tt_hand_over("document-program", (const char *const *)arguments + 1, count - 1,
                              0);
    if (result == 1)
        printf("another copy has them\n");
    if (result != 0) {
        tt_quit();
        return result < 0;
    }
    window = tt_window("Documents", TT_COLOURS_2);
    menu = tt_menu(window, "File");
    tt_menu_item(menu, "New");
    menu = tt_submenu(menu, "Recent");
    tt_menu_item(menu, "First");
    tt_menu_item(menu, "Second");
    find = tt_menu_item(tt_menu(window, "Edit"), "Find");
    tt_set_key(find, 'f', TT_CTRL);
    pages = tt_pages(window);
    tt_set_tabs(pages, TT_TABS_CLOSE | TT_TABS_NEW);
    add_document("one");
    add_document("two");
    add_document("three");
    tt_set_size(window, 500, 300);
    result = tt_show(window);
    if (getenv("DOCUMENTS_TOOL") != NULL) /* together with the window it belongs to */
        open_tool();
    printf("ready\n");
    while (result >= 0) {
        fflush(stdout);
        result = tt_wait(&event, -1);
        if (result > 0)
            handle(&event, find);
        if (result > 0 && event.type == TT_EVENT_CLOSE && event.window == window)
            break;
    }
    tt_quit();
    return result < 0;
}
