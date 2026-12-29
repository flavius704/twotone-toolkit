/* The server is gone, but nobody has noticed it yet: the next thing the program does is a call
 * that asks the server for something. Such a call and tt_quit() have to end, whichever it is. */
#include "user.h"

#include <signal.h>
#include <sys/socket.h>
#include <unistd.h>

enum { DIALOG, MENU, WINDOW, COPY, TYPE, LIST, TITLE, QUIT, CASES };

static void do_first(int what, int window, int field, int list, int dialog)
{
    int second;

    switch (what) {
    case DIALOG:
        tt_show(dialog);
        break;
    case MENU:
        key(window, TT_KEY_F1 + 9, 0);
        break;
    case WINDOW:
        second = tt_window("Second", 2);
        tt_label(second, "Text");
        tt_show(second);
        break;
    case COPY:
        tt_set_focus(field);
        key(window, 'a', TT_CTRL);
        key(window, 'c', TT_CTRL);
        key(window, 'v', TT_CTRL);
        break;
    case TYPE:
        tt_set_focus(field);
        break;
    case LIST:
        tt_set_focus(list);
        key(window, ' ', 0);
        break;
    case TITLE:
        for (int i = 0; i < 1000; i++)
            tt_set_text(window, i % 2 ? "One title" : "Another title");
        break;
    default:
        break;
    }
}

static void check_case(int what)
{
    int descriptor;
    int window;
    int field;
    int list;
    int dialog;
    int result;

    CHECK(tt_init(TT_API_1) == 0);
    window = tt_window("Cut", 2);
    tt_menu_item(tt_menu(window, "File"), "Quit");
    tt_button(window, "Button");
    field = tt_field(window, "Text");
    list = tt_dropdown(window);
    tt_add(list, "One");
    dialog = tt_dialog(window, "Dialog");
    tt_label(dialog, "Text");
    tt_show(window);
    settle();
    CHECK(tt_descriptors(&descriptor, 1) >= 1);
    shutdown(descriptor, SHUT_RDWR);
    alarm(10); /* a fault would never end */
    do_first(what, window, field, list, dialog);
    if (what != QUIT) {
        while ((result = tt_wait(&event, 100)) > 0)
            ;
        CHECK(result == TT_ERROR_SERVER_LOST);
    }
    tt_quit();
    alarm(0);
}

int main(void)
{
    signal(SIGPIPE, SIG_IGN);
    for (int round = 0; round < 3; round++)
        for (int what = 0; what < CASES; what++)
            check_case(what);
    return CHECK_RESULT();
}
