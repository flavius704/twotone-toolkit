/* The parts in all their states, one sheet for each group. Compared with stored
 * pictures, at 1x only: the sheets are large.
 * Usage: test_parts STORED_DIRECTORY OUTPUT_DIRECTORY */
#include "paint.h"
#include "stored.h"

static void label(tti_picture *picture, int x, int y, int width, const char *text)
{
    tti_paint_label(picture,
                    (tti_rect){x, y - TTI_LABEL_PADDING, width,
                               tti_label_height(&tti_font_normal, text, width, 0)},
                    &tti_font_normal, text, 0);
}

static void button(tti_picture *picture, int x, int y, int width, const char *text, int state)
{
    tti_paint_button(picture, (tti_rect){x, y, width, TTI_BUTTON_HEIGHT}, &tti_font_bold, text,
                     state);
}

static void draw_structure(void)
{
    static const struct {
        const char *text;
        int x, width, state;
    } tabs[] = {{"Files", 118, 76, 0},
                {"Machine", 192, 90, 0},
                {"Disabled", 280, 100, TTI_DISABLED},
                {"General", 28, 92, TTI_OPEN}};
    tti_scrolled scrolled = {0, 150, 325};
    tti_picture picture = {0};

    start(&picture, 800, 780, 1);
    tti_paint_ground(&picture, (tti_rect){0, 0, 800, 780});
    tti_frame(&picture, (tti_rect){16, 16, 164, 44}, TTI_BORDER, TTI_INK);
    tti_fill(&picture, (tti_rect){18, 18, 160, 40}, TTI_PAPER);
    tti_text(&picture, &tti_font_large, 26, 22, "Structure", TTI_INK);

    tti_paint_panel(&picture, (tti_rect){16, 74, 502, 192}, "Panel, weight 2");
    label(&picture, 32, 120, 470, "A label on one line.");
    label(&picture, 32, 148, 470,
          "A longer label is wrapped when the panel gets narrow, and the panel grows with it.");
    button(&picture, 32, 202, 84, "Normal", 0);
    button(&picture, 132, 202, 76, "Focus", TTI_FOCUSED);
    button(&picture, 224, 202, 92, "Pressed", TTI_PRESSED);
    button(&picture, 328, 202, 100, "Disabled", TTI_DISABLED);
    tti_paint_panel(&picture, (tti_rect){532, 74, 252, 192}, "Panel, weight 1");
    label(&picture, 548, 120, 217, "Gets half as much of the space that is left.");
    tti_paint_line(&picture, (tti_rect){548, 170, 217, TTI_BORDER});
    label(&picture, 548, 186, 217, "A line separates.");

    tti_paint_panel(&picture, (tti_rect){16, 320, 768, 175}, "");
    for (int i = 0; i < 4; i++)
        tti_paint_tab(&picture, (tti_rect){tabs[i].x, 276, tabs[i].width, TTI_TAB_HEIGHT},
                      tabs[i].text, tabs[i].state);
    label(&picture, 32, 340, 730,
          "The page \"General\". Its tab is joined to it, the others are cut off by the line. "
          "Try them.");
    button(&picture, 32, 372, 76, "Apply", 0);

    tti_paint_panel(&picture, (tti_rect){16, 506, 377, 209}, "Scrolled area");
    label(&picture, 32, 552, 316,
          "When the content is taller than its place, a scroll bar appears.");
    label(&picture, 32, 600, 316,
          "It is wide enough for a finger. The dots are the way, the black bar is where you "
          "are.");
    tti_paint_scroll_bar(&picture, (tti_rect){360, 536, TTI_SCROLL_WIDTH, 174}, scrolled,
                         TTI_NOWHERE);
    tti_paint_panel(&picture, (tti_rect){429, 531, 333, 159}, "Dialog window");
    label(&picture, 445, 577, 298, "Belongs to a main window and stays in front of it.");
    button(&picture, 591, 627, 84, "Cancel", 0);
    button(&picture, 691, 627, 52, "OK", TTI_FOCUSED);
    compare("sheet-structure", &picture);
    tti_picture_free(&picture);
}

