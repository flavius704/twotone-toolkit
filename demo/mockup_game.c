/* A mock-up: the dialog in which a library of games describes one game. It only looks;
 * nothing is saved. It shows that the parts are enough for a long form, and that such a
 * form can still be used on 640 x 480. */
#include "twotone.h"

#include <stdio.h>

static struct {
    int window, games, edit;      /* the window behind */
    int dialog, cancel, save;
    int id, facts, add, remove;   /* the page "General" */
    int path, choose, chooser;    /* the page "Versions" */
} mockup;

static int field(int form, const char *name, const char *text)
{
    int item;

    tt_weight(tt_label(form, name), 0, 0);
    item = tt_field(form, text);
    tt_weight(item, 1, 0);
    return item;
}

static int area(int form, const char *name, const char *text, int height)
{
    int item;

    tt_weight(tt_label(form, name), 0, 0);
    item = tt_area(form, text);
    tt_weight(item, 1, 0);
    tt_set_size(item, 0, height);
    return item;
}

static int choice(int form, const char *name, const char *const *entries, int count)
{
    int item;

    tt_weight(tt_label(form, name), 0, 0);
    item = tt_dropdown(form);
    tt_weight(item, 1, 0);
    for (int i = 0; i < count; i++)
        tt_add(item, entries[i]);
    tt_set_value(item, 0);
    return item;
}

static void general_page(int page)
{
    static const char *const facts[][2] = {{"Bought", "2003, in Kaunas"}, {"Box", "on the shelf"}};
    static const char *const network[] = {"As the settings say", "Allowed", "Not allowed"};
    static const char *const formats[] = {"Markdown", "Plain text"};
    int form = tt_grid(tt_scroll(page, ""), 2);
    int row;
    int year;

    tt_weight(form, 0, 1);
    field(form, "Title", "Snail Labyrinth");
    mockup.id = field(form, "Id", "snail-labyrinth");
    tt_set_help(mockup.id, "Short, and only once in the library. The command line uses it.");
    field(form, "Developer", "Night Garden");
    field(form, "Publisher", "");
    tt_weight(tt_label(form, "Year"), 0, 0);
    year = tt_number(form, 0);
    tt_set_range(year, 1950, 2100, 1);
    tt_set_value(year, 2003);
    field(form, "Genre", "Puzzle");
    tt_set_hint(field(form, "Platform", ""), "DOS, Windows, Linux");
    tt_set_hint(field(form, "Status", "playing"), "playing, finished, broken");
    tt_label(form, "");
    tt_set_value(tt_check(form, "Favourite"), 1);
    choice(form, "Network", network, 3);
    choice(form, "Format of the notes", formats, 2);
    area(form, "Notes", "The third door opens only at night.\nŽvakė yra rūsyje.", 100);
    tt_set_help(area(form, "Links", "Map | maps/labyrinth.png", 60),
                "One in each line: title | path");

    tt_weight(tt_label(form, "More facts"), 0, 0);
    mockup.facts = tt_table(form, 2);
    tt_set_size(mockup.facts, 0, 150);
    tt_set_column(mockup.facts, 0, "Field", TT_COLUMN_SORT_TEXT);
    tt_set_column(mockup.facts, 1, "Value", 0);
    for (int i = 0; i < 2; i++)
        tt_set_cell(mockup.facts, tt_add(mockup.facts, facts[i][0]), 1, facts[i][1]);
    tt_label(form, "");
    row = tt_grid(form, 2);
    mockup.add = tt_button(row, "Add");
    mockup.remove = tt_button(row, "Remove");
}

