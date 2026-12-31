#include "print_window.h"
#include "input.h"
#include "item.h"
#include "menu.h"
#include "window.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char LOOKING[] = "Looking for printers...";
static const char SAVE_AS[] = "Save as PDF file...";

/* What is written on when no printer says anything else, and what stays white around it. */
static const tti_paper usual_paper = {.label = "A4", .width = 210000, .height = 297000};
static const int usual_margins[TTI_EDGES] = {[TTI_EDGE_LEFT] = 20000, [TTI_EDGE_RIGHT] = 10000,
                                             [TTI_EDGE_ABOVE] = 15000, [TTI_EDGE_BELOW] = 15000};

struct tti_print_window {
    int dialog; /* a handle, as all these */
    int printer, state, line, go, cancel;
    tti_print_preview preview;
    int pages;     /* of the program, or TTI_PRINT_NOT_SAID and so on */
    int is_ready;  /* the button "Print" */
    int was_ready; /* it could begin, at least once */
    int is_busy;   /* the pages are being made */
    int is_handed; /* the printer has them */

    tti_printers *printers;
    int is_listed;      /* these are all */
    char *no_printers;  /* why there are none, or NULL */
    int is_users;       /* the user has chosen, so we do not any more */
    int is_file;        /* the last entry of the list */
    char *chosen;       /* the name of the printer, or NULL */
    char *label;        /* and what people call it */
    int is_known;       /* and what it can do */
    int is_answered;    /* or why that is not known */
    tti_paper paper;    /* its texts belong to the printers, or to nobody */
    tti_sheets sheets;
};

int tti_print_window_dialog(const tti_print_window *window) { return window->dialog; }

int tti_print_window_is_file(const tti_print_window *window) { return window->is_file; }

const tti_sheets *tti_print_window_sheets(const tti_print_window *window)
{
    return &window->sheets;
}

int tti_print_window_wants_selection(const tti_print_window *window)
{
    (void)window;
    return 0;
}

tti_print_preview *tti_print_window_preview(tti_print_window *window) { return &window->preview; }

int tti_print_window_knows_paper(const tti_print_window *window)
{
    return window->is_file || window->is_known;
}

const char *tti_print_window_words(const tti_print_window *window)
{
    return window->is_handed ? window->label : tti_printers_words(window->printers);
}

/* ---- The texts ---- */

/* Such as "media-empty-error,toner-low-warning". */
static void add_reasons(char *text, size_t size, const char *reasons)
{
    static const char *const ends[] = {"-error", "-warning", "-report"};
    size_t length = strlen(text);

    if (reasons == NULL || *reasons == '\0' || strcmp(reasons, "none") == 0)
        return;
    snprintf(text + length, size - length, ": ");
    while (*reasons != '\0') {
        size_t word = strcspn(reasons, ",");
        size_t shown = word;
        for (size_t i = 0; i < sizeof ends / sizeof *ends; i++)
            if (word > strlen(ends[i]) &&
                strncmp(reasons + word - strlen(ends[i]), ends[i], strlen(ends[i])) == 0)
                shown = word - strlen(ends[i]);
        length = strlen(text);
        snprintf(text + length, size - length, "%.*s%s", (int)shown, reasons,
                 reasons[word] == ',' ? ", " : "");
        for (char *c = text + length; *c != '\0'; c++)
            if (*c == '-')
                *c = ' ';
        reasons += word + (reasons[word] == ',');
    }
    tti_text_repair(text); /* it can be cut off in the middle of a letter */
}

static void describe_printer(const tti_abilities *now, char *text, size_t size)
{
    size_t length;

    snprintf(text, size, "%s", now->state == 3   ? "Ready"
                               : now->state == 4 ? "Printing"
                               : now->state == 5 ? "Stopped"
                                                 : "State not known");
    add_reasons(text, size, now->reasons);
    length = strlen(text);
    if (!now->takes_jobs)
        snprintf(text + length, size - length, ". It takes no jobs now.");
    else if (now->waiting == 0)
        snprintf(text + length, size - length, ". Nothing is waiting.");
    else
        snprintf(text + length, size - length, ". %d job%s waiting.", now->waiting,
                 now->waiting == 1 ? " is" : "s are");
}