/* What the sheet above does not show, enlarged. */
static void draw_structure_details(int scale)
{
    tti_scrolled middle = {40, 100, 200};
    tti_scrolled end = {9900, 100, 10000};
    tti_picture picture = {0};

    start(&picture, 420, 210, scale);
    tti_paint_ground(&picture, (tti_rect){0, 0, 420, 210});
    tti_paint_panel(&picture, (tti_rect){8, 60, 260, 60}, "");
    tti_paint_tab(&picture, (tti_rect){104, 16, 80, TTI_TAB_HEIGHT}, "Other", TTI_FOCUSED);
    tti_paint_tab(&picture, (tti_rect){20, 16, 86, TTI_TAB_HEIGHT}, "Focus",
                  TTI_OPEN | TTI_FOCUSED);
    tti_paint_panel(&picture, (tti_rect){8, 130, 180, 70},
                    "A title that is too long for its panel");
    tti_paint_label(&picture, (tti_rect){24, 160, 150, 34}, &tti_font_normal,
                    "Averyveryverylongword cut\nand a second line", 0);
    tti_paint_scroll_bar(&picture, (tti_rect){290, 10, TTI_SCROLL_WIDTH, 180}, middle,
                         TTI_ARROW_UP);
    tti_paint_scroll_bar(&picture, (tti_rect){330, 10, TTI_SCROLL_WIDTH, 180}, end,
                         TTI_ARROW_DOWN);
    tti_paint_scroll_bar(&picture, (tti_rect){370, 10, TTI_SCROLL_WIDTH, 60}, end, TTI_NOWHERE);
    tti_paint_scroll_bar(&picture, (tti_rect){370, 90, TTI_SCROLL_WIDTH, 30}, end, TTI_NOWHERE);
    compare("structure", &picture);
    tti_picture_free(&picture);
}

static void panel(tti_picture *picture, int y, int height, const char *title)
{
    tti_paint_panel(picture, (tti_rect){16, y, 768, height}, title);
}

static void heading(tti_picture *picture, int width, const char *text)
{
    tti_frame(picture, (tti_rect){16, 16, width, 44}, TTI_BORDER, TTI_INK);
    tti_fill(picture, (tti_rect){18, 18, width - 4, 40}, TTI_PAPER);
    tti_text(picture, &tti_font_large, 32, 22, text, TTI_INK);
}

static void draw_choices(void)
{
    static const char *const states[] = {"Normal", "Focus", "Disabled", "Open"};
    static const char *const rows[] = {"Off", "Ticked", "Not chosen", "Chosen"};
    static const char *const sizes[] = {"3 mm", "6 mm", "8 mm", "12 mm"};
    static const int flags[] = {0, TTI_FOCUSED, TTI_DISABLED, 0};
    tti_picture picture = {0};

    start(&picture, 800, 940, 1);
    tti_paint_ground(&picture, (tti_rect){0, 0, 800, 940});
    heading(&picture, 116, "Choices");
    panel(&picture, 74, 259, "Checkbox and options");
    for (int row = 0; row < 4; row++)
        label(&picture, 32, 155 + 44 * row, 120, rows[row]);
    for (int column = 0; column < 3; column++) {
        int x = 170 + 204 * column;
        label(&picture, x, 121, 120, states[column]);
        for (int row = 0; row < 4; row++) {
            tti_rect rect = {x, 146 + 44 * row, 150, TTI_CHECK_HEIGHT};
            int state = flags[column] | (row % 2 == 1 ? TTI_CHOSEN : 0);
            if (row < 2)
                tti_paint_check(&picture, rect, "Coolant", state);
            else
                tti_paint_option(&picture, rect, row == 2 ? "Climb" : "Usual", state);
        }
    }

    panel(&picture, 344, 289, "Drop-down list");
    for (int column = 0; column < 4; column++) {
        int x = 32 + 188 * column;
        label(&picture, x, 391, 120, states[column]);
        tti_paint_dropdown(&picture, (tti_rect){x, 422, 170, TTI_FIELD_HEIGHT}, "6 mm",
                           flags[column]);
    }
    tti_paint_menu(&picture, (tti_rect){596, 460, 173, 4 * TTI_ROW_HEIGHT + 7});
    for (int row = 0; row < 4; row++)
        tti_paint_row(&picture,
                      (tti_rect){598, 462 + TTI_ROW_HEIGHT * row, 166, TTI_ROW_HEIGHT},
                      sizes[row], row == 1 ? TTI_PRESSED : row == 3 ? TTI_DISABLED : 0);

    panel(&picture, 644, 279, "Slider and progress");
    for (int row = 0; row < 3; row++) {
        static const char *const names[] = {"Slider", "Focus", "Disabled"};
        static const char *const numbers[] = {"120%", " 30%", " 60%"};
        static const tti_measure measures[] = {{10, 200, 120}, {0, 100, 30}, {0, 100, 60}};
        label(&picture, 32, 700 + 48 * row, 120, names[row]);
        tti_paint_slider(&picture, (tti_rect){170, 688 + 48 * row, 507, TTI_FIELD_HEIGHT},
                         measures[row], flags[row]);
        label(&picture, 733, 700 + 48 * row, 40, numbers[row]);
    }
    label(&picture, 32, 836, 120, "Progress");
    tti_paint_progress(&picture, (tti_rect){170, 832, 507, TTI_PROGRESS_HEIGHT},
                       (tti_measure){0, 100, 60}, 0);
    label(&picture, 32, 868, 120, "No end known");
    tti_paint_progress(&picture, (tti_rect){170, 864, 507, TTI_PROGRESS_HEIGHT},
                       (tti_measure){0, 0, -1}, 45);
    label(&picture, 741, 836, 40, "60%");
    label(&picture, 741, 868, 40, "412");
    compare("sheet-choices", &picture);
    tti_picture_free(&picture);
}

