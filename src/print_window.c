#include "print_window.h"
#include "input.h"
#include "item.h"
#include "menu.h"
#include "print_job.h"
#include "print_memory.h"
#include "print_tabs.h"
#include "window.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char LOOKING[] = "Looking for printers...";
static const char ASKING[] = "Asking the printer...";
static const char SAVE_AS[] = "Save as PDF file...";

struct tti_print_window {
    int dialog; /* a handle, as all these */
    int printer, state, pages, line, remember, go, cancel;
    tti_print_tabs tabs;
    tti_print_job job;
    tti_print_preview preview;
    int count;         /* of the pages, or TTI_PRINT_NOT_SAID and so on */
    int current;       /* the one that the user sees in the program, or 0 */
    int has_selection; /* the program can print only that */
    int is_ready;      /* it can begin at once */
    int is_waited_for; /* "Print" was pressed, and it begins as soon as it is ready */
    time_t pressed;    /* when that was: "at 22:30" means the next one after it */
    int was_ready;     /* it could begin, at least once */
    int is_busy;       /* the pages are being made */
    int is_handed;     /* the printer has them */

    tti_wishes wishes;
    tti_sheets sheets;   /* what follows from them */
    int are_pages_wrong; /* what the user has written there: why */
    char why[200];
    char *recalled;    /* the wishes as the user found them, as text, or NULL if nobody knows */
    int must_remember; /* for all programs, and not only until this one ends */
    char not_remembered[200]; /* why that cannot be, or "" */

    tti_printers *printers;
    int is_listed;     /* these are all */
    char *no_printers; /* why there are none, or NULL */
    int is_users;      /* the user has chosen, so we do not any more */
    int is_file;       /* the last entry of the list */
    char *chosen;      /* the name of the printer, or NULL */
    char *label;       /* and what people call it */
    int is_known;      /* and what it can do */
    int is_answered;   /* or why that is not known */
    int is_checking;   /* whether the settings go together */
    char *checked;     /* the settings of that question, or NULL */
};

int tti_print_window_dialog(const tti_print_window *window) { return window->dialog; }

int tti_print_window_is_file(const tti_print_window *window) { return window->is_file; }

const tti_sheets *tti_print_window_sheets(const tti_print_window *window)
{
    return &window->sheets;
}