static void show_state(tti_print_window *window)
{
    char text[500];

    if (window->is_file)
        snprintf(text, sizeof text, "%s", window->no_printers == NULL ? "" : window->no_printers);
    else if (window->chosen == NULL)
        snprintf(text, sizeof text, "%s", LOOKING);
    else if (window->is_known)
        describe_printer(tti_printers_abilities(window->printers), text, sizeof text);
    else
        snprintf(text, sizeof text, "%s",
                 window->is_answered ? tti_printers_words(window->printers)
                                     : "Asking the printer...");
    tt_set_text(window->state, text);
}

/* What will happen, and whether it can begin. */
static void show_line(tti_print_window *window)
{
    char text[400];
    int is_ready = window->is_file ||
                   (window->is_known && tti_printers_abilities(window->printers)->takes_jobs);
    int has_pages = window->pages > 0 || window->pages == TTI_PRINT_NOT_KNOWN;

    if (window->pages == TTI_PRINT_NOT_SAID)
        snprintf(text, sizeof text, "Counting the pages");
    else if (window->pages == TTI_PRINT_NOT_KNOWN)
        snprintf(text, sizeof text, "On %s. How many pages it will be is not known yet",
                 window->paper.label);
    else
        snprintf(text, sizeof text, "%d page%s of %s", window->pages,
                 window->pages == 1 ? "" : "s", window->paper.label);
    tt_set_text(window->line, text);
    tt_set_text(window->go, window->is_file ? "Save..." : "Print");
    window->is_ready = is_ready && has_pages;
    tt_set_enabled(window->go, window->is_ready);
    if (window->is_ready && !window->was_ready) {
        window->was_ready = 1;
        /* That is where the keyboard belongs, but until now it could not be there. */
        if (tti_input_has_focus(tti_item_find(window->cancel)))
            tt_set_focus(window->go);
    }
}

/* ---- The pages on the paper ---- */

static void show_preview(tti_print_window *window)
{
    tti_preview_set(&window->preview, &window->sheets, window->pages);
}

static void set_paper(tti_print_window *window, const tti_paper *paper)
{
    tti_sheets *sheets = &window->sheets;

    window->paper = *paper;
    sheets->paper_width = paper->width;
    sheets->paper_height = paper->height;
    sheets->needs[TTI_EDGE_LEFT] = paper->left;
    sheets->needs[TTI_EDGE_RIGHT] = paper->right;
    sheets->needs[TTI_EDGE_ABOVE] = paper->above;
    sheets->needs[TTI_EDGE_BELOW] = paper->below;
    for (int edge = 0; edge < TTI_EDGES; edge++) {
        int least = tti_sheets_margin_least(sheets, edge);
        sheets->margins[edge] = least > usual_margins[edge] ? least : usual_margins[edge];
    }
}

static void begin_sheets(tti_print_window *window)
{
    window->sheets.a_side = 1;
    window->sheets.percent = 100;
    tti_ranges_all(&window->sheets.pages);
    set_paper(window, &usual_paper);
}

void tti_print_window_count(tti_print_window *window, int count, int current)
{
    (void)current;
    window->pages = count;
    if (window->is_busy)
        return;
    show_line(window);
    show_preview(window);
}

void tti_print_window_say(tti_print_window *window, const char *text)
{
    window->is_busy = 1;
    tt_set_enabled(window->go, 0);
    tt_set_enabled(window->printer, 0);
    tti_preview_enable(&window->preview, 0);
    tt_set_text(window->line, text);
}

/* ---- The printers ---- */

/* Its number, or -1. */
static int number_of(const tti_print_window *window)
{
    int count;
    const tti_printer *all = tti_printers_all(window->printers, &count);

    for (int i = 0; window->chosen != NULL && i < count; i++)
        if (strcmp(all[i].name, window->chosen) == 0)
            return i;
    return -1;
}

/* All entries again, because a new printer comes before the last one. */
static void show_list(tti_print_window *window)
{
    int count;
    const tti_printer *all = tti_printers_all(window->printers, &count);

    tt_clear(window->printer);
    for (int i = 0; i < count; i++)
        tt_add(window->printer, all[i].label);
    tt_add(window->printer, SAVE_AS);
    tt_set_value(window->printer, window->is_file ? count : number_of(window));
}

