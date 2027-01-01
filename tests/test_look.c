/* Draws every item in every state and compares with the stored pictures.
 * Usage: test_look STORED_DIRECTORY OUTPUT_DIRECTORY */
#include "paint.h"
#include "stored.h"
#include "twotone.h"

static void draw_buttons(int scale)
{
    static const struct {
        const char *text;
        int state;
    } states[] = {
        {"Normal", 0}, {"Pressed", TTI_PRESSED}, {"Disabled", TTI_DISABLED},
        {"Focus", TTI_FOCUSED}, {"Focus", TTI_FOCUSED | TTI_PRESSED},
        {"Focus", TTI_FOCUSED | TTI_DISABLED}, {"Stop", TTI_STOP},
        {"Stop", TTI_STOP | TTI_PRESSED}, {"Stop", TTI_STOP | TTI_DISABLED},
    };
    tti_picture picture = {0};

    start(&picture, 326, 182, scale);
    for (int i = 0; i < 9; i++) {
        tti_rect rect = {14 + i % 3 * 102, 14 + i / 3 * 56, 90, TTI_BUTTON_HEIGHT};
        tti_paint_button(&picture, rect, &tti_font_bold, states[i].text, states[i].state);
    }
    compare("buttons", &picture);
    tti_picture_free(&picture);
}

static void draw_large_buttons(int scale)
{
    static const char *const texts[] = {"C", "10000", "100000000", "+/-", "\xE2\x86\x90", "="};
    tti_picture picture = {0};

    start(&picture, 244, 128, scale);
    for (int i = 0; i < 6; i++) {
        tti_rect rect = {14 + i % 3 * 74, 14 + i / 3 * 56, 62, TTI_BUTTON_HEIGHT};
        tti_paint_button(&picture, rect, &tti_font_large, texts[i], 0);
    }
    compare("large-buttons", &picture);
    tti_picture_free(&picture);
}

static void draw_symbols(int scale)
{
    static const struct {
        const char *text;
        int symbol, is_after, state, width;
    } buttons[] = {
        {"Previous", TT_SYMBOL_PREVIOUS, 0, 0, 106},
        {"Next", TT_SYMBOL_NEXT, 1, 0, 74},
        {"Fullscreen", TT_SYMBOL_FULLSCREEN, 0, 0, 128},
        {"Previous", TT_SYMBOL_PREVIOUS, 0, TTI_PRESSED, 106},
        {"Next", TT_SYMBOL_NEXT, 1, TTI_DISABLED, 74},
        {"Fullscreen", TT_SYMBOL_FULLSCREEN, 0, TTI_STOP | TTI_FOCUSED, 128},
        {"", TT_SYMBOL_PREVIOUS, 0, 0, TTI_BUTTON_HEIGHT},
        {"", TT_SYMBOL_NEXT, 0, TTI_PRESSED, TTI_BUTTON_HEIGHT},
        {"", TT_SYMBOL_FULLSCREEN, 0, 0, TTI_BUTTON_HEIGHT},
        /* Wider than it has to be, and one that has not enough room. */
        {"Next", TT_SYMBOL_NEXT, 1, 0, 120},
        {"Previous", TT_SYMBOL_PREVIOUS, 0, 0, 80},
    };
    tti_picture picture = {0};
    int x = 14;
    int y = 14;

    start(&picture, 364, 238, scale);
    for (int i = 0; i < 11; i++) {
        tti_rect rect = {x, y, buttons[i].width, TTI_BUTTON_HEIGHT};
        tti_paint_symbol_button(&picture, rect, &tti_font_bold, buttons[i].text,
                                buttons[i].symbol, buttons[i].is_after, buttons[i].state);
        x += i % 3 == 2 ? 14 - x : buttons[i].width + TTI_GAP;
        y += i % 3 == 2 ? TTI_BUTTON_HEIGHT + TTI_GAP : 0;
    }
    /* Too low for its font: a smaller one is taken. */
    tti_paint_symbol_button(&picture, (tti_rect){x, y, 80, 30}, &tti_font_large, "Next",
                            TT_SYMBOL_NEXT, 1, 0);
    compare("symbols", &picture);
    tti_picture_free(&picture);
}

