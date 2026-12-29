#include <twotone.h>

int main(void)
{
    tt_event event;
    int window, button;

    if (tt_init(TT_API_1) < 0)
        return 1;
    window = tt_window("Hello", TT_COLOURS_2);
    tt_label(window, "This is a window.");
    button = tt_button(window, "Close");
    tt_show(window);
    while (tt_wait(&event, -1) > 0)
        if (event.type == TT_EVENT_CLOSE ||
            (event.type == TT_EVENT_PRESS && event.item == button))
            break;
    tt_quit();
    return 0;
}