/* A printer without a size of its own to begin with gets A4, if it has that. */
static const tti_paper *paper_of(const tti_abilities *now)
{
    if (now->usual_paper >= 0)
        return &now->papers[now->usual_paper];
    for (int i = 0; i < now->paper_count; i++)
        if (now->papers[i].width == usual_paper.width &&
            now->papers[i].height == usual_paper.height)
            return &now->papers[i];
    return now->paper_count > 0 ? &now->papers[0] : &usual_paper;
}

static void forget_chosen(tti_print_window *window)
{
    free(window->chosen);
    free(window->label);
    window->chosen = window->label = NULL;
}

static void choose_file(tti_print_window *window)
{
    tti_printers_forget(window->printers);
    forget_chosen(window);
    window->is_file = 1;
    window->is_known = window->is_answered = 0;
    set_paper(window, &usual_paper);
}

static void choose_printer(tti_print_window *window, int number)
{
    int count;
    const tti_printer *all = tti_printers_all(window->printers, &count);

    tti_printers_forget(window->printers);
    /* The paper of the old one goes away with its answer. */
    set_paper(window, &usual_paper);
    forget_chosen(window);
    window->chosen = tti_text_copy(all[number].name);
    window->label = tti_text_copy(all[number].label);
    window->is_file = 0;
    window->is_known = 0;
    window->is_answered = window->chosen == NULL || window->label == NULL ||
                          tti_printers_about(window->printers, window->chosen) != 0;
}

/* The one that the user usually takes, as soon as it is found. If there is none, the first. */
static void choose_for_user(tti_print_window *window)
{
    int count;
    int usual = tti_printers_usual(window->printers);

    if (window->is_users)
        return;
    tti_printers_all(window->printers, &count);
    if (usual >= 0 || (window->is_listed && count > 0)) {
        window->is_users = 1; /* once */
        choose_printer(window, usual >= 0 ? usual : 0);
    } else if (window->is_listed) {
        choose_file(window);
    }
}

static void end_of_list(tti_print_window *window, const char *fault)
{
    int count;

    window->is_listed = 1;
    tti_printers_all(window->printers, &count);
    if (count == 0 || fault != NULL) {
        free(window->no_printers);
        window->no_printers = tti_text_copy(fault != NULL ? fault : "There is no printer.");
    }
    choose_for_user(window);
}

static int take_news(tti_print_window *window, int news)
{
    switch (news) {
    case TTI_PRINTERS_FOUND: choose_for_user(window); break;
    case TTI_PRINTERS_LISTED: end_of_list(window, NULL); break;
    case TTI_PRINTERS_NO_LIST: end_of_list(window, tti_printers_words(window->printers)); break;
    case TTI_PRINTERS_KNOWN:
        window->is_known = window->is_answered = 1;
        set_paper(window, paper_of(tti_printers_abilities(window->printers)));
        break;
    case TTI_PRINTERS_NOT_KNOWN: window->is_answered = 1; break;
    case TTI_PRINTERS_PRINTED: window->is_handed = 1; return TTI_PRINT_HANDED;
    case TTI_PRINTERS_NOT_PRINTED: return TTI_PRINT_FAILED;
    }
    return TTI_PRINT_NOTHING;
}

int tti_print_window_news(tti_print_window *window)
{
    int news;
    int result = TTI_PRINT_NOTHING;
    int is_changed = 0;

    /* The list does not change under the hands of the user, who is choosing one just now. */
    if (tti_menu_window_of(tti_item_find(window->printer)) >= 0)
        return TTI_PRINT_NOTHING;
    while (result == TTI_PRINT_NOTHING &&
           (news = tti_printers_news(window->printers)) != TTI_PRINTERS_NOTHING) {
        result = take_news(window, news);
        is_changed = 1;
    }
    if (is_changed && !window->is_busy) {
        show_list(window);
        show_state(window);
        show_line(window);
        show_preview(window);
    }
    return result;
}