static void draw_displays(int scale)
{
    static const char *const texts[] = {"-0.00000000001", "12345678901234567890",
                                        "123456789012345678901234567890123456", ""};
    tti_picture picture = {0};

    start(&picture, 280, 280, scale);
    for (int i = 0; i < 4; i++)
        tti_paint_display(&picture, (tti_rect){14, 14 + i * 66, 252, TTI_DISPLAY_HEIGHT},
                          texts[i]);
    compare("displays", &picture);
    tti_picture_free(&picture);
}

static void draw_bars(int scale)
{
    tti_picture picture = {0};
    int width = 314;

    start(&picture, width, 260, scale);
    tti_paint_title_bar(&picture, (tti_rect){0, 0, width, TTI_TITLE_HEIGHT}, "Calculator", 0);
    tti_paint_menu_bar(&picture, (tti_rect){0, 28, width, TTI_MENU_BAR_HEIGHT});
    tti_paint_menu_title(&picture, (tti_rect){4, 28, 56, TTI_MENU_BAR_HEIGHT}, "File",
                         TTI_PRESSED);
    tti_paint_menu_title(&picture, (tti_rect){60, 28, 56, TTI_MENU_BAR_HEIGHT}, "Help", 0);
    tti_paint_menu(&picture, (tti_rect){4, 62, 180, 127});
    tti_paint_menu_entry(&picture, (tti_rect){6, 64, 173, 40}, "Open", "Ctrl+O", 0, TTI_PRESSED);
    tti_paint_menu_entry(&picture, (tti_rect){6, 104, 173, 40}, "Save", "Ctrl+S", 0, TTI_DISABLED);
    tti_paint_menu_entry(&picture, (tti_rect){6, 144, 173, 40}, "Quit", "Ctrl+Q", 0, 0);
    tti_paint_title_bar(&picture, (tti_rect){0, 200, width, TTI_TITLE_HEIGHT},
                        "A title that is far too long for its bar", TTI_PRESSED);
    /* Too narrow for the shortcut, and too narrow for the text. */
    tti_paint_menu_entry(&picture, (tti_rect){190, 66, 118, 40}, "Preferences", "Ctrl+P", 0, 0);
    tti_paint_menu_entry(&picture, (tti_rect){190, 110, 118, 40}, "A long entry", "", 0, 0);
    compare("bars", &picture);
    tti_picture_free(&picture);
}

static void draw_letters(int scale)
{
    static const tti_font *const fonts[] = {&tti_font_normal, &tti_font_bold, &tti_font_large};
    static const char *const lines[] = {"Z2 0O 1lI| 5S 8B", "Probe Z Probe 2",
                                        "ĄČĘĖĮŠŲŪŽąčęėįšųūž", "?\xF0\x9F\x98\x80 \xFF\n ?"};
    tti_picture picture = {0};
    int y = 4;

    start(&picture, 300, 264, scale);
    for (int font = 0; font < 3; font++) {
        for (int line = 0; line < 4; line++) {
            tti_text(&picture, fonts[font], 4, y, lines[line], TTI_INK);
            y += fonts[font]->height;
        }
    }
    compare("letters", &picture);
    tti_picture_free(&picture);
}

int main(int count, char **arguments)
{
    if (count != 3)
        return 2;
    stored_directory = arguments[1];
    output_directory = arguments[2];
    mkdir(output_directory, 0777);
    for (int scale = 1; scale <= 3; scale++) {
        draw_buttons(scale);
        draw_large_buttons(scale);
        draw_symbols(scale);
        draw_displays(scale);
        draw_bars(scale);
        draw_letters(scale);
    }
    return CHECK_RESULT();
}