int tti_print_window_wants_selection(const tti_print_window *window)
{
    return window->has_selection && window->wishes.what == TTI_WHAT_SELECTION;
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

/* NULL: a PDF file, or nobody knows yet. */
static const tti_abilities *abilities_of(const tti_print_window *window)
{
    return window->is_known ? tti_printers_abilities(window->printers) : NULL;
}

static tti_print_facts facts_of(tti_print_window *window)
{
    return (tti_print_facts){.wishes = &window->wishes,
                             .now = abilities_of(window),
                             .sheets = &window->sheets,
                             .count = window->count,
                             .current = window->current,
                             .has_selection = window->has_selection,
                             .are_pages_wrong = window->are_pages_wrong};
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

enum { ENDING = 60 }; /* bytes for the last sentence, however long the names before it are */

static void describe_printer(const tti_abilities *now, char *text, size_t size)
{
    size_t length;

    snprintf(text, size, "%s", now->state == 3   ? "Ready"
                               : now->state == 4 ? "Printing"
                               : now->state == 5 ? "Stopped"
                                                 : "State not known");
    add_reasons(text, size - ENDING, now->reasons);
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
                                     : ASKING);
    tt_set_text(window->state, text);
}

/* "Paper and Tray exclude each other. Change one of them." */
static void say_conflicts(const tti_print_window *window, char *text, size_t size)
{
    int count;
    char *const *keys = tti_printers_conflicts(window->printers, &count);

    *text = '\0';
    for (int i = 0; i < count; i++) {
        const tti_option *option = tti_option_of(abilities_of(window), keys[i]);
        size_t length = strlen(text);
        snprintf(text + length, size - ENDING - length, "%s%s",
                 i == 0           ? ""
                 : i == count - 1 ? " and "
                                  : ", ",
                 tti_print_name_of(keys[i], option == NULL ? NULL : option->label));
    }
    tti_text_repair(text); /* it can be cut off in the middle of a letter */
    snprintf(text + strlen(text), size - strlen(text), "%s",
             count == 1 ? " does not go together with the rest. Change it."
                        : " exclude each other. Change one of them.");
}

static int has_conflicts(const tti_print_window *window)
{
    int count;

    tti_printers_conflicts(window->printers, &count);
    return window->is_known && !window->is_checking && count > 0;
}

/* Why it cannot begin like this, or what will happen. */
static int say_what_happens(const tti_print_window *window, char *text, size_t size)
{
    const tti_abilities *now = abilities_of(window);

    if (window->are_pages_wrong)
        snprintf(text, size, "%s", window->why);
    else if (window->count == TTI_PRINT_NOT_SAID)
        snprintf(text, size, "Counting the pages");
    else if (tti_wishes_time_is_wrong(&window->wishes, now))
        snprintf(text, size, "The time to print is no time, such as 22:30.");
    else if (has_conflicts(window))
        say_conflicts(window, text, size);
    else {
        tti_wishes_say(&window->wishes, now, &window->sheets, window->count, text, size);
        return window->count < 0 || tti_sheets_pages(&window->sheets, window->count) > 0;
    }
    return 0;
}

/* While the printer looks at the settings, which takes no time worth mentioning, the button stays
 * as it is: it should not blink after every change, and a click must not be lost. */
static void show_line(tti_print_window *window)
{
    char text[600];
    int is_possible = say_what_happens(window, text, sizeof text);

    is_possible = is_possible && (window->is_file || (window->is_known &&
                                                      abilities_of(window)->takes_jobs));
    if (is_possible && window->is_checking && window->is_waited_for)
        snprintf(text, sizeof text, "%s", ASKING);
    else if (is_possible && *window->not_remembered != '\0')
        snprintf(text, sizeof text, "%s", window->not_remembered);
    tt_set_text(window->line, text);
    tt_set_text(window->remember, window->is_file ? "Remember all this for PDF files"
                                                  : "Remember all this for this printer");
    tt_set_text(window->go, window->is_file ? "Save..." : "Print");
    window->is_ready = is_possible && !window->is_checking;
    if (!is_possible && window->count != TTI_PRINT_NOT_SAID)
        window->is_waited_for = 0; /* there is something to be changed first */
    tt_set_enabled(window->go, is_possible);
    if (window->is_ready && !window->was_ready) {
        window->was_ready = 1;
        /* That is where the keyboard belongs, but until now it could not be there. */
        if (tti_input_has_focus(tti_item_find(window->cancel)))
            tt_set_focus(window->go);
    }
}

/* ---- What the user wants ---- */

/* Such as "media=iso_a4_210x297mm sides=one-sided ", to see whether something has changed. */
static char *write_settings(const tti_job_settings *settings)
{
    size_t size = 1;
    char *text;
    char *end;

    for (int i = 0; i < settings->count; i++)
        size += strlen(settings->all[i].key) + strlen(settings->all[i].value) + 2;
    end = text = malloc(size);
    if (text == NULL)
        return NULL;
    *end = '\0';
    for (int i = 0; i < settings->count; i++)
        end += snprintf(end, size - (size_t)(end - text), "%s=%s ", settings->all[i].key,
                        settings->all[i].value);
    return text;
}

static void forget_check(tti_print_window *window)
{
    free(window->checked);
    window->checked = NULL;
    window->is_checking = 0;
}

/* Only the printer knows whether its settings go together. One question at a time: if something
 * changes meanwhile, the next one comes after the answer. */
static void check_settings(tti_print_window *window)
{
    const tti_abilities *now = abilities_of(window);
    tti_job_settings settings;
    char *text;

    if (now == NULL || window->is_checking || tti_wishes_time_is_wrong(&window->wishes, now) ||
        tti_wishes_settings(&window->wishes, now, time(NULL), time(NULL), &settings) != 0)
        return;
    text = write_settings(&settings);
    if (text != NULL && (window->checked == NULL || strcmp(text, window->checked) != 0)) {
        free(window->checked);
        window->checked = text;
        text = NULL;
        window->is_checking = tti_printers_check(window->printers, window->chosen, settings.all,
                                                 settings.count) == 0;
    }
    free(text);
    free(settings.all);
}

/* After the user or the printer has changed something. */
static void show_wishes(tti_print_window *window)
{
    tti_print_facts facts;

    window->are_pages_wrong =
        !tti_wishes_sheets(&window->wishes, abilities_of(window), window->count, window->current,
                           &window->sheets, window->why, sizeof window->why);
    check_settings(window);
    facts = facts_of(window);
    tti_print_tabs_show(&window->tabs, &facts);
    tti_print_job_show(&window->job, &facts);
    show_line(window);
    tti_preview_set(&window->preview, &window->sheets, window->count);
}

/* What there is to choose is another now. */
static void show_abilities(tti_print_window *window)
{
    tti_print_facts facts = facts_of(window);
    int open;

    /* For a file, nobody asks for these two. */
    if (window->is_file && tt_value(window->pages, &open) == 0 &&
        (tt_page_at(window->pages, open) == window->job.job ||
         tt_page_at(window->pages, open) == window->job.printer))
        tt_set_value(window->pages, 0);
    tt_set_enabled(window->job.job, !window->is_file);
    tt_set_enabled(window->job.printer, !window->is_file);
    tti_print_tabs_fill(&window->tabs, &facts);
    tti_print_job_fill(&window->job, &facts);
}

void tti_print_window_count(tti_print_window *window, int count, int current)
{
    window->count = count;
    if (count != TTI_PRINT_NOT_SAID)
        window->current = current;
    if (!window->is_busy)
        show_wishes(window);
}

static void leave_only_cancel(const tti_print_window *window)
{
    int first = tti_windows[tti_window_find(window->dialog)].item;

    for (int i = first; i >= 0; i = tti_item_after(i))
        if (tti_item_handle(i) != window->cancel)
            tt_set_enabled(tti_item_handle(i), 0); /* a text cannot be, and stays as it is */
}

void tti_print_window_say(tti_print_window *window, const char *text)
{
    window->is_busy = 1;
    leave_only_cancel(window);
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
    int usual = tti_printers_usual(window->printers);
    const tti_printer *all = tti_printers_all(window->printers, &count);

    tt_clear(window->printer);
    for (int i = 0; i < count; i++)
        tt_add(window->printer, all[i].label);
    tt_add(window->printer, SAVE_AS);
    if (count > 0)
        tt_set_entry_line(window->printer, count, 1);
    if (usual >= 0)
        tt_set_cell(window->printer, usual, 1, "usual");
    tt_set_value(window->printer, window->is_file ? count : number_of(window));
}

/* Has the user changed something here, and not only which pages? If nobody knows: yes. */
static int is_changed(const tti_print_window *window)
{
    char *now = tti_memory_text(&window->wishes);
    int answer = now == NULL || window->recalled == NULL || strcmp(now, window->recalled) != 0;

    free(now);
    return answer;
}

static void set_recalled(tti_print_window *window)
{
    free(window->recalled);
    window->recalled = tti_memory_text(&window->wishes);
}

/* What the user has chosen already goes along to another printer. Otherwise it begins with what
 * was wanted of that one the last time. */
static void recall(tti_print_window *window, const char *printer)
{
    if (is_changed(window))
        return;
    tti_memory_recall(printer, &window->wishes);
    set_recalled(window);
}

/* Takes back what there is not. */
static void fit(tti_print_window *window)
{
    int is_users = is_changed(window);

    tti_wishes_fit(&window->wishes, abilities_of(window));
    if (!is_users)
        set_recalled(window);
}

/* A change that came too late: everything shows again what was chosen. */
static void show_chosen(tti_print_window *window)
{
    tti_print_facts facts = facts_of(window);

    show_list(window);
    tti_print_tabs_show(&window->tabs, &facts);
    tti_print_job_show(&window->job, &facts);
    tt_set_value(window->remember, window->must_remember);
    if (window->is_busy)
        leave_only_cancel(window);
}

static void forget_chosen(tti_print_window *window)
{
    free(window->chosen);
    free(window->label);
    window->chosen = window->label = NULL;
    window->is_known = window->is_answered = 0;
    forget_check(window);
}

static void choose_file(tti_print_window *window)
{
    tti_printers_forget(window->printers);
    forget_chosen(window);
    window->is_file = 1;
    recall(window, NULL);
    fit(window);
    show_abilities(window);
}

static void choose_printer(tti_print_window *window, int number)
{
    int count;
    const tti_printer *all = tti_printers_all(window->printers, &count);

    tti_printers_forget(window->printers);
    forget_chosen(window);
    window->chosen = tti_text_copy(all[number].name);
    window->label = tti_text_copy(all[number].label);
    window->is_file = 0;
    if (window->chosen != NULL)
        recall(window, window->chosen);
    window->is_answered = window->chosen == NULL || window->label == NULL ||
                          tti_printers_about(window->printers, window->chosen) != 0;
    show_abilities(window);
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
        fit(window);
        show_abilities(window);
        break;
    case TTI_PRINTERS_NOT_KNOWN: window->is_answered = 1; break;
    case TTI_PRINTERS_CHECKED:
    case TTI_PRINTERS_NOT_CHECKED: window->is_checking = 0; break; /* then it has to do */
    case TTI_PRINTERS_PRINTED: window->is_handed = 1; return TTI_PRINT_HANDED;
    case TTI_PRINTERS_NOT_PRINTED: return TTI_PRINT_FAILED;
    }
    return TTI_PRINT_NOTHING;
}

