/* TwoTone Parts (Sampler): every part of the toolkit in every state, one page for
 * each group. */
#include "snail.h"
#include "twotone.h"
#include "twotone_options.h"

#include <stdio.h>
#include <stdlib.h>

static struct {
    int window, quit, about;
    int tabs, weights, dialog;       /* buttons of the page "Structure" */
    int inner_pages, light, heavy;   /* what they change */
    int question, yes, no, answer;   /* the dialog, and where its answer is shown */
    int milk, cup, drink;            /* the page "Choices" */
    int zoom, zoom_text, progress, busy, more;
    int measure, area;               /* the page "Text" */
    int games, fruit, fruits, log;   /* the page "Data" */
    int black[2], coloured;          /* the places for pictures */
    int photo;                       /* is the first one a photograph? */
    int message, line, open, save, folder, font, print; /* the page "Asking": its buttons */
    int asked_font; /* the question for a font */
    int answers;                     /* the log beside them */
    int films, play, edit, full, gone; /* a list, and its context menu */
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
    tt_label(scroll, "It is wide enough for a finger. The dots are the way, the solid bar is "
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
    tt_label(tt_page(parts.inner_pages, "Details"), "The page \"Details\".");
    tt_set_enabled(tt_page(parts.inner_pages, "Disabled"), 0);
}

/* A name at the left, and room for something that shares what is left over. */
static void name_beside(int grid, const char *name) { tt_weight(tt_label(grid, name), 0, 0); }

static void choices_page(int page)
{
    static const char *const drinks[] = {"Coffee", "Green tea", "Black tea", "Hot chocolate",
                                         "Apple juice"};
    int row = tt_grid(page, 2);
    int panel = tt_panel(row, "Checkbox and options");
    int grid;
    int item;
    char text[20];

    parts.milk = tt_check(panel, "With milk");
    tt_set_value(parts.milk, 1);
    tt_set_enabled(tt_check(panel, "Disabled"), 0);
    tt_line(panel);
    parts.cup = tt_options(panel, 3);
    tt_add(parts.cup, "Small");
    tt_add(parts.cup, "Large");
    tt_add(parts.cup, "Disabled");
    tt_set_entry_enabled(parts.cup, 2, 0);
    tt_set_value(parts.cup, 1);

    grid = tt_grid(tt_panel(row, "Drop-down list"), 2);
    name_beside(grid, "Drink");
    parts.drink = tt_dropdown(grid);
    tt_weight(parts.drink, 1, 0);
    for (int i = 0; i < 5; i++)
        tt_add(parts.drink, drinks[i]);
    tt_set_entry_enabled(parts.drink, 3, 0);
    tt_set_value(parts.drink, 1);
    name_beside(grid, "Many");
    item = tt_dropdown(grid);
    for (int i = 1; i <= 200; i++) {
        snprintf(text, sizeof text, "Page %d", i);
        tt_add(item, text);
    }
    name_beside(grid, "Disabled");
    item = tt_dropdown(grid);
    tt_add(item, "Green tea");
    tt_set_value(item, 0);
    tt_set_enabled(item, 0);

    grid = tt_grid(tt_panel(page, "Slider and progress"), 3);
    name_beside(grid, "Zoom");
    parts.zoom = tt_slider(grid);
    tt_weight(parts.zoom, 1, 0);
    tt_set_range(parts.zoom, 10, 200, 5);
    tt_set_value(parts.zoom, 100);
    parts.zoom_text = tt_label(grid, "100 %");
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

    named_field(grid, "Normal", "\xC5\xA0uo ir kat\xC4\x97");
    named_field(grid, "Too long", "Obuoli\xC5\xB3 pyragas su cinamonu, "
                                  "pagal mo\xC4\x8Diut\xC4\x97s recept\xC4\x85, "
                                  "su rie\xC5\xA1utais ir medumi");
    tt_set_enabled(named_field(grid, "Disabled", "\xC5\xA0uo ir kat\xC4\x97"), 0);
    tt_set_read_only(named_field(grid, "Read only", "\xC5\xA0uo ir kat\xC4\x97"), 1);
    name_beside(grid, "Password");
    item = tt_password(grid);
    tt_weight(item, 1, 0);
    tt_set_text(item, "password");
    parts.measure = named_field(grid, "Only a measure", "18,5,2");
    tt_set_valid(parts.measure, 0);
    tt_set_hint(named_field(grid, "Hint", ""), "(name of the file)");

    grid = tt_grid(tt_panel(page, "Number field"), 4);
    name_beside(grid, "Width, cm");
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
    parts.area = tt_area(
        grid, "Nupirkti duonos, s\xC5\xABrio ir obuoli\xC5\xB3.\n"
              "\xC5\xA0" "e\xC5\xA1tadien\xC4\xAF va\xC5\xBEiuojame prie e\xC5\xBE" "ero.\n"
              "Paskambinti mo\xC4\x8Diutei.\n\nThe tickets are on the table.\n\n"
              "A long line is broken at words, and it is broken again when the window gets "
              "another size. Nothing is added to the text for that.\n\nThe end.");
}

/* ---- Data ---- */

static void add_game(const char *name, const char *runner, const char *hours, const char *played)
{
    int row = tt_add(parts.games, name);

    tt_set_cell(parts.games, row, 1, runner);
    tt_set_cell(parts.games, row, 2, hours);
    tt_set_cell(parts.games, row, 3, played);
}

static int add_fruits(int parent, const char *name)
{
    int list;

    parent = tt_grid(parent, 1);
    tt_label(parent, name);
    list = tt_list(parent);
    tt_weight(list, 1, 1);
    tt_add(list, "Apple");
    tt_add(list, "Pear");
    tt_add(list, "Plum");
    tt_add(list, "Cherry");
    tt_set_entry_enabled(list, 3, 0);
    tt_set_value(list, 1);
    return list;
}

static void data_page(int page)
{
    static const char *const lines[] = {"09:12 Looking for new files", "09:12 412 files found",
                                        "09:13 letters/anna.txt copied",
                                        "09:14 music/evening.ogg copied",
                                        "09:15 notes.txt is the same", "09:15 Done"};
    int grid = tt_grid(page, 2);
    int panel = tt_panel(grid, "Table");
    int lists;

    tt_weight(panel, 3, 1);
    parts.games = tt_table(panel, 4);
    tt_set_column(parts.games, 0, "Game", TT_COLUMN_SORT_TEXT);
    tt_set_column(parts.games, 1, "Runner", TT_COLUMN_SORT_TEXT);
    tt_set_column(parts.games, 2, "Hours", TT_COLUMN_SORT_NUMBER | TT_COLUMN_RIGHT);
    tt_set_column(parts.games, 3, "Last played", 0);
    add_game("Night Freight", "Wine", "4", "3 November");
    add_game("\xC4\x84\xC5\xBEuol\xC5\xB3 giria", "DOSBox", "12", "Yesterday");
    add_game("Snail Labyrinth", "native", "31", "Today");
    add_game("\xC5\xBD" "em\xC4\x97s vartai", "Wine", "7", "12 June");
    add_game("The Dyed Dragon", "PS2", "0", "never");
    add_game("Paper Harbour", "native", "2,5", "1 June");
    add_game("Ninety Lamps", "Wine", "118", "Monday");
    tt_sort(parts.games, 0, 0);
    tt_set_value(parts.games, 2);

    panel = tt_panel(grid, "List");
    tt_weight(panel, 2, 1);
    lists = tt_grid(panel, 2);
    tt_weight(lists, 1, 1);
    parts.fruit = add_fruits(lists, "One");
    parts.fruits = add_fruits(lists, "Several");
    tt_set_multiple(parts.fruits, 1);

    panel = tt_panel(grid, "Log");
    tt_weight(panel, 3, 1);
    parts.log = tt_log(panel, 1000);
    for (int i = 0; i < 6; i++)
        tt_add(parts.log, lines[i]);

    panel = tt_panel(grid, "Picture");
    tt_weight(panel, 2, 1);
    parts.black[0] = tt_picture(panel);
}

enum { RED = 0xC01818, GREEN = 0x0B6B2E, YELLOW = 0xFFD633, WHITE = 0xFFFFFF };

static void picture_page(int page)
{
    int grid = tt_grid(page, 2);
    int panel = tt_panel(grid, "Two colours");
    int row;
    int item;

    tt_weight(grid, 1, 1);
    parts.black[1] = tt_picture(panel);
    tt_weight(parts.black[1], 1, 1);
    parts.photo = tt_check(panel, "Like a photograph: never a negative");
    tt_set_value(parts.photo, 1);
    panel = tt_panel(grid, "Full colour");
    parts.coloured = tt_picture(panel);
    tt_weight(parts.coloured, 1, 1);
    tt_label(panel, "Only in a window that declared full colour.");

    row = tt_grid(tt_panel(page, "Colours of their own"), 5);
    item = tt_button(row, "Stop");
    tt_set_stop(item, 1);
    tt_set_colours(item, RED, WHITE);
    tt_weight(item, 0, 0);
    item = tt_button(row, "Start");
    tt_set_colours(item, GREEN, WHITE);
    tt_weight(item, 0, 0);
    item = tt_button(row, "Disabled");
    tt_set_colours(item, RED, WHITE);
    tt_set_enabled(item, 0);
    tt_weight(item, 0, 0);
    item = tt_label(row, " Outside: 24 \xC2\xB0" "C ");
    tt_set_colours(item, YELLOW, 0x000000);
    tt_weight(item, 0, 0);
    item = tt_progress(row);
    tt_set_value(item, 60);
    tt_set_colours(item, RED, WHITE);
    tt_weight(item, 1, 0);
}

/* ---- Asking ---- */

static int explained(int parent, const char *text, const char *help)
{
    int button = tt_button(parent, text);

    tt_set_help(button, help);
    return button;
}

static void asking_page(int page)
{
    int grid = tt_grid(page, 2);
    int panel = tt_panel(grid, "Questions");
    int menu;

    tt_weight(panel, 0, 1);
    parts.message = explained(panel, "Message", "A text and one to three answers.");
    parts.line = explained(panel, "Ask for a line", "One line of text, for instance a name.");
    parts.open = explained(panel, "Open a file", "The program gets only a path. It does not "
                                                 "open the file.");
    parts.save = explained(panel, "Save a file", "Asks before a file is replaced. Nothing is "
                                                 "written here.");
    parts.folder = explained(panel, "Choose a folder", "The same, but only for folders.");
    parts.font = explained(panel, "Choose a font", "The program gets its name and its size.");
    if (TT_HAS_PRINT)
        parts.print = explained(panel, "Print", "Three pages, which this program draws.");

    grid = tt_grid(grid, 1);
    tt_weight(grid, 1, 1);
    panel = tt_panel(grid, "Context menu");
    tt_weight(panel, 1, 1);
    tt_label(panel, "Press a film with the right button, hold a finger on it, or press the Menu "
                    "key.");
    parts.films = tt_list(panel);
    tt_weight(parts.films, 1, 1);
    tt_set_help(parts.films, "This line explains what the pointer or the keyboard is at.");
    tt_add(parts.films, "Summer by the sea");
    tt_add(parts.films, "Birthday");
    tt_add(parts.films, "\xC5\xA0oki\xC5\xB3 vakaras");
    menu = tt_context_menu(parts.films);
    parts.play = tt_menu_item(menu, "Play");
    parts.edit = tt_menu_item(menu, "Edit");
    tt_set_key(parts.edit, TT_KEY_F1 + 1, 0);
    tt_line(menu);
    parts.full = tt_check(menu, "Full screen");
    tt_set_key(parts.full, TT_KEY_F1 + 10, 0);
    tt_set_value(parts.full, 1);
    parts.gone = tt_menu_item(menu, "Remove");
    tt_set_enabled(parts.gone, 0);
    panel = tt_panel(grid, "Answers");
    tt_weight(panel, 1, 1);
    parts.answers = tt_log(panel, 100);
}

static int ask(int item)
{
    static const char filters[] = "Texts (*.txt *.md)\nAll files (*)";

    if (item == parts.message)
        return tt_ask(parts.window, "Message",
                      "Save the changes to \"Shopping list\" before closing? Otherwise the last "
                      "12 minutes are lost.",
                      "Cancel", "Do not save", "Save");
    if (item == parts.line)
        return tt_ask_line(parts.window, "Name of the copy", "Shopping list (2)");
    if (item == parts.open)
        return tt_ask_file(parts.window, TT_FILE_OPEN, "Open a file", NULL, filters);
    if (item == parts.save)
        return tt_ask_file(parts.window, TT_FILE_SAVE, "Save as", "Shopping list.txt", filters);
    if (item == parts.folder)
        return tt_ask_file(parts.window, TT_FILE_FOLDER, "Choose a folder", NULL, NULL);
    if (item == parts.font)
        return parts.asked_font = tt_ask_font(parts.window, "Font of a text", "", 16,
                                              TT_FONT_SAME_WIDTH);
    if (TT_HAS_PRINT && item == parts.print)
        return tt_print(parts.window, "Parts Sampler", 0);
    return 0;
}

static int show_answer(const tt_event *event)
{
    char answer[4000] = "";
    char line[4100];

    if (event->value == 0)
        return tt_add(parts.answers, "Cancelled");
    if (tt_answer(event->item, answer, sizeof answer) < 0) /* a message has only a number */
        snprintf(line, sizeof line, "Answer %d", event->value);
    else if (event->item == parts.asked_font)
        snprintf(line, sizeof line, "%d, %s", event->value, answer[0] == '\0' ? "bundled" : answer);
    else
        snprintf(line, sizeof line, "%s", answer);
    return tt_add(parts.answers, line);
}

/* What can be drawn, once with each kind of font. */
static void draw_page(int print, int page)
{
    static const char *const fonts[] = {"", "sans", "serif"};
    static const char text[] =
        "What a program draws is text and lines, and no pixels. So it is sharp at any size, and "
        "the text can be searched and copied: \xC4\x85\xC4\x8D\xC4\x99\xC4\x97\xC4\xAF\xC5\xA1"
        "\xC5\xB3\xC5\xAB\xC5\xBE, 0O 1lI| 5S 8B.";
    enum { WIDTH = 600, SIZE = 20, FIRST = 80, BOXES = 260, SNAIL = 800, STRIDE = SNAIL / 8 };
    static unsigned char snail[SNAIL * STRIDE];
    char title[100];
    int y = FIRST;

    snprintf(title, sizeof title, "Page %d of 3", page);
    tt_draw_font(print, fonts[(page - 1) % 3], 40);
    tt_draw_text(print, 0, 0, title, -1);
    tt_draw_line(print, 0, 50, WIDTH, 50, 2);
    tt_draw_font(print, fonts[(page - 1) % 3], SIZE);
    for (const char *rest = text; *rest != '\0'; y += SIZE) {
        int bytes = tt_draw_fitting(print, rest, -1, WIDTH);
        if (bytes < 1)
            break;
        tt_draw_text(print, 0, y, rest, bytes);
        rest += bytes;
    }
    for (int i = 0; i < 10; i++) {
        tt_draw_box(print, i * 60, BOXES, 50, 50, i % 2 ? TT_DRAW_FILLED : i);
        tt_draw_line(print, i * 60, BOXES + 80, WIDTH - i * 60, BOXES + 280, 0);
    }
    snail_in_black(snail, STRIDE, SNAIL, SNAIL);
    tt_draw_picture(print, 0, BOXES + 320, 240, 240, TT_PICTURE_BITS, SNAIL, SNAIL, STRIDE, snail);
}

static void print_something(const tt_event *event)
{
    char answer[1000] = "";
    char line[1100];

    if (event->type == TT_EVENT_PAPER) {
        tt_set_pages(event->item, 3, 1);
    } else if (event->type == TT_EVENT_PAGE) {
        draw_page(event->item, event->value);
        tt_page_done(event->item);
    } else {
        tt_answer(event->item, answer, sizeof answer);
        snprintf(line, sizeof line, "%s%s", event->value > 0 ? "Printed: " : "Not printed. ",
                 answer);
        tt_add(parts.answers, line);
    }
}

/* The place has another size now, so there has to be another picture. */
static int draw_picture(int item)
{
    int is_photo = 1;
    int format = TT_PICTURE_RGB;
    int width = 0;
    int height = 0;
    int stride;
    int result = tt_picture_size(item, &width, &height);
    void *pixels;

    if (result != 0 || width < 1 || height < 1)
        return result;
    if (item != parts.coloured) {
        tt_value(parts.photo, &is_photo);
        format = is_photo ? TT_PICTURE_PHOTO : TT_PICTURE_BITS;
    }
    stride = format == TT_PICTURE_RGB ? width * 4 : (width + 7) / 8;
    pixels = malloc((size_t)stride * (size_t)height);
    if (pixels == NULL)
        return TT_ERROR_MEMORY;
    if (format == TT_PICTURE_RGB)
        snail_in_colours(pixels, width, height);
    else
        snail_in_black(pixels, stride, width, height);
    result = tt_set_picture(item, format, width, height, stride, pixels);
    free(pixels);
    return result;
}

/* Writes into the log what the user did with a table or a list. */
static int tell_row(const char *what, int item)
{
    char line[200] = "";
    int row = -1;
    int length = snprintf(line, sizeof line, "%s: ", what);

    tt_value(item, &row);
    if (row < 0 || tt_cell(item, row, 0, line + length, (int)sizeof line - length) < 0)
        snprintf(line, sizeof line, "%s: nothing", what);
    return tt_add(parts.log, line);
}

static int show_zoom(void)
{
    char text[20];
    int zoom = 0;

    tt_value(parts.zoom, &zoom);
    snprintf(text, sizeof text, "%d %%", zoom);
    return tt_set_text(parts.zoom_text, text);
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
    parts.window = tt_window("TwoTone Parts (Sampler)", TT_COLOURS_FULL);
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
    data_page(tt_page(pages, "Data"));
    picture_page(tt_page(pages, "Picture"));
    asking_page(tt_page(pages, "Asking"));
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
    if (item == parts.play || item == parts.edit)
        return tt_add(parts.answers, item == parts.play ? "Play" : "Edit");
    if (item == parts.about)
        return tt_about(parts.window, "TwoTone Parts (Sampler)", "0.1.0",
                        "Copyright (c) 2026 Konstantinas F. Pacevi\xC4\x8Dius\nMIT licence\n\n"
                        "The letters are from the Terminus Font, Copyright (c) 2020 Dimitar "
                        "Toshkov Zhekov, SIL Open Font License 1.1.");
    return ask(item);
}

/* Where the cursor of the text area is, as an editor would show it. */
static int show_place(void)
{
    char line[80];
    tt_text_info info;
    int result = tt_text_state(parts.area, &info);

    if (result != 0)
        return result;
    snprintf(line, sizeof line, "Line %ld, column %ld", (long)info.line, (long)info.column);
    return tt_set_status(parts.window, line, info.changed ? "Changed" : "");
}

static int run(void)
{
    int result = build();
    tt_event event;

    if (result == 0)
        result = show_place();
    while (result >= 0 && (result = tt_wait(&event, -1)) == 1) {
        if (event.type == TT_EVENT_CLOSE && event.window == parts.window)
            return 0;
        if (event.type == TT_EVENT_CLOSE)
            close_dialog("The dialog was closed.");
        if (event.type == TT_EVENT_PRESS && event.item == parts.quit)
            return 0;
        if (event.type == TT_EVENT_PRESS)
            result = press(event.item);
        if (event.type == TT_EVENT_CHANGE && event.item == parts.zoom)
            result = show_zoom();
        if (event.type == TT_EVENT_CHANGE && event.item == parts.photo)
            result = draw_picture(parts.black[1]);
        if (event.type == TT_EVENT_CHANGE && event.item == parts.measure)
            result = check_measure();
        if (event.type == TT_EVENT_CHANGE &&
            (event.item == parts.games || event.item == parts.fruit || event.item == parts.fruits))
            result = tell_row("Chosen", event.item);
        if (event.type == TT_EVENT_ACTIVATE && event.item == parts.games)
            result = tell_row("Started", event.item);
        if (event.item == parts.area &&
            (event.type == TT_EVENT_CURSOR || event.type == TT_EVENT_CHANGE))
            result = show_place();
        if (event.type == TT_EVENT_SORT)
            result = tt_add(parts.log, "Sorted by another column");
        if (event.type == TT_EVENT_ANSWER)
            result = show_answer(&event);
        if (event.type >= TT_EVENT_PAPER && event.type <= TT_EVENT_PRINTED)
            print_something(&event);
        if (event.type == TT_EVENT_SIZE)
            result = draw_picture(event.item);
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
