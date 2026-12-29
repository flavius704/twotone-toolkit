/* TwoTone Parts (Sampler): every part of the toolkit in every state, one page for
 * each group. */
#include "twotone.h"

#include <stdio.h>

static struct {
    int window, quit, about;
    int tabs, weights, dialog;       /* buttons of the page "Structure" */
    int inner_pages, light, heavy;   /* what they change */
    int question, yes, no, answer;   /* the dialog, and where its answer is shown */
    int coolant, cut, tool;          /* the page "Choices" */
    int speed, speed_text, progress, busy, more;
    int measure;                     /* the page "Text" */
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

/* A name at the left, and room for something that shares what is left over. */
static void name_beside(int grid, const char *name) { tt_weight(tt_label(grid, name), 0, 0); }

static void choices_page(int page)
{
    static const char *const tools[] = {"3 mm end mill", "6 mm end mill", "8 mm end mill",
                                        "12 mm end mill", "90 degree chamfer"};
    int row = tt_grid(page, 2);
    int panel = tt_panel(row, "Checkbox and options");
    int grid;
    int item;
    char text[20];

    parts.coolant = tt_check(panel, "Coolant");
    tt_set_value(parts.coolant, 1);
    tt_set_enabled(tt_check(panel, "Disabled"), 0);
    tt_line(panel);
    parts.cut = tt_options(panel, 3);
    tt_add(parts.cut, "Climb");
    tt_add(parts.cut, "Usual");
    tt_add(parts.cut, "Disabled");
    tt_set_entry_enabled(parts.cut, 2, 0);
    tt_set_value(parts.cut, 1);

    grid = tt_grid(tt_panel(row, "Drop-down list"), 2);
    name_beside(grid, "Tool");
    parts.tool = tt_dropdown(grid);
    tt_weight(parts.tool, 1, 0);
    for (int i = 0; i < 5; i++)
        tt_add(parts.tool, tools[i]);
    tt_set_entry_enabled(parts.tool, 3, 0);
    tt_set_value(parts.tool, 1);
    name_beside(grid, "Many");
    item = tt_dropdown(grid);
    for (int i = 1; i <= 200; i++) {
        snprintf(text, sizeof text, "Program %d", i);
        tt_add(item, text);
    }
    name_beside(grid, "Disabled");
    item = tt_dropdown(grid);
    tt_add(item, "6 mm end mill");
    tt_set_value(item, 0);
    tt_set_enabled(item, 0);

    grid = tt_grid(tt_panel(page, "Slider and progress"), 3);
    name_beside(grid, "Feed");
    parts.speed = tt_slider(grid);
    tt_weight(parts.speed, 1, 0);
    tt_set_range(parts.speed, 10, 200, 5);
    tt_set_value(parts.speed, 100);
    parts.speed_text = tt_label(grid, "100 %");
    name_beside(grid, "Disabled");
    item = tt_slider(grid);
    tt_set_value(item, 60);
    tt_set_enabled(item, 0);
    tt_label(grid, "60 %");
    name_beside(grid, "Progress");
    parts.progress = tt_progress(grid);
    tt_set_value(parts.progress, 60);
    tt_label(grid, "");
    name_beside(grid, "No end known");
    parts.busy = tt_progress(grid);
    tt_set_value(parts.busy, -1);
    parts.more = tt_button(grid, "Go on");
}

static int named_field(int grid, const char *name, const char *text)
{
    int field;

    name_beside(grid, name);
    field = tt_field(grid, text);
    tt_weight(field, 1, 0);
    return field;
}

/* A field for something like 18,5: digits, and one comma or point among them. */
static int is_measure(const char *text)
{
    int commas = 0;
    int digits = 0;

    for (; *text != '\0'; text++) {
        if (*text == ',' || *text == '.')
            commas++;
        else if (*text >= '0' && *text <= '9')
            digits++;
        else
            return 0;
    }
    return digits > 0 && commas <= 1;
}

static int check_measure(void)
{
    char text[100];

    tt_text(parts.measure, text, sizeof text);
    return tt_set_valid(parts.measure, is_measure(text));
}

static void text_page(int page)
{
    int grid = tt_grid(tt_panel(page, "Text field"), 4);
    int item;

    named_field(grid, "Normal", "\xC5\xA0onas, kair\xC4\x97");
    named_field(grid, "Too long", "Virtuv\xC4\x97s fasadai, de\xC5\xA1in\xC4\x97 pus\xC4\x97, "
                                  "antras variantas, su skyl\xC4\x97mis vyriams");
    tt_set_enabled(named_field(grid, "Disabled", "\xC5\xA0onas, kair\xC4\x97"), 0);
    tt_set_read_only(named_field(grid, "Read only", "\xC5\xA0onas, kair\xC4\x97"), 1);
    name_beside(grid, "Password");
    item = tt_password(grid);
    tt_weight(item, 1, 0);
    tt_set_text(item, "password");
    parts.measure = named_field(grid, "Only a measure", "18,5,2");
    tt_set_valid(parts.measure, 0);
    tt_set_hint(named_field(grid, "Hint", ""), "(name of the job)");

    grid = tt_grid(tt_panel(page, "Number field"), 4);
    name_beside(grid, "Depth, mm");
    item = tt_number(grid, 1);
    tt_weight(item, 1, 0);
    tt_set_range(item, 0, 500, 5);
    tt_set_value(item, 195);
    name_beside(grid, "Disabled");
    item = tt_number(grid, 1);
    tt_weight(item, 1, 0);
    tt_set_range(item, 0, 500, 5);
    tt_set_value(item, 195);
    tt_set_enabled(item, 0);

    grid = tt_panel(page, "Text area");
    tt_weight(grid, 1, 1);
    tt_area(grid, "Pirma frezuoti skyles, tada kont\xC5\xABr\xC4\x85.\n"
                  "Plok\xC5\xA1t\xC4\x97 18 mm, perpjauti 1,5 mm giliau.\n"
                  "Klausimai: Flavius\n\nSecond side tomorrow.\n\n"
                  "A long line is broken at words, and it is broken again when the window gets "
                  "another size. Nothing is added to the text for that.\n\nThe end.");
}

static int show_speed(void)
{
    char text[20];
    int speed = 0;

    tt_value(parts.speed, &speed);
    snprintf(text, sizeof text, "%d %%", speed);
    return tt_set_text(parts.speed_text, text);
}

/* Five more percent, and round again. */
static int go_on(void)
{
    int done = 0;

    tt_value(parts.progress, &done);
    tt_set_value(parts.busy, -1);
    return tt_set_value(parts.progress, done < 100 ? done + 5 : 0);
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
    choices_page(tt_page(pages, "Choices"));
    text_page(tt_page(pages, "Text"));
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
    if (item == parts.more)
        return go_on();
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
        if (event.type == TT_EVENT_CHANGE && event.item == parts.speed)
            result = show_speed();
        if (event.type == TT_EVENT_CHANGE && event.item == parts.measure)
            result = check_measure();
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