int tti_print_window_news(tti_print_window *window)
{
    int news;
    int result = TTI_PRINT_NOTHING;
    int is_checked = 0, is_changed = 0;

    /* The list does not change under the hands of the user, who is choosing one just now. */
    if (tti_menu_window_of(tti_item_find(window->printer)) >= 0)
        return TTI_PRINT_NOTHING;
    while (result == TTI_PRINT_NOTHING &&
           (news = tti_printers_news(window->printers)) != TTI_PRINTERS_NOTHING) {
        result = take_news(window, news);
        if (news == TTI_PRINTERS_CHECKED || news == TTI_PRINTERS_NOT_CHECKED)
            is_checked = 1;
        else
            is_changed = 1;
    }
    if (window->is_busy)
        return result;
    if (is_changed) {
        show_list(window);
        show_state(window);
        show_wishes(window);
    } else if (is_checked) { /* the tabs stay as they are: the user may be there already */
        check_settings(window);
        show_line(window);
    }
    return result;
}

static void choose_from_list(tti_print_window *window, int number)
{
    window->is_users = 1;
    if (number == tt_count(window->printer) - 1)
        choose_file(window);
    else
        choose_printer(window, number);
    show_state(window);
}

int tti_print_window_event(tti_print_window *window, const tt_event *event, int is_choosing)
{
    tti_print_facts facts = facts_of(window);
    int value;

    if (event->type == TT_EVENT_CLOSE ||
        (event->type == TT_EVENT_PRESS && event->item == window->cancel))
        return TTI_PRINT_CANCEL;
    if (!is_choosing) {
        if (event->type == TT_EVENT_CHANGE)
            show_chosen(window); /* the item has changed already, but the choice stands */
        return TTI_PRINT_NOTHING;
    }
    if (event->type == TT_EVENT_PRESS && event->item == window->go) {
        /* It was possible, a moment ago. If the user has changed a number just before, the
         * printer is looking at it now, or the program is counting. */
        window->is_waited_for = window->is_file || window->is_known;
        window->pressed = time(NULL);
        show_line(window);
        return TTI_PRINT_NOTHING;
    }
    if (event->type == TT_EVENT_CHANGE) {
        window->is_waited_for = 0; /* not finished after all */
        *window->not_remembered = '\0';
    }
    tti_preview_event(&window->preview, event);
    if (event->type == TT_EVENT_CHANGE && event->item == window->printer &&
        tt_value(window->printer, &value) == 0)
        choose_from_list(window, value);
    else if (event->type == TT_EVENT_CHANGE && event->item == window->remember &&
             tt_value(window->remember, &value) == 0)
        window->must_remember = value;
    else if (tti_print_tabs_event(&window->tabs, event, &facts) == 0 &&
             tti_print_job_event(&window->job, event, &facts) == 0)
        return TTI_PRINT_NOTHING;
    show_wishes(window); /* after an error, it is as it was */
    return TTI_PRINT_NOTHING;
}