static void version_page(int page)
{
    static const char *const versions[] = {"1.2 (default)", "1.0, Lithuanian"};
    static const char *const runners[] = {"Wine", "DOSBox-X", "Native", "Custom"};
    static const char *const sources[] = {"Folder", "Archive (ZIP, 7z)", "Layers"};
    int scroll;
    int form;
    int row;

    form = tt_grid(page, 2);
    choice(form, "Version", versions, 2);
    scroll = tt_scroll(page, "");
    tt_weight(scroll, 0, 1);
    form = tt_grid(scroll, 2);
    field(form, "Label", "1.2");
    choice(form, "Runner", runners, 4);
    tt_weight(tt_label(form, "Executable"), 0, 0);
    row = tt_grid(form, 2);
    mockup.path = tt_field(row, "game/labyrinth.exe");
    tt_weight(mockup.path, 1, 0);
    mockup.choose = tt_button(row, "Choose");
    tt_weight(mockup.choose, 0, 0);
    tt_set_help(area(form, "Arguments", "-window\n-nosound", 60), "One in each line.");
    choice(form, "Source", sources, 3);
    tt_set_help(field(form, "Never saved", "*.log, cache/**"), "Patterns of files.");
    tt_label(form, "");
    tt_check(form, "Save changes while the game runs");
    field(form, "Saves in", "Documents/Labyrinth");
}

static void advanced_page(int page)
{
    int text = tt_area(page, "{\n  \"id\": \"snail-labyrinth\",\n  \"title\": \"Snail Labyrinth\",\n"
                             "  \"year\": 2003,\n  \"favourite\": true\n}");

    tt_weight(text, 0, 1);
    tt_label(page, "This is what is saved. A change here is seen on the other pages.");
}

static int open_dialog(void)
{
    int pages;
    int row;

    mockup.dialog = tt_dialog(mockup.window, "Edit game");
    if (mockup.dialog < 0)
        return mockup.dialog;
    tt_set_size(mockup.dialog, 600, 420);
    pages = tt_pages(mockup.dialog);
    tt_weight(pages, 0, 1);
    general_page(tt_page(pages, "General"));
    version_page(tt_page(pages, "Versions"));
    advanced_page(tt_page(pages, "Advanced"));
    row = tt_grid(mockup.dialog, 3);
    tt_weight(tt_label(row, ""), 1, 0);
    mockup.cancel = tt_button(row, "Cancel");
    mockup.save = tt_button(row, "Save");
    tt_set_key(mockup.save, 's', TT_CTRL);
    tt_set_help(mockup.save, "Ctrl+S. In this mock-up it only closes the dialog.");
    return tt_show(mockup.dialog);
}

static void pressed(int item)
{
    if (item == mockup.edit) {
        open_dialog();
    } else if (item == mockup.cancel || item == mockup.save) {
        tt_close(mockup.dialog);
    } else if (item == mockup.add) {
        int row = tt_add(mockup.facts, "new");
        tt_set_value(mockup.facts, row);
    } else if (item == mockup.remove) {
        int row = -1;
        if (tt_value(mockup.facts, &row) == 0 && row >= 0)
            tt_remove(mockup.facts, row);
    } else if (item == mockup.choose) {
        mockup.chooser = tt_ask_file(mockup.dialog, TT_FILE_OPEN, "Executable", NULL,
                                     "Programs (*.exe *.sh)\nAll files (*)");
    }
}

static int run(void)
{
    static const char *const games[] = {"Night Freight", "Snail Labyrinth", "The Dyed Dragon"};
    char path[4096];
    tt_event event;
    int result;

    mockup.window = tt_window("Library (Mock-up)", TT_COLOURS_2);
    mockup.games = tt_list(mockup.window);
    tt_weight(mockup.games, 0, 1);
    for (int i = 0; i < 3; i++)
        tt_add(mockup.games, games[i]);
    tt_set_value(mockup.games, 1);
    mockup.edit = tt_button(mockup.window, "Edit game");
    result = tt_show(mockup.window);
    while (result >= 0 && (result = tt_wait(&event, -1)) >= 0) {
        if (event.type == TT_EVENT_CLOSE && event.window == mockup.window)
            return 0;
        if (event.type == TT_EVENT_CLOSE)
            tt_close(event.window);
        else if (event.type == TT_EVENT_PRESS)
            pressed(event.item);
        else if (event.type == TT_EVENT_ACTIVATE && event.item == mockup.games)
            open_dialog();
        else if (event.type == TT_EVENT_ANSWER && event.item == mockup.chooser &&
                 event.value == 1 && tt_answer(event.item, path, sizeof path) >= 0)
            tt_set_text(mockup.path, path);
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
    if (result < 0)
        fprintf(stderr, "Mock-up: %s\n", tt_error_text(result));
    return result < 0;
}
