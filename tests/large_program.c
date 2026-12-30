/* Measures a text area with a large text, from inside: what the user does is told to the
 * library, and the time runs until all of it is drawn and sent. Milliseconds.
 * Usage: large_program FILE. See tools/measure-large.sh */
#include "area.h"
#include "input.h"
#include "layout.h"
#include "look.h"
#include "twotone.h"
#include "window.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static tt_event event;
static int area;
static int window; /* its place */

static double now(void)
{
    struct timespec time;

    clock_gettime(CLOCK_MONOTONIC, &time);
    return (double)time.tv_sec * 1e3 + (double)time.tv_nsec / 1e6;
}

static tti_item *item(void) { return &tti_items[tti_item_find(area)]; }

static int is_drawn(void)
{
    const tti_window *w = &tti_windows[window];

    return w->changed.width <= 0 && !w->arrange;
}

/* As a program that also has other things to do. */
static void draw(void)
{
    do
        tt_wait(&event, 0);
    while (!is_drawn());
}

static void key(int symbol, int modifiers, const char *text)
{
    tti_key(window, TTI_KEY_DOWN, 50, symbol, modifiers, text, 0);
    tti_key(window, TTI_KEY_UP, 50, symbol, modifiers, "", 0);
}

/* What is usual and what is the longest of some times. On a busy computer, the longest often
 * only says that another program was running. */
enum { TIMES_MOST = 60 };

static int compare(const void *one, const void *other)
{
    double difference = *(const double *)one - *(const double *)other;

    return difference < 0 ? -1 : difference > 0;
}

static void say(double *took, int times)
{
    qsort(took, (size_t)times, sizeof *took, compare);
    if (times == 1)
        printf(" %.1f", took[0]);
    else
        printf(" %.1f/%.1f", took[times / 2], took[times - 1]);
}

static void press(int symbol, int modifiers, const char *text, int times)
{
    double took[TIMES_MOST];

    for (int i = 0; i < times; i++) {
        double start = now();
        key(symbol, modifiers, text);
        draw();
        took[i] = now() - start;
        nanosleep(&(struct timespec){0, 2000000}, NULL);
    }
    say(took, times);
}

static void scroll(int64_t by, int times)
{
    double took[TIMES_MOST];

    for (int i = 0; i < times; i++) {
        double start = now();
        tti_input_scroll_to(tti_item_find(area), item()->offset + by);
        draw();
        took[i] = now() - start;
    }
    say(took, times);
}

static void resize(void)
{
    enum { TIMES = 40 };
    double took[TIMES];

    for (int i = 0; i < TIMES; i++) {
        double start = now();
        tti_window_resized(window, 895 - 5 * i, 700, 1);
        draw();
        took[i] = now() - start;
    }
    say(took, TIMES);
}

static void click_in_middle(void)
{
    tti_rect rect = tti_layout_body(item());

    tti_input_scroll_to(tti_item_find(area), item()->content / 2);
    draw();
    tti_pointer(window, TTI_PRESS, rect.x + 200, rect.y + 100, 0);
    tti_pointer(window, TTI_RELEASE, rect.x + 200, rect.y + 100, 0);
    draw();
}

/* Own memory in MB, as Linux tells it. */
static double memory(void)
{
    char line[200];
    double kilobytes = 0;
    FILE *file = fopen("/proc/self/status", "r");

    while (file != NULL && fgets(line, sizeof line, file) != NULL)
        sscanf(line, "RssAnon: %lf", &kilobytes);
    if (file != NULL)
        fclose(file);
    return kilobytes * 1024 / 1e6;
}

int main(int count, char **arguments)
{
    int file = count == 2 ? open(arguments[1], O_RDONLY) : -1;
    int handle;
    double start;
    double seen = 0;

    if (file < 0 || tt_init(TT_API_1) != 0)
        return 1;
    handle = tt_window("Large", TT_COLOURS_2);
    area = tt_area(handle, "");
    if (getenv("NO_WRAP") != NULL)
        tt_set_wrap(area, 0);
    tt_set_size(handle, 900, 700);
    if (tt_show(handle) != 0)
        return 1;
    window = tti_window_find(handle);
    while (tt_wait(&event, 200) > 0)
        ;
    tt_set_focus(area);
    draw();
    start = now();
    if (tt_read_text(area, file) != 0)
        return 1;
    do {
        event.type = 0;
        if (tt_wait(&event, 0) < 0)
            return 1;
        if (seen <= 0 && item()->field->editor.text.length > 0 && is_drawn())
            seen = now() - start;
    } while (event.type != TT_EVENT_LOADED);
    draw();
    seen = seen <= 0 ? now() - start : seen;
    printf("%.1f %.0f", seen, now() - start);
    if (event.value != 0) {
        printf(" error %d\n", (int)event.value);
        return 1;
    }
    press(TT_KEY_END, TT_CTRL, "", 1);
    press('a', 0, "a", 30);
    key(TT_KEY_HOME, TT_CTRL, "");
    draw();
    press('a', 0, "a", 30);
    click_in_middle();
    press('a', 0, "a", 30);
    scroll(3 * TTI_AREA_LINE, 60);
    /* On Wayland, a size that the server has not asked for makes it wait. */
    if (getenv("WAYLAND_DISPLAY") == NULL)
        resize();
    else
        printf(" -");
    start = now();
    while (item()->field->breaks.unknown > 0)
        tt_wait(&event, 0);
    printf(" %.0f", now() - start);
    key('a', TT_CTRL, "");
    draw();
    press('x', TT_CTRL, "", 1);
    press('v', TT_CTRL, "", 1);
    printf(" %.1f\n", memory());
    tt_quit();
    return 0;
}