int tti_print_window_must_go(tti_print_window *window)
{
    int must_go = window->is_waited_for && window->is_ready && !window->is_busy;

    if (must_go)
        window->is_waited_for = 0;
    return must_go;
}

int tti_print_window_prepare(tti_print_window *window)
{
    int error = window->must_remember
                    ? tti_memory_save(window->chosen, &window->wishes, 1)
                    : 0;

    if (error == 0)
        return 1;
    /* It is up to the user whether to print all the same. */
    snprintf(window->not_remembered, sizeof window->not_remembered,
             "This cannot be remembered: %s.", strerror(error));
    tti_text_repair(window->not_remembered);
    window->must_remember = 0;
    tt_set_value(window->remember, 0);
    show_line(window);
    return 0;
}

void tti_print_window_done(tti_print_window *window)
{
    if (!window->must_remember || tti_memory_save(window->chosen, &window->wishes, 0) != 0)
        tti_memory_keep(window->chosen, &window->wishes);
}

int tti_print_window_hand_over(tti_print_window *window)
{
    const char *name = window->wishes.name;
    tti_job_settings settings;
    int error = tti_wishes_settings(&window->wishes, abilities_of(window), window->pressed,
                                    time(NULL), &settings);

    if (error == 0)
        error = tti_printers_print(window->printers, window->chosen,
                                   *name == '\0' ? "Document" : name, settings.all,
                                   settings.count);
    free(settings.all);
    return error;
}

