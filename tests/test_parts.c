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

static void heading(tti_picture *picture, const char *text)
{
    int width = tti_text_width(&tti_font_large, text) + 32;

    tti_frame(picture, (tti_rect){16, 16, width, 44}, TTI_BORDER, TTI_INK);
    tti_fill(picture, (tti_rect){18, 18, width - 4, 40}, TTI_PAPER);
    tti_text(picture, &tti_font_large, 32, 22, text, TTI_INK);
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
    tti_scrolled scrolled = {0, 150, 325, 0};
    tti_picture picture = {0};

    start(&picture, 800, 780, 1);
    tti_paint_ground(&picture, (tti_rect){0, 0, 800, 780});
    heading(&picture, "Structure");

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
                      tabs[i].text, TTI_TAB_PADDING, tabs[i].state);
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
    tti_scrolled middle = {40, 100, 200, 0};
    tti_scrolled end = {9900, 100, 10000, 0};
    tti_picture picture = {0};

    start(&picture, 420, 210, scale);
    tti_paint_ground(&picture, (tti_rect){0, 0, 420, 210});
    tti_paint_panel(&picture, (tti_rect){8, 60, 260, 60}, "");
    tti_paint_tab(&picture, (tti_rect){104, 16, 80, TTI_TAB_HEIGHT}, "Other",
                  TTI_TAB_PADDING, TTI_FOCUSED);
    tti_paint_tab(&picture, (tti_rect){20, 16, 86, TTI_TAB_HEIGHT}, "Focus",
                  TTI_TAB_PADDING, TTI_OPEN | TTI_FOCUSED);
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