int tti_print_window_event(tti_print_window *window, const tt_event *event, int is_choosing)
{
    int value;

    if (event->type == TT_EVENT_CLOSE ||
        (event->type == TT_EVENT_PRESS && event->item == window->cancel))
        return TTI_PRINT_CANCEL;
    if (!is_choosing) {
        if (event->type == TT_EVENT_CHANGE && event->item == window->printer)
            show_list(window); /* it has moved already, but another one was chosen */
        return TTI_PRINT_NOTHING;
    }
    if (event->type == TT_EVENT_PRESS && event->item == window->go)
        return window->is_ready ? TTI_PRINT_GO : TTI_PRINT_NOTHING; /* it was, a moment ago */
    tti_preview_event(&window->preview, event);
    if (event->type != TT_EVENT_CHANGE || event->item != window->printer ||
        tt_value(window->printer, &value) != 0)
        return TTI_PRINT_NOTHING;
    window->is_users = 1;
    if (value == tt_count(window->printer) - 1)
        choose_file(window);
    else
        choose_printer(window, value);
    show_state(window);
    show_line(window);
    show_preview(window);
    return TTI_PRINT_NOTHING;
}

int tti_print_window_hand_over(tti_print_window *window, const char *title)
{
    const tti_setting settings[] = {{"media", window->paper.name}};

    return tti_printers_print(window->printers, window->chosen, *title == '\0' ? "Document" : title,
                              settings, window->paper.name == NULL ? 0 : 1);
}

/* ---- */

/* The printer, the list of them, and how it is. */
static int add_items(tti_print_window *window)
{
    enum { WIDTH = 300, LIST = 340 };
    int grid = tt_grid(window->dialog, 3);
    int space;
    int error;

    tt_label(grid, "Printer");
    window->printer = tt_dropdown(grid);
    window->state = tt_label(grid, LOOKING);
    tt_set_size(window->printer, LIST, 0);
    tt_set_size(window->state, WIDTH, 0);
    tt_weight(window->printer, 1, 0); /* so the columns beside it are no wider than they must */
    grid = tt_grid(window->dialog, 1);
    tt_weight(grid, 0, 1);
    error = tti_preview_make(&window->preview, grid);
    if (error < 0)
        return error;
    grid = tt_grid(window->dialog, 3);
    space = tt_label(grid, "");
    tt_weight(space, 1, 0);
    window->cancel = tt_button(grid, "Cancel");
    window->go = tt_button(grid, "Print");
    tt_line(window->dialog);
    window->line = tt_label(window->dialog, "");
    tt_set_key(window->go, TT_KEY_ENTER, 0);
    /* If the last one is there, all are. */
    return window->line < 0 || window->go < 0 || window->printer < 0 ? TT_ERROR_MEMORY
                                                                     : tt_set_focus(window->cancel);
}

int tti_print_window_open(tti_print_window **made, int owner, const char *name, int pdf)
{
    tti_print_window *window = calloc(1, sizeof *window);
    char title[TTI_TITLE_MOST + 20];
    int error;

    if (window == NULL)
        return TT_ERROR_MEMORY;
    snprintf(title, sizeof title, "Print \"%s\"", name);
    if (strlen(title) > TTI_TITLE_MOST) /* the name is long enough to know what it is */
        snprintf(title, sizeof title, "Print");
    window->pages = TTI_PRINT_NOT_SAID;
    begin_sheets(window);
    window->dialog = error = tt_dialog(owner, title);
    if (error >= 0)
        error = add_items(window);
    if (error >= 0) {
        window->printers = tti_printers_start(pdf);
        error = window->printers == NULL ? TT_ERROR_MEMORY : 0;
    }
    if (error >= 0) {
        show_list(window);
        show_line(window);
        show_preview(window);
        error = tt_show(window->dialog);
    }
    if (error < 0) {
        if (window->dialog > 0)
            tt_close(window->dialog);
        tti_print_window_free(window);
        return error;
    }
    *made = window;
    return 0;
}

void tti_print_window_free(tti_print_window *window)
{
    tti_printers_stop(window->printers);
    tti_preview_free(&window->preview);
    free(window->no_printers);
    forget_chosen(window);
    free(window);
}