/* ---- */

/* The printer, the list of them, and how it is. */
static void add_printer(tti_print_window *window)
{
    enum { WIDTH = 300, LIST = 220 };
    int grid = tt_grid(window->dialog, 3);

    tt_label(grid, "Printer");
    window->printer = tt_dropdown(grid);
    window->state = tt_label(grid, LOOKING);
    tt_set_size(window->printer, LIST, 0);
    tt_set_size(window->state, WIDTH, 0);
    tt_weight(window->printer, 1, 0); /* so the columns beside it are no wider than they must */
}

/* What it will look like, and beside it what can be changed. */
static int add_middle(tti_print_window *window)
{
    int grid = tt_grid(window->dialog, 2);
    int error;

    tt_weight(grid, 0, 1);
    error = tti_preview_make(&window->preview, grid);
    if (error < 0)
        return error;
    window->pages = tt_pages(grid);
    tt_weight(window->pages, 1, 1);
    error = tti_print_tabs_make(&window->tabs, window->pages);
    return error < 0 ? error : tti_print_job_make(&window->job, window->pages);
}

static int add_items(tti_print_window *window)
{
    enum { WIDTH = 984, HEIGHT = 692 }; /* every tab whole, if the screen has room for that */
    int grid;
    int error;

    tt_set_size(window->dialog, WIDTH, HEIGHT);
    add_printer(window);
    error = add_middle(window);
    if (error < 0)
        return error;
    grid = tt_grid(window->dialog, 3);
    window->remember = tt_check(grid, "");
    tt_weight(window->remember, 1, 0);
    window->cancel = tt_button(grid, "Cancel");
    window->go = tt_button(grid, "Print");
    tt_line(window->dialog);
    window->line = tt_label(window->dialog, "");
    tt_set_key(window->go, TT_KEY_ENTER, 0);
    /* If the last one is there, all are. */
    return window->line < 0 || window->go < 0 || window->printer < 0 ? TT_ERROR_MEMORY
                                                                     : tt_set_focus(window->cancel);
}

int tti_print_window_open(tti_print_window **made, int owner, const char *name,
                          int has_selection, int pdf)
{
    tti_print_window *window = calloc(1, sizeof *window);
    char title[TTI_TITLE_MOST + 20];
    int error;

    if (window == NULL)
        return TT_ERROR_MEMORY;
    snprintf(title, sizeof title, "Print \"%s\"", name);
    if (strlen(title) > TTI_TITLE_MOST) /* the name is long enough to know what it is */
        snprintf(title, sizeof title, "Print");
    window->count = TTI_PRINT_NOT_SAID;
    window->has_selection = has_selection;
    tti_wishes_start(&window->wishes, name);
    set_recalled(window);
    window->dialog = error = tt_dialog(owner, title);
    if (error >= 0)
        error = add_items(window);
    if (error >= 0) {
        window->printers = tti_printers_start(pdf);
        error = window->printers == NULL ? TT_ERROR_MEMORY : 0;
    }
    if (error >= 0) {
        show_list(window);
        show_abilities(window);
        show_wishes(window);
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
    tti_wishes_free(&window->wishes);
    free(window->recalled);
    free(window->no_printers);
    forget_chosen(window);
    free(window);
}
