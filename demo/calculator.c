/* TwoTone Calculator (Sampler): the example for programs with TT/AT in C.
 *
 *   calculator                   opens the window
 *   calculator --test KEYS...    prints the display after these keys, one line
 *                                for each argument, without a window */
#include "calculator_icon.h"
#include "engine.h"
#include "twotone.h"

#include <stdio.h>
#include <string.h>

/* The buttons, row by row. */
static const struct {
    const char *text;
    char key;         /* for the engine */
    int width;        /* in cells of the grid */
    int keyboard[4];  /* what presses it on the keyboard */
} buttons[] = {
    {"C", 'C', 1, {'c', TT_KEY_ESCAPE, TT_KEY_DELETE, 0}},
    {"\xE2\x86\x90", '<', 1, {TT_KEY_BACKSPACE, 0, 0, 0}}, /* an arrow to the left */
    {"+/-", '~', 1, {'~', 'n', 0, 0}},
    {"\xC3\xB7", '/', 1, {'/', ':', 0xF7, 0}}, /* the sign for division */
    {"7", '7', 1, {'7', 0, 0, 0}},
    {"8", '8', 1, {'8', 0, 0, 0}},
    {"9", '9', 1, {'9', 0, 0, 0}},
    {"\xC3\x97", '*', 1, {'*', 'x', 0xD7, 0}}, /* the sign for multiplication */
    {"4", '4', 1, {'4', 0, 0, 0}},
    {"5", '5', 1, {'5', 0, 0, 0}},
    {"6", '6', 1, {'6', 0, 0, 0}},
    {"-", '-', 1, {'-', 0, 0, 0}},
    {"1", '1', 1, {'1', 0, 0, 0}},
    {"2", '2', 1, {'2', 0, 0, 0}},
    {"3", '3', 1, {'3', 0, 0, 0}},
    {"+", '+', 1, {'+', 0, 0, 0}},
    {"0", '0', 2, {'0', 0, 0, 0}},
    {".", '.', 1, {'.', ',', 0, 0}},
    {"=", '=', 1, {'=', TT_KEY_ENTER, 0, 0}},
};

enum { BUTTONS = sizeof buttons / sizeof *buttons };

static int items[BUTTONS]; /* the handle of each button */
static int display;
static int quit_item;
static int about_item;

static int test(int count, char **arguments)
{
    char text[DISPLAY_SIZE];

    for (int i = 0; i < count; i++) {
        calculator engine = {0};
        for (const char *key = arguments[i]; *key != '\0'; key++)
            calculator_key(&engine, *key);
        calculator_display(&engine, text);
        puts(text);
    }
    return 0;
}

/* Remembers the first error. After one, the next calls may fail too, because
 * they get no handle, but the first one says why. */
static int first_error;

static int checked(int result)
{
    if (result < 0 && first_error == 0)
        first_error = result;
    return result;
}

/* Returns the window, or an error. */
static int make_window(void)
{
    int window;
    int file;
    int help;
    int grid;

    checked(tt_set_application("twotone-calculator-sampler"));
    checked(tt_set_icon(32, 32, 4, icon));
    window = checked(tt_window("TwoTone Calculator (Sampler)", TT_COLOURS_2));
    file = checked(tt_menu(window, "File"));
    help = checked(tt_menu(window, "Help"));
    quit_item = checked(tt_menu_item(file, "Quit"));
    checked(tt_set_key(quit_item, 'q', TT_CTRL));
    about_item = checked(tt_menu_item(help, "About Calculator"));
    display = checked(tt_display(window, "0"));
    grid = checked(tt_grid(window, 4));
    for (int i = 0; i < BUTTONS; i++) {
        items[i] = checked(tt_button(grid, buttons[i].text));
        checked(tt_set_font(items[i], "", 32));
        for (int k = 0; k < 4 && buttons[i].keyboard[k] != 0; k++)
            checked(tt_set_key(items[i], buttons[i].keyboard[k], 0));
        checked(tt_span(items[i], buttons[i].width, 1));
    }
    checked(tt_show(window));
    return first_error != 0 ? first_error : window;
}

static int run(void)
{
    calculator engine = {0};
    char text[DISPLAY_SIZE];
    tt_event event;
    int result;
    int window = make_window();

    if (window < 0)
        return window;
    while ((result = tt_wait(&event, -1)) > 0) {
        if (event.type == TT_EVENT_CLOSE)
            return 0;
        if (event.type != TT_EVENT_PRESS)
            continue;
        if (event.item == quit_item)
            return 0;
        if (event.item == about_item)
            tt_about(window, "TwoTone Calculator (Sampler)", "Version 0.1",
                     "Made with the TwoTone Application Toolkit.\n"
                     "Copyright (c) 2026 Konstantinas F. Pacevi\xC4\x8Dius.\n"
                     "MIT licence.\n\n"
                     "Letters from Terminus Font 4.49.1, changed.\n"
                     "Copyright (C) 2020 Dimitar Toshkov Zhekov.\n"
                     "SIL Open Font License 1.1.");
        for (int i = 0; i < BUTTONS; i++)
            if (event.item == items[i])
                calculator_key(&engine, buttons[i].key);
        calculator_display(&engine, text);
        tt_set_text(display, text);
    }
    return result;
}

int main(int count, char **arguments)
{
    int result;

    if (count > 1 && strcmp(arguments[1], "--test") == 0)
        return test(count - 2, arguments + 2);
    if (count > 1) {
        fprintf(stderr, "Usage: %s [--test KEYS...]\n", arguments[0]);
        return 2;
    }
    result = tt_init(TT_API_1);
    if (result == 0) {
        result = run();
        tt_quit();
    }
    if (result < 0) {
        fprintf(stderr, "Calculator: %s\n", tt_error_text(result));
        return 1;
    }
    return 0;
}
