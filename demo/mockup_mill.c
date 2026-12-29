/* A mock-up: the main screen of a program that runs a milling machine. It only looks;
 * nothing moves. It shows that the parts are enough for a screen that is watched and
 * touched, also on 640 x 480: there the picture and the console make room. */
#include "twotone.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The sheet of wood, in millimetres. */
enum { WOOD_WIDTH = 1250, WOOD_HEIGHT = 706 };

static struct {
    int window, quit, picture, stop, log;
} mill;

/* ---- The picture ---- */

typedef struct {
    unsigned char *bits;
    int width, height, stride;
    int scale; /* pixels for 1000 millimetres */
} drawing;

static void dot(drawing *d, int x, int y)
{
    if (x >= 0 && y >= 0 && x < d->width && y < d->height)
        d->bits[y * d->stride + x / 8] |= (unsigned char)(0x80 >> x % 8);
}

/* From one point to another, in millimetres. thick is in pixels; every so many pixels are
 * drawn, so 6 makes dots. */
static void line(drawing *d, const int *from, const int *to, int thick, int every)
{
    int x = from[0] * d->scale / 1000;
    int y = from[1] * d->scale / 1000;
    int across = to[0] * d->scale / 1000 - x;
    int down = to[1] * d->scale / 1000 - y;
    int steps = abs(across) > abs(down) ? abs(across) : abs(down);

    for (int i = 0; i <= steps; i += every)
        for (int side = 0; side < thick * thick; side++)
            dot(d, x + (steps > 0 ? across * i / steps : 0) + side % thick,
                y + (steps > 0 ? down * i / steps : 0) + side / thick);
}

static void box(drawing *d, int x, int y, int width, int height, int thick)
{
    int corners[5][2] = {{x, y}, {x + width, y}, {x + width, y + height}, {x, y + height}, {x, y}};

    for (int i = 0; i < 4; i++)
        line(d, corners[i], corners[i + 1], thick, 1);
}

/* A door with an arch. The part after `cut` corners is still to be cut. */
static void door(drawing *d, int x, int y, int cut)
{
    static const int corners[][2] = {{0, 500}, {0, 90},   {40, 70},  {80, 20},  {125, 0},
                                     {170, 20}, {210, 70}, {250, 90}, {250, 500}, {0, 500}};

    for (int i = 0; i < 9; i++) {
        int from[2] = {x + corners[i][0], y + corners[i][1]};
        int to[2] = {x + corners[i + 1][0], y + corners[i + 1][1]};
        line(d, from, to, i < cut ? 3 : 1, 1);
    }
}

static void draw_wood(void)
{
    static const int way[][2] = {{0, 706}, {310, 600}, {760, 600}, {1100, 300}, {1100, 200}};
    drawing d = {0};

    if (tt_picture_size(mill.picture, &d.width, &d.height) != 0 || d.width < 8 || d.height < 8)
        return;
    d.stride = (d.width + 7) / 8;
    d.bits = calloc((size_t)d.height, (size_t)d.stride);
    if (d.bits == NULL)
        return;
    d.scale = (d.width - 4) * 1000 / WOOD_WIDTH;
    if (d.scale > (d.height - 4) * 1000 / WOOD_HEIGHT)
        d.scale = (d.height - 4) * 1000 / WOOD_HEIGHT;
    box(&d, 0, 0, WOOD_WIDTH, WOOD_HEIGHT, 2);
    for (int i = 0; i < 2; i++) {
        box(&d, 40 + 410 * i, 40, 370, 626, 1);
        door(&d, 100 + 410 * i, 100, i == 0 ? 9 : 6);
    }
    box(&d, 870, 360, 110, 300, 1);
    for (int i = 0; i < 3; i++)
        box(&d, 905, 390 + 90 * i, 40, 40, 1);
    box(&d, 1010, 360, 210, 300, 1);
    box(&d, 900, 60, 280, 250, 1);
    for (int i = 0; i < 4; i++)
        line(&d, way[i], way[i + 1], 1, 6);
    tt_set_picture(mill.picture, TT_PICTURE_BITS, d.width, d.height, d.stride, d.bits);
    free(d.bits);
}

/* ---- The panels ---- */

/* A row over the whole grid, that goes away on a small screen. The menus have the same. */
static int extra_row(int grid, int columns, int inside)
{
    int row = tt_grid(grid, inside);

    tt_span(row, columns, 1);
    tt_weight(row, 1, 0);
    tt_set_optional(row, 1);
    return row;
}

static void position_panel(int parent)
{
    static const char *const axes[][3] = {
        {"X", "733.000", "Zero X"}, {"Y", "217.873", "Zero Y"}, {"Z", "-19.500", "Zero Z"}};
    int panel = tt_panel(parent, "Position");
    int grid = tt_grid(panel, 3);
    int row;

    tt_weight(panel, 1, 0);
    for (int i = 0; i < 3; i++) {
        int zero;
        tt_weight(tt_label(grid, axes[i][0]), 0, 0);
        tt_weight(tt_display(grid, axes[i][1]), 1, 0);
        zero = tt_button(grid, axes[i][2]);
        tt_set_enabled(zero, 0);
        tt_set_optional(zero, 1);
    }
    row = extra_row(grid, 3, 2);
    tt_set_enabled(tt_button(row, "Home"), 0);
    tt_set_enabled(tt_button(row, "Probe Z"), 0);
}

