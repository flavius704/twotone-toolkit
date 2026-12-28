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

int main(int count, char **arguments)
{
    if (count != 3)
        return 2;
    stored_directory = arguments[1];
    output_directory = arguments[2];
    mkdir(output_directory, 0777);
    draw_structure();
    for (int scale = 1; scale <= 3; scale++)
        draw_structure_details(scale);
    return CHECK_RESULT();
}