/* What the sheet above does not show, enlarged. */
static void draw_choices_details(int scale)
{
    tti_picture picture = {0};

    start(&picture, 420, 230, scale);
    tti_paint_option(&picture, (tti_rect){14, 10, 90, 32}, "One", TTI_FOCUSED | TTI_CHOSEN);
    tti_paint_option(&picture, (tti_rect){114, 10, 90, 32}, "Two", TTI_DISABLED | TTI_CHOSEN);
    tti_paint_check(&picture, (tti_rect){214, 10, 90, 32}, "Three", TTI_FOCUSED | TTI_CHOSEN);
    tti_paint_check(&picture, (tti_rect){314, 10, 90, 32}, "Too long for it", TTI_CHOSEN);
    tti_paint_dropdown(&picture, (tti_rect){14, 56, 120, 40}, "Something long", 0);
    tti_paint_dropdown(&picture, (tti_rect){150, 56, 60, 40}, "12", TTI_DISABLED);
    tti_paint_dropdown(&picture, (tti_rect){226, 56, 30, 40}, "12", 0); /* far too small */
    tti_paint_row(&picture, (tti_rect){270, 56, 140, 36}, "Chosen before", TTI_CHOSEN);
    tti_paint_slider(&picture, (tti_rect){14, 110, 180, 40}, (tti_measure){-5, 5, -5}, 0);
    tti_paint_slider(&picture, (tti_rect){214, 110, 180, 40}, (tti_measure){-5, 5, 5},
                     TTI_PRESSED | TTI_FOCUSED);
    tti_paint_progress(&picture, (tti_rect){14, 164, 180, 24}, (tti_measure){0, 7, 7}, 0);
    tti_paint_progress(&picture, (tti_rect){214, 164, 180, 24}, (tti_measure){0, 0, -1}, 0);
    tti_paint_progress(&picture, (tti_rect){14, 198, 180, 24}, (tti_measure){0, 1000, 3}, 0);
    tti_paint_progress(&picture, (tti_rect){214, 198, 60, 24}, (tti_measure){0, 0, -1}, 9999);
    compare("choices", &picture);
    tti_picture_free(&picture);
}

int main(int count, char **arguments)
{
    if (count != 3)
        return 2;
    stored_directory = arguments[1];
    output_directory = arguments[2];
    mkdir(output_directory, 0777);
    draw_structure();
    draw_choices();
    for (int scale = 1; scale <= 3; scale++) {
        draw_structure_details(scale);
        draw_choices_details(scale);
    }
    return CHECK_RESULT();
}