static void jog_panel(int parent)
{
    static const char *const keys[] = {"", "Y+", "Z+", "X-", "", "X+", "", "Y-", "Z-"};
    static const char *const steps[] = {"0.1", "1", "10", "100"};
    int panel = tt_panel(parent, "Jog");
    int grid = tt_grid(panel, 3);
    int step;

    for (int i = 0; i < 9; i++) {
        int key = keys[i][0] == '\0' ? tt_label(grid, "") : tt_button(grid, keys[i]);
        tt_weight(key, 1, 0);
        if (keys[i][0] != '\0')
            tt_set_enabled(key, 0);
    }
    grid = extra_row(grid, 3, 1);
    tt_label(grid, "Step, mm");
    step = tt_options(grid, 4);
    for (int i = 0; i < 4; i++)
        tt_add(step, steps[i]);
    tt_set_value(step, 2);
}

static void job_panel(int parent)
{
    int panel = tt_panel(parent, "Job");
    int all = tt_grid(panel, 1);
    int row = tt_grid(all, 3);
    int progress = tt_progress(row);

    tt_span(panel, 3, 1);
    tt_weight(row, 1, 0);
    tt_weight(progress, 1, 0);
    tt_set_value(progress, 43);
    tt_label(row, "43%");
    tt_label(row, "3:49 left");
    row = tt_grid(all, 4);
    tt_set_enabled(tt_button(row, "Resume"), 0);
    tt_button(row, "Pause");
    tt_button(row, "Pause and lift");
    mill.stop = tt_button(row, "Stop");
    tt_set_stop(mill.stop, 1);
    row = extra_row(all, 1, 4);
    for (int i = 0; i < 2; i++) {
        int speed;
        tt_weight(tt_label(row, i == 0 ? "Feed, %" : "Spindle, %"), 0, 0);
        speed = tt_number(row, 0);
        tt_weight(speed, 1, 0);
        tt_set_range(speed, 10, 200, 10);
        tt_set_value(speed, 100);
    }
}

static void menus(void)
{
    static const char *const works[] = {"Home", "Probe Z", "Zero X", "Zero Y", "Zero Z"};
    static const char *const speeds[] = {"Feed +10%", "Feed -10%", "Spindle +10%", "Spindle -10%"};
    static const char *const steps[] = {"Step 0.1 mm", "Step 1 mm", "Step 10 mm", "Step 100 mm"};
    int menu = tt_menu(mill.window, "File");

    tt_menu_item(menu, "Open");
    tt_line(menu);
    mill.quit = tt_menu_item(menu, "Quit");
    tt_set_key(mill.quit, 'q', TT_CTRL);
    menu = tt_menu(mill.window, "Machine");
    for (int i = 0; i < 5; i++)
        tt_set_enabled(tt_menu_item(menu, works[i]), 0); /* while the job runs */
    tt_line(menu);
    for (int i = 0; i < 4; i++)
        tt_menu_item(menu, speeds[i]);
    menu = tt_menu(mill.window, "Jog");
    for (int i = 0; i < 4; i++)
        tt_set_value(tt_check(menu, steps[i]), i == 2);
}

static int run(void)
{
    static const char *const lines[] = {"> $H", "ok", "> G38.2 Z-30 F100",
                                        "[PRB:212.400,148.050,-61.300:1]",
                                        "> doors_18mm_mdf.nc started"};
    tt_event event;
    int grid;
    int panel;
    int result;

    mill.window = tt_window("Mill (Mock-up)", TT_COLOURS_2);
    menus();
    grid = tt_grid(mill.window, 3);
    tt_weight(grid, 0, 1);
    panel = tt_panel(grid, "doors_18mm_mdf.nc");
    tt_span(panel, 1, 2);
    tt_weight(panel, 3, 1);
    tt_set_optional(panel, 1);
    mill.picture = tt_picture(panel);
    tt_set_size(mill.picture, 420, 260);
    tt_weight(mill.picture, 0, 1);
    tt_label(panel, "Thick: cut. Thin: still to cut. Dots: moves in the air.");
    position_panel(grid);
    jog_panel(grid);
    panel = tt_panel(grid, "Console");
    tt_span(panel, 2, 1);
    tt_weight(panel, 0, 1);
    tt_set_optional(panel, 1);
    mill.log = tt_log(panel, 500);
    for (int i = 0; i < 5; i++)
        tt_add(mill.log, lines[i]);
    job_panel(grid);
    result = tt_show(mill.window);
    while (result >= 0 && (result = tt_wait(&event, -1)) >= 0) {
        if (event.type == TT_EVENT_CLOSE ||
            (event.type == TT_EVENT_PRESS && event.item == mill.quit))
            return 0;
        if (event.type == TT_EVENT_SIZE)
            draw_wood();
        else if (event.type == TT_EVENT_PRESS && event.item == mill.stop)
            tt_add(mill.log, "Stop was pressed");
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
