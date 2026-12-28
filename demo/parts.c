/* TwoTone Parts (Sampler): every part of the toolkit in every state, one page for
 * each group. */
#include "twotone.h"

#include <stdio.h>

static struct {
    int window, quit, about;
    int tabs, weights, dialog;       /* buttons of the page "Structure" */
    int inner_pages, light, heavy;   /* what they change */
    int question, yes, no, answer;   /* the dialog, and where its answer is shown */
} parts;

static void structure_page(int page)
{
    int grid = tt_grid(page, 3);
    int panel = tt_panel(grid, "Panel, weight 2");
    int row;
    int scroll;

    parts.heavy = panel;
    tt_label(panel, "A label on one line.");
    tt_label(panel, "A longer label is wrapped when the panel gets narrow, and the panel "
                    "grows with it.");
    row = tt_grid(panel, 4);
    tt_weight(tt_button(row, "Normal"), 0, 0);
    tt_set_stop(tt_button(row, "Stop"), 1);
    tt_set_enabled(tt_button(row, "Disabled"), 0);

    panel = tt_panel(grid, "Panel, weight 1");
    parts.light = panel;
    tt_label(panel, "Gets half as much of the space that is left.");
    tt_line(panel);
    tt_label(panel, "A line separates.");
    parts.weights = tt_button(panel, "Swap weights");

    scroll = tt_scroll(grid, "Scrolled area");
    tt_label(scroll, "When the content is taller than its place, a scroll bar appears.");
    tt_label(scroll, "It is wide enough for a finger. The dots are the way, the black bar is "
                     "where you are.");
    for (int i = 1; i <= 12; i++) {
        char text[20];
        snprintf(text, sizeof text, "Button %d", i);
        tt_button(scroll, text);
    }
    tt_weight(parts.heavy, 2, 0);
    tt_weight(parts.light, 1, 0);
    tt_weight(scroll, 1, 0);

    parts.inner_pages = tt_pages(page);
    panel = tt_page(parts.inner_pages, "General");
    tt_label(panel, "The page \"General\". Its tab is joined to it, the others are cut off by "
                    "the line. Try them.");
    row = tt_grid(panel, 3);
    parts.dialog = tt_button(row, "Open a dialog");
    parts.tabs = tt_button(row, "Next page");
    parts.answer = tt_label(row, "No answer yet.");
    tt_weight(parts.dialog, 0, 0);
    tt_weight(parts.answer, 1, 0);
    tt_label(tt_page(parts.inner_pages, "Files"), "The page \"Files\".");
    tt_label(tt_page(parts.inner_pages, "Machine"), "The page \"Machine\".");
    tt_set_enabled(tt_page(parts.inner_pages, "Disabled"), 0);
}

static int open_dialog(void)
{
    int row;

    if (parts.question != 0)
        return 0;
    parts.question = tt_dialog(parts.window, "Dialog window");
    tt_label(parts.question, "Belongs to a main window and stays in front of it.");
    row = tt_grid(parts.question, 3);
    tt_weight(tt_label(row, ""), 1, 0);
    parts.no = tt_button(row, "Cancel");
    parts.yes = tt_button(row, "OK");
    tt_set_key(parts.yes, TT_KEY_ENTER, 0);
    return tt_show(parts.question);
}

static void close_dialog(const char *answer)
{
    tt_close(parts.question);
    parts.question = 0;
    tt_set_text(parts.answer, answer);
}

static int build(void)
{
    int menu;
    int pages;

    tt_set_application("twotone-parts-sampler");
    parts.window = tt_window("TwoTone Parts (Sampler)", TT_COLOURS_2);
    if (parts.window < 0)
        return parts.window;
    menu = tt_menu(parts.window, "File");
    parts.quit = tt_menu_item(menu, "Quit");
    tt_set_key(parts.quit, 'q', TT_CTRL);
    menu = tt_menu(parts.window, "Help");
    parts.about = tt_menu_item(menu, "About");
    tt_set_size(parts.window, 900, 620);
    pages = tt_pages(parts.window);
    structure_page(tt_page(pages, "Structure"));
    return tt_show(parts.window);
}

static int swap_weights(void)
{
    static int swapped;

    swapped = !swapped;
    tt_weight(parts.heavy, swapped ? 1 : 2, 0);
    return tt_weight(parts.light, swapped ? 2 : 1, 0);
}

static int press(int item)
{
    int page = 0;

    if (item == parts.weights)
        return swap_weights();
    if (item == parts.dialog)
        return open_dialog();
    if (item == parts.tabs) {
        tt_value(parts.inner_pages, &page);
        return tt_set_value(parts.inner_pages, page + 1);
    }
    if (parts.question != 0 && item == parts.yes)
        close_dialog("The answer was OK.");
    if (parts.question != 0 && item == parts.no)
        close_dialog("The answer was Cancel.");
    if (item == parts.about)
        return tt_about(parts.window, "TwoTone Parts (Sampler)", "0.1.0",
                        "Copyright (c) 2026 Konstantinas F. Pacevi\xC4\x8Dius\nMIT licence\n\n"
                        "The letters are from the Terminus Font, Copyright (c) 2020 Dimitar "
                        "Toshkov Zhekov, SIL Open Font License 1.1.");
    return 0;
}

static int run(void)
{
    int result = build();
    tt_event event;

    while (result >= 0 && (result = tt_wait(&event, -1)) == 1) {
        if (event.type == TT_EVENT_CLOSE && event.window == parts.window)
            return 0;
        if (event.type == TT_EVENT_CLOSE)
            close_dialog("The dialog was closed.");
        if (event.type == TT_EVENT_PRESS && event.item == parts.quit)
            return 0;
        if (event.type == TT_EVENT_PRESS)
            result = press(event.item);
    }
    return result;
}

int main(void)
{
    int result = tt_init(TT_API_1);

    if (result == 0) {
        result = run();
        tt_quit();
    }
    if (result < 0) {
        fprintf(stderr, "Parts: %s\n", tt_error_text(result));
        return 1;
    }
    return 0;
}