static void draw_choices(void)
{
    static const char *const states[] = {"Normal", "Focus", "Disabled", "Open"};
    static const char *const rows[] = {"Off", "Ticked", "Not chosen", "Chosen"};
    static const char *const sizes[] = {"3 mm", "6 mm", "8 mm", "12 mm"};
    static const int flags[] = {0, TTI_FOCUSED, TTI_DISABLED, 0};
    tti_picture picture = {0};

    start(&picture, 800, 940, 1);
    tti_paint_ground(&picture, (tti_rect){0, 0, 800, 940});
    heading(&picture, "Choices");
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

static void field(tti_picture *picture, tti_rect rect, const char *text, int cursor, int from,
                  int to, int state)
{
    tti_edited line = {&tti_font_normal, text, (int)strlen(text), from, to, cursor, 0};

    tti_paint_field(picture, rect, 0, state);
    tti_paint_edited(picture, tti_field_room(rect, 0, state), rect.x + 12, &line);
}

static void number(tti_picture *picture, int x, int state)
{
    tti_rect rect = {x, 448, 134, TTI_FIELD_HEIGHT};

    field(picture, rect, "", -1, 0, 0, state);
    tti_paint_text(picture, tti_field_room(rect, 0, 0), &tti_font_normal, "19,5", TTI_AT_RIGHT,
                   TTI_INK);
    tti_paint_small_button(picture, (tti_rect){x + 142, 448, 40, 40}, "-", state);
    tti_paint_small_button(picture, (tti_rect){x + 190, 448, 40, 40}, "+", state);
}

static void draw_text(void)
{
    tti_rect room;
    static const char *const left[] = {"Normal", "Typing", "Disabled", "Password", "Try it"};
    static const char *const right[] = {"Selected", "Too long", "Read only", "Not valid", "Hint"};
    static const char *const lines[] = {"Pirma frezuoti skyles, tada kont\xC5\xABr\xC4\x85.",
                                        "Plok\xC5\xA1t\xC4\x97 18 mm, perpjauti 1,5 mm giliau.",
                                        "Klausimai: Flavius", "", "Second side tomorrow."};
    static const char name[] = "\xC5\xA0onas, kair\xC4\x97";
    static const char kitchen[] = "virtuv\xC4\x97s fasadai, de\xC5\xA1in\xC4\x97";
    tti_picture picture = {0};
    tti_rect rect = {536, 172, 230, TTI_FIELD_HEIGHT};
    tti_edited line = {&tti_font_normal, kitchen, sizeof kitchen - 1, 0, 0, sizeof kitchen - 1, 0};

    start(&picture, 800, 780, 1);
    tti_paint_ground(&picture, (tti_rect){0, 0, 800, 780});
    heading(&picture, "Text");
    panel(&picture, 74, 319, "Text field");
    for (int i = 0; i < 5; i++) {
        label(&picture, 32, 130 + 54 * i, 100, left[i]);
        label(&picture, 407, 130 + 54 * i, 100, right[i]);
    }
    field(&picture, (tti_rect){160, 118, 230, 40}, name, -1, 0, 0, 0);
    field(&picture, (tti_rect){536, 118, 230, 40}, name, -1, 0, 6, TTI_FOCUSED);
    field(&picture, (tti_rect){160, 172, 230, 40}, "\xC5\xA0onas, kai", 11, 0, 0, TTI_FOCUSED);
    tti_paint_field(&picture, rect, TTI_CUT_LEFT, TTI_FOCUSED);
    room = tti_field_room(rect, TTI_CUT_LEFT, 0);
    room.width += TTI_CARET; /* for the cursor after the last letter */
    tti_paint_edited(&picture, room, 562, &line);
    field(&picture, (tti_rect){160, 226, 230, 40}, name, -1, 0, 0, TTI_DISABLED);
    field(&picture, (tti_rect){536, 226, 230, 40}, name, -1, 0, 0, TTI_READ_ONLY);
    rect = (tti_rect){160, 280, 230, 40};
    tti_paint_field(&picture, rect, 0, TTI_WITH_EYE);
    line = (tti_edited){&tti_font_normal, "aciukaci", 8, 0, 0, -1, 1};
    tti_paint_edited(&picture, tti_field_room(rect, 0, 0), 172, &line);
    field(&picture, (tti_rect){536, 280, 230, 40}, "18,5,2", -1, 0, 0, TTI_WRONG);
    field(&picture, (tti_rect){160, 334, 230, 40}, "A\xC4\x8Di\xC5\xAB", -1, 0, 0, 0);
    field(&picture, (tti_rect){536, 334, 230, 40}, "(name of the job)", -1, 0, 0, 0);

    panel(&picture, 404, 103, "Number field");
    label(&picture, 32, 460, 100, "Depth, mm");
    label(&picture, 407, 460, 100, "Disabled");
    number(&picture, 160, 0);
    number(&picture, 536, TTI_DISABLED);

    panel(&picture, 518, 245, "Text area");
    rect = (tti_rect){36, 566, 726, 175};
    tti_paint_ring(&picture, rect);
    tti_frame(&picture, rect, TTI_BORDER, TTI_INK);
    for (int i = 0; i < 5; i++) {
        line = (tti_edited){&tti_font_normal, lines[i], (int)strlen(lines[i]), 0, 0, i == 2 ? 18 : -1, 0};
        if (i == 1) {
            line.from = 17;
            line.to = line.length;
        }
        tti_paint_edited(&picture, (tti_rect){48, 576 + 24 * i, 670, 24}, 48, &line);
    }
    tti_paint_scroll_bar(&picture, (tti_rect){732, 568, 28, 171}, (tti_scrolled){0, 40, 110, 0},
                         TTI_NOWHERE);
    compare("sheet-text", &picture);
    tti_picture_free(&picture);
}

/* What the sheet above does not show, enlarged. */
static void draw_text_details(int scale)
{
    static const char tabs[] = "G1\tX20\tY5";
    static const char middle[] = "aFrom the middle of a long name";
    tti_picture picture = {0};
    tti_rect rect = {214, 10, 180, 40};
    tti_edited line = {&tti_font_normal, middle, sizeof middle - 1, 6, 9, 20, 0};

    start(&picture, 410, 224, scale);
    field(&picture, (tti_rect){14, 10, 180, 40}, tabs, -1, 0, 4, 0);
    tti_paint_field(&picture, rect, TTI_CUT_LEFT | TTI_CUT_RIGHT, 0);
    tti_paint_edited(&picture, tti_field_room(rect, TTI_CUT_LEFT | TTI_CUT_RIGHT, 0), 230, &line);
    line = (tti_edited){&tti_font_normal, "secret", 6, 1, 3, 3, 1};
    rect = (tti_rect){14, 64, 180, 40};
    tti_paint_field(&picture, rect, 0, TTI_FOCUSED);
    tti_paint_edited(&picture, tti_field_room(rect, 0, 0), 26, &line);
    field(&picture, (tti_rect){214, 64, 40, 40}, "1234", 4, 0, 0, TTI_WRONG); /* too small */
    field(&picture, (tti_rect){274, 64, 120, 40}, "s\xCC\x8C \xE2\x86", 0, 0, 0, 0);
    tti_paint_small_button(&picture, (tti_rect){14, 118, 40, 40}, "-", TTI_PRESSED);
    tti_paint_small_button(&picture, (tti_rect){62, 118, 40, 40}, "+", TTI_FOCUSED);
    field(&picture, (tti_rect){214, 118, 180, 40}, "Only to read", 4, 0, 4,
          TTI_READ_ONLY | TTI_FOCUSED);
    line = (tti_edited){&tti_font_normal, "secret", 6, 0, 0, 6, 0};
    for (int i = 0; i < 3; i++) {
        static const int states[] = {TTI_REVEALED | TTI_FOCUSED, TTI_DISABLED, TTI_WRONG};
        rect = (tti_rect){14 + 134 * i, 172, 120, 40};
        tti_paint_field(&picture, rect, 0, states[i] | TTI_WITH_EYE);
        line.secret = i > 0;
        line.cursor = i > 0 ? -1 : 6;
        tti_paint_edited(&picture, tti_field_room(rect, 0, states[i] | TTI_WITH_EYE), rect.x + 12,
                         &line);
    }
    compare("text", &picture);
    tti_picture_free(&picture);
}

/* ---- Data ---- */

static void table_row(tti_picture *picture, tti_rect rect, const char *const *cells, int state)
{
    static const int starts[] = {0, 257, 419, 492, 692};

    tti_paint_row(picture, rect, "", state);
    for (int i = 0; i < 4; i++)
        tti_paint_text(picture,
                       (tti_rect){rect.x + starts[i] + 10, rect.y, starts[i + 1] - starts[i] - 20,
                                  rect.height},
                       &tti_font_normal, cells[i], i == 2 ? TTI_AT_RIGHT : TTI_AT_LEFT,
                       state & TTI_PRESSED ? TTI_PAPER : TTI_INK);
}

static void draw_data(void)
{
    static const char *const games[][4] = {
        {"\xC4\x84\xC5\xBEuol\xC5\xB3 giria", "DOSBox", "12", "Yesterday"},
        {"Night Freight", "Wine", "4", "3 November"},
        {"Snail Labyrinth", "native", "31", "Today"},
        {"The Dyed Dragon", "PS2", "0", "never"},
        {"\xC5\xBD" "em\xC4\x97s vartai", "Wine", "7", "12 June"}};
    static const char *const woods[] = {"Pine", "MDF", "Plywood", "Acrylic"};
    static const char *const lines[] = {"> $H", "ok", "> G38.2 Z-30 F100",
                                        "[PRB:212.400,148.050,-61.300:1]",
                                        "> doors_18mm_mdf.nc started", "Paused. Spindle still on"};
    tti_picture picture = {0};

    start(&picture, 1240, 640, 1);
    tti_paint_ground(&picture, (tti_rect){0, 0, 1240, 640});
    heading(&picture, "Data");

    tti_paint_panel(&picture, (tti_rect){16, 74, 724, 241}, "Table");
    tti_paint_heading(&picture, (tti_rect){18, 104, 257, 36}, "Game", TTI_AT_LEFT,
                      TTI_UPWARDS);
    tti_paint_heading(&picture, (tti_rect){275, 104, 162, 36}, "Runner", TTI_AT_LEFT, 0);
    tti_paint_heading(&picture, (tti_rect){437, 104, 73, 36}, "Hours", TTI_AT_RIGHT, 0);
    tti_paint_heading(&picture, (tti_rect){510, 104, 200, 36}, "Last played", TTI_AT_LEFT, 0);
    tti_fill(&picture, (tti_rect){18, 138, 692, 2}, TTI_INK);
    for (int i = 0; i < 5; i++)
        table_row(&picture, (tti_rect){18, 140 + i * 34, 692, 34}, games[i],
                  i == 2 ? TTI_CHOSEN | TTI_PRESSED : 0);
    tti_paint_scroll_bar(&picture, (tti_rect){708, 104, 28, 206}, (tti_scrolled){0, 170, 440, 0},
                         TTI_NOWHERE);

    tti_paint_panel(&picture, (tti_rect){755, 74, 469, 241}, "List");
    label(&picture, 771, 120, 200, "Has the focus");
    label(&picture, 997, 120, 200, "Focus elsewhere");
    for (int side = 0; side < 2; side++) {
        tti_rect list = {771 + side * 226, 148, 208, 148};
        if (side == 0)
            tti_paint_ring(&picture, list);
        tti_frame(&picture, list, TTI_BORDER, TTI_INK);
        for (int i = 0; i < 4; i++)
            tti_paint_row(&picture, (tti_rect){list.x + 2, list.y + 2 + i * 36, 204, 36}, woods[i],
                          i == 3   ? TTI_DISABLED
                          : i != 1 ? 0
                          : side   ? TTI_CHOSEN
                                   : TTI_CHOSEN | TTI_PRESSED);
    }

    tti_paint_panel(&picture, (tti_rect){16, 329, 724, 295}, "Log");
    for (int i = 0; i < 6; i++) {
        tti_edited line = {&tti_font_normal, lines[i], (int)strlen(lines[i]), 0, 0, -1, 0};
        tti_paint_edited(&picture, (tti_rect){32, 480 + i * 22, 660, 22}, 32, &line);
    }
    tti_paint_scroll_bar(&picture, (tti_rect){708, 359, 28, 260}, (tti_scrolled){1200, 260, 1460, 0},
                         TTI_NOWHERE);
    compare("sheet-data", &picture);
    tti_picture_free(&picture);
}

/* What the sheet above does not show, enlarged. */
static void draw_data_details(int scale)
{
    static const unsigned char bits[] = {0xFF, 0x01, 0x01, 0x01, 0x7D, 0x01, 0x45, 0x01,
                                         0x55, 0x01, 0x5D, 0x01, 0x41, 0x01, 0xFF, 0x01};
    static const char *const cells[] = {"Several, and the keyboard is here", "One", "2,50",
                                        "Cut, because it is too long for this"};
    tti_picture picture = {0};

    start(&picture, 720, 200, scale);
    tti_paint_heading(&picture, (tti_rect){10, 4, 140, 36}, "Hours", TTI_AT_RIGHT,
                      TTI_DOWNWARDS);
    tti_paint_heading(&picture, (tti_rect){160, 4, 90, 36}, "Much too long", TTI_AT_LEFT, 0);
    tti_paint_heading(&picture, (tti_rect){260, 4, 140, 36}, "Not pressable", TTI_AT_LEFT, 0);
    table_row(&picture, (tti_rect){10, 46, 692, 34}, cells,
              TTI_CHOSEN | TTI_PRESSED | TTI_FOCUSED);
    table_row(&picture, (tti_rect){10, 84, 692, 34}, cells, TTI_CHOSEN);
    table_row(&picture, (tti_rect){10, 122, 692, 34}, cells, TTI_DISABLED);
    tti_bits(&picture, 20 * scale, 170 * scale, bits, 2, 9, 8);
    tti_picture_clip(&picture, (tti_rect){61, 171, 6, 5});
    tti_bits(&picture, 60 * scale, 170 * scale, bits, 2, 9, 8); /* only inside of the clip */
    tti_picture_clip_all(&picture);
    compare("data", &picture);
    tti_picture_free(&picture);
}

/* ---- Asking ---- */

static void draw_asking_details(int scale)
{
    tti_picture picture = {0};
    tti_rect menu = {16, 12, 283, 171};

    start(&picture, 640, 230, scale);
    tti_paint_ground(&picture, (tti_rect){0, 0, 640, 230});
    tti_paint_menu(&picture, menu);
    tti_paint_menu_entry(&picture, (tti_rect){18, 14, 276, 40}, "Play", "Enter", TTI_TICK_ROOM, 0);
    tti_paint_menu_entry(&picture, (tti_rect){18, 54, 276, 40}, "Edit", "F2", TTI_TICK_ROOM,
                         TTI_PRESSED | TTI_CHOSEN);
    tti_paint_menu_line(&picture, (tti_rect){18, 94, 276, 2});
    tti_paint_menu_entry(&picture, (tti_rect){18, 96, 276, 40}, "Full screen", "F11",
                         TTI_TICK_ROOM, TTI_CHOSEN);
    tti_paint_menu_entry(&picture, (tti_rect){18, 136, 276, 40}, "Remove", "Del", TTI_TICK_ROOM,
                         TTI_DISABLED);

    tti_frame(&picture, (tti_rect){320, 12, 208, 112}, TTI_BORDER, TTI_INK);
    tti_paint_section(&picture, (tti_rect){322, 14, 204, 36}, "Places", 0);
    tti_paint_row(&picture, (tti_rect){322, 50, 204, 36}, "Home", TTI_CHOSEN);
    tti_paint_section(&picture, (tti_rect){322, 86, 204, 36}, "Mounted", 1);
    tti_paint_sign(&picture, (tti_rect){560, 12, 44, 44}, "!");
    tti_paint_help(&picture, (tti_rect){0, 196, 640, 34},
                   "Opens the chosen file. Nothing moves until you press Start.", "");
    compare("asking", &picture);
    tti_picture_free(&picture);
}

/* ---- Asking ---- */

static void draw_chooser(tti_picture *picture)
{
    static const char *const places[] = {"Places", "Home", "Desktop", "Documents", "jobs",
                                         "Mounted", "/", "/media/data"};
    static const char *const files[][3] = {{"[ .versions ]", "", "Today, 14:20"},
                                           {"[ archive ]", "", "2 October"},
                                           {"[ kitchen ]", "", "Yesterday"},
                                           {"doors_18mm_mdf.nc", "1,1 MB", "Today, 14:20"},
                                           {"edge_test.nc", "12 KB", "Today, 09:05"},
                                           {"skydelis.nc", "240 KB", "12 December"}};
    static const int starts[] = {0, 280, 377};
    static const int widths[] = {280, 97, 195};
    tti_rect list = {32, 174, 208, 292};
    tti_rect table = {254, 174, 604, 292};

    tti_paint_panel(picture, (tti_rect){16, 74, 861, 550}, "Open a file");
    button(picture, 32, 118, 48, "Up", 0);
    field(picture, (tti_rect){88, 120, 770, 40}, "/home/flavius/jobs/", -1, 0, 0, 0);
    tti_frame(picture, list, TTI_BORDER, TTI_INK);
    for (int i = 0; i < 8; i++) {
        tti_rect row = {list.x + 2, list.y + 2 + 36 * i, list.width - 4, 36};
        if (i == 0 || i == 5)
            tti_paint_section(picture, row, places[i], i > 0);
        else
            tti_paint_row(picture, row, places[i], i == 4 ? TTI_CHOSEN : 0);
    }
    tti_paint_ring(picture, table);
    tti_frame(picture, table, TTI_BORDER, TTI_INK);
    for (int i = 0; i < 3; i++)
        tti_paint_heading(picture, (tti_rect){table.x + 2 + starts[i], table.y + 2, widths[i], 36},
                          i == 0 ? "Name" : i == 1 ? "Size" : "Changed",
                          i == 1 ? TTI_AT_RIGHT : TTI_AT_LEFT, i == 0 ? TTI_UPWARDS : 0);
    tti_fill(picture, (tti_rect){table.x + 2, table.y + 36, 572, 2}, TTI_INK);
    for (int i = 0; i < 6; i++) {
        tti_rect row = {table.x + 2, table.y + 38 + 34 * i, 572, 34};
        tti_paint_row(picture, row, "", i == 3 ? TTI_CHOSEN | TTI_PRESSED : 0);
        for (int cell = 0; cell < 3; cell++)
            tti_paint_text(picture,
                           (tti_rect){row.x + starts[cell] + 10, row.y, widths[cell] - 20, 34},
                           &tti_font_normal, files[i][cell], cell == 1 ? TTI_AT_RIGHT : TTI_AT_LEFT,
                           i == 3 ? TTI_PAPER : TTI_INK);
    }
    tti_paint_scroll_bar(picture, (tti_rect){828, 176, 28, 288}, (tti_scrolled){0, 250, 620, 0},
                         TTI_NOWHERE);
    label(picture, 32, 487, 60, "Name");
    field(picture, (tti_rect){94, 476, 542, 40}, "doors_18mm_mdf.nc", -1, 0, 0, 0);
    tti_paint_dropdown(picture, (tti_rect){648, 476, 210, 40}, "G-code (*.nc)", 0);
    tti_paint_check(picture, (tti_rect){32, 532, 200, 36}, "Show hidden files", TTI_CHOSEN);
    button(picture, 694, 528, 87, "Cancel", 0);
    button(picture, 790, 528, 70, "Open", 0);
    tti_paint_help(picture, (tti_rect){18, 586, 855, 34},
                   "Help line: opens the chosen file. Nothing moves until you press Start.", "");
}

static void draw_asking(void)
{
    static const char copy[] = "doors_18mm_mdf (2)";
    tti_picture picture = {0};
    tti_rect menu = {891, 432, 282, 154};

    start(&picture, 1400, 640, 1);
    tti_paint_ground(&picture, (tti_rect){0, 0, 1400, 640});
    heading(&picture, "Asking");
    draw_chooser(&picture);

    tti_paint_panel(&picture, (tti_rect){891, 74, 493, 164}, "Message");
    tti_paint_sign(&picture, (tti_rect){907, 118, 44, 44}, "!");
    label(&picture, 967, 119, 400,
          "Save the changes to \"doors_18mm_mdf\" before closing? Otherwise the last 12 "
          "minutes are lost.");
    button(&picture, 1061, 174, 87, "Cancel", 0);
    button(&picture, 1157, 174, 127, "Do not save", 0);
    button(&picture, 1297, 174, 71, "Save", TTI_FOCUSED);

    tti_paint_panel(&picture, (tti_rect){891, 251, 493, 168}, "Name of the copy");
    field(&picture, (tti_rect){911, 299, 450, 40}, copy, (int)sizeof copy - 1, 0,
          (int)sizeof copy - 1, TTI_FOCUSED);
    button(&picture, 1217, 355, 87, "Cancel", 0);
    button(&picture, 1313, 355, 55, "OK", 0);

    tti_paint_menu(&picture, menu);
    tti_paint_menu_entry(&picture, (tti_rect){893, 434, 276, 36}, "Play", "Enter", 24, 0);
    tti_paint_menu_entry(&picture, (tti_rect){893, 470, 276, 36}, "Edit", "F2", 24, TTI_PRESSED);
    tti_paint_menu_line(&picture, (tti_rect){893, 506, 276, 2});
    tti_paint_menu_entry(&picture, (tti_rect){893, 508, 276, 36}, "Full screen", "F11", 24,
                         TTI_CHOSEN);
    tti_paint_menu_entry(&picture, (tti_rect){893, 544, 276, 36}, "Remove", "Del", 24,
                         TTI_DISABLED);
    compare("sheet-asking", &picture);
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
    draw_text();
    draw_data();
    draw_asking();
    for (int scale = 1; scale <= 3; scale++) {
        draw_structure_details(scale);
        draw_choices_details(scale);
        draw_text_details(scale);
        draw_data_details(scale);
        draw_asking_details(scale);
    }
    return CHECK_RESULT();
}
