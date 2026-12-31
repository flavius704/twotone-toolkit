#include "print_job.h"
#include "field.h"

#include <stdio.h>
#include <string.h>

/* ---- Job ---- */

enum { COVER_SIZE = 256, TIME_SIZE = 20 };

static const struct {
    const char *text, *value;
} times[] = {{"Now", "no-hold"},
             {"Tonight, after 18:00", "evening"},
             {"At the weekend", "weekend"},
             {"When I release it", "indefinite"}};
enum { TIMES = sizeof times / sizeof *times, AT = TIMES };

static void make_job(tti_print_job *job, int pages)
{
    static const char *const covers[] = {"Cover before", "Cover after"};
    int grid;
    int row;

    job->job = tt_page(pages, "Job");
    grid = tti_print_grid(job->job);
    tti_print_label(grid, "Print");
    row = tti_print_narrow(grid, 1);
    job->when = tt_options(row, 2);
    job->at = tt_field(row, "22:30");
    for (int i = 0; i < TIMES; i++)
        tt_add(job->when, times[i].text);
    tt_add(job->when, "At");
    tt_set_entry_item(job->when, AT, job->at);
    tti_print_space(row);
    tti_print_label(grid, "Priority");
    row = tt_grid(grid, 2);
    job->priority = tt_slider(row);
    tt_weight(job->priority, 1, 0);
    job->priority_text = tt_label(row, "100"); /* the longest */
    for (int i = 0; i < 2; i++) {
        tti_print_label(grid, covers[i]);
        job->covers[i] = tt_dropdown(grid);
    }
    tt_weight(job->covers[0], 1, 0);
    tti_print_label(grid, "Job name");
    job->name = tt_field(grid, "");
    tti_print_label(grid, "Account");
    job->account = tt_field(grid, "");
}

static void fill_job(const tti_print_job *job, const tti_print_facts *facts)
{
    const tti_option *when = tti_option_of(facts->now, "job-hold-until");
    const tti_option *priority = tti_option_of(facts->now, "job-priority");

    tt_set_enabled(job->when, when != NULL);
    tt_set_enabled(job->at, when != NULL);
    for (int i = 1; i < TIMES; i++) /* "now" is always possible */
        tt_set_entry_enabled(job->when, i,
                             tti_is_offered(facts->now, "job-hold-until", times[i].value));
    tt_set_enabled(job->priority, priority != NULL && priority->least < priority->most);
    if (priority != NULL && priority->least < priority->most)
        tt_set_range(job->priority, priority->least, priority->most, 1);
    for (int i = 0; i < 2; i++)
        tti_print_fill_choice(job->covers[i], facts, "job-sheets");
    tt_set_enabled(job->account, tti_option_of(facts->now, "job-account-id") != NULL);
}

/* Which of the options it is, or -1: something else that is usual for this printer. */
static int time_of(const tti_print_facts *facts)
{
    const char *until = tti_wish_or_usual(facts->wishes, facts->now, "job-hold-until");

    if (*until == '\0' && tti_wish_of(facts->wishes, "job-hold-until") == NULL)
        return 0;
    for (int i = 0; i < TIMES; i++)
        if (strcmp(until, times[i].value) == 0)
            return i;
    return tti_is_offered(facts->now, "job-hold-until", until) ? -1 : AT;
}

/* The covers before and after, from "secret,none". A single one is the one before. */
static void read_covers(const char *both, char covers[2][COVER_SIZE])
{
    size_t first = strcspn(both, ",");

    snprintf(covers[0], COVER_SIZE, "%.*s", (int)first, both);
    if (first == 0)
        snprintf(covers[0], COVER_SIZE, "none");
    snprintf(covers[1], COVER_SIZE, "%s", both[first] == ',' ? both + first + 1 : "none");
}

static void show_job(const tti_print_job *job, const tti_print_facts *facts)
{
    char covers[2][COVER_SIZE];
    char text[TTI_NUMBER_SIZE] = "";
    int when = time_of(facts);
    int priority;

    tt_set_value(job->when, when);
    if (when == AT)
        tti_print_show_field(job->at,
                             tti_wish_or_usual(facts->wishes, facts->now, "job-hold-until"));
    tt_set_valid(job->at, !tti_wishes_time_is_wrong(facts->wishes, facts->now));
    if (tti_number_read(tti_wish_or_usual(facts->wishes, facts->now, "job-priority"), 0,
                        &priority)) {
        tt_set_value(job->priority, priority);
        tti_number_write(priority, 0, text);
    }
    tt_set_text(job->priority_text, text);
    read_covers(tti_wish_or_usual(facts->wishes, facts->now, "job-sheets"), covers);
    for (int i = 0; i < 2; i++)
        tti_print_show_choice(job->covers[i], facts, "job-sheets", covers[i]);
    tti_print_show_field(job->name, facts->wishes->name);
    tti_print_show_field(job->account,
                         tti_wish_or_usual(facts->wishes, facts->now, "job-account-id"));
}

static int choose_time(const tti_print_job *job, int number, const tti_print_facts *facts)
{
    char text[TIME_SIZE];

    if (number < TIMES)
        return tti_print_choose(facts, "job-hold-until", times[number].value);
    tti_print_read_field(job->at, text, sizeof text);
    return tti_print_choose(facts, "job-hold-until", text);
}

static int choose_cover(int number, const char *value, const tti_print_facts *facts)
{
    const tti_option *option = tti_option_of(facts->now, "job-sheets");
    char covers[2][COVER_SIZE], usual[2][COVER_SIZE];
    char both[2 * COVER_SIZE];

    if (value == NULL || option == NULL)
        return 0;
    read_covers(tti_wish_or_usual(facts->wishes, facts->now, "job-sheets"), covers);
    snprintf(covers[number], COVER_SIZE, "%s", value);
    /* "none" and "none,none" are the same, so the texts cannot be compared. */
    read_covers(option->usual, usual);
    if (strcmp(covers[0], usual[0]) == 0 && strcmp(covers[1], usual[1]) == 0) {
        tti_wish_set(facts->wishes, "job-sheets", NULL);
        return 1;
    }
    snprintf(both, sizeof both, "%s,%s", covers[0], covers[1]);
    return tti_print_choose(facts, "job-sheets", both);
}

static int job_event(const tti_print_job *job, int item, int value, const tti_print_facts *facts)
{
    char text[TTI_JOB_NAME_MOST + 1];

    if (item == job->when)
        return choose_time(job, value, facts);
    if (item == job->at)
        return choose_time(job, AT, facts); /* whoever writes there means it */
    if (item == job->priority) {
        tti_number_write(value, 0, text);
        return tti_print_choose(facts, "job-priority", text);
    }
    for (int i = 0; i < 2; i++)
        if (item == job->covers[i])
            return choose_cover(i, tti_print_chosen(facts, "job-sheets", value), facts);
    if (item == job->name) {
        tti_print_read_field(item, facts->wishes->name, sizeof facts->wishes->name);
        return 1;
    }
    if (item == job->account) {
        tti_print_read_field(item, text, sizeof text);
        return tti_print_choose(facts, "job-account-id", text);
    }
    return 0;
}

/* ---- Printer ---- */

/* What is in the other tabs, and what it is called there. */
static const struct {
    const char *key, *name;
} elsewhere[] = {{"copies", "Copies"},
                 {"multiple-document-handling", "Sort copies"},
                 {"media", "Paper"},
                 {"media-source", "Tray"},
                 {"media-type", "Type"},
                 {"sides", "Both sides"},
                 {"job-hold-until", "The time to print"},
                 {"job-priority", "Priority"},
                 {"job-sheets", "Cover"},
                 {"job-account-id", "Account"}};
enum { ELSEWHERE = sizeof elsewhere / sizeof *elsewhere };

static const char *name_elsewhere(const char *key)
{
    for (int i = 0; i < ELSEWHERE; i++)
        if (strcmp(key, elsewhere[i].key) == 0)
            return elsewhere[i].name;
    return NULL;
}

const char *tti_print_name_of(const char *key, const char *label)
{
    const char *name = name_elsewhere(key);

    return name != NULL ? name : label != NULL && *label != '\0' ? label : key;
}

static void make_printer(tti_print_job *job, int pages)
{
    enum { NAMES = 200 };
    int above;
    int row;

    /* It does not scroll: the table does that by itself. */
    job->printer = tt_page(pages, "Printer");
    above = tt_grid(job->printer, 1);
    job->about = tt_label(above, "");
    tt_set_optional(job->about, 1); /* without it, the window fits on 640 x 480 */
    job->table = tt_table(above, 2);
    tt_set_column(job->table, 0, "Option", 0);
    tt_set_column(job->table, 1, "Now", 0);
    tt_weight(job->table, 1, 1);
    row = tt_grid(job->printer, 2);
    job->chosen = tt_label(row, "");
    tt_set_size(job->chosen, NAMES, 0);
    job->value = tt_dropdown(row);
    tt_weight(job->value, 1, 0);
}

/* A number is chosen from a list, too. */
static int is_number(const tti_option *option)
{
    enum { MOST = 1000 };

    return option->count == 0 && option->least < option->most &&
           option->most - option->least < MOST;
}

static void fill_printer(const tti_print_job *job, const tti_print_facts *facts)
{
    tt_clear(job->table);
    for (int i = 0; facts->now != NULL && i < facts->now->option_count; i++) {
        const tti_option *option = &facts->now->options[i];
        const char *name = tti_print_name_of(option->key, option->label);
        if (name_elsewhere(option->key) == NULL && (option->count > 0 || is_number(option)))
            tt_set_tag(job->table, tt_add(job->table, name), i);
    }
    tt_set_text(job->about, tt_count(job->table) == 0
                                ? "This printer has nothing else to choose."
                                : "What this printer itself can do. The list comes from the "
                                  "printer.");
    tt_set_enabled(job->table, tt_count(job->table) > 0);
    if (tt_count(job->table) > 0)
        tt_set_value(job->table, 0);
}

/* The one whose row is chosen, or NULL. */
static const tti_option *chosen_option(const tti_print_job *job, const tti_print_facts *facts)
{
    int row, number;

    if (facts->now == NULL || tt_value(job->table, &row) != 0 || row < 0 ||
        tt_tag(job->table, row, &number) != 0 || number >= facts->now->option_count)
        return NULL;
    return &facts->now->options[number];
}

/* In the words of the printer. */
static const char *say_value(const tti_print_facts *facts, const tti_option *option)
{
    const char *value = tti_wish_or_usual(facts->wishes, facts->now, option->key);

    for (int i = option->first; i < option->first + option->count; i++)
        if (strcmp(facts->now->offers[i].value, value) == 0)
            return facts->now->offers[i].label;
    return *value == '\0' ? "As the printer has it" : value;
}

/* The list below the table, for the row that is chosen there. */
static void show_values(const tti_print_job *job, const tti_print_facts *facts)
{
    const tti_option *option = chosen_option(job, facts);
    const char *value;
    int number;

    tt_set_text(job->chosen, option == NULL ? "" : tti_print_name_of(option->key, option->label));
    if (option == NULL || !is_number(option)) {
        tti_print_fill_choice(job->value, facts, option == NULL ? "" : option->key);
        if (option != NULL)
            tti_print_show_choice(job->value, facts, option->key,
                                  tti_wish_or_usual(facts->wishes, facts->now, option->key));
        return;
    }
    tt_clear(job->value);
    for (int i = option->least; i <= option->most; i++) {
        char text[TTI_NUMBER_SIZE];
        tti_number_write(i, 0, text);
        tt_add(job->value, text);
        if (strcmp(text, option->usual) == 0)
            tt_set_cell(job->value, i - option->least, 1, "usual");
    }
    tt_set_enabled(job->value, 1);
    value = tti_wish_or_usual(facts->wishes, facts->now, option->key);
    tt_set_value(job->value, tti_number_read(value, 0, &number) && number >= option->least &&
                                     number <= option->most
                                 ? number - option->least
                                 : -1);
}

static void show_printer(const tti_print_job *job, const tti_print_facts *facts)
{
    int number;

    for (int row = 0; row < tt_count(job->table); row++)
        if (tt_tag(job->table, row, &number) == 0)
            tt_set_cell(job->table, row, 1, say_value(facts, &facts->now->options[number]));
    show_values(job, facts);
}

static int printer_event(const tti_print_job *job, int item, int value,
                         const tti_print_facts *facts)
{
    const tti_option *option = chosen_option(job, facts);
    char number[TTI_NUMBER_SIZE];

    if (item == job->table)
        show_values(job, facts);
    if (item != job->value || option == NULL)
        return 0;
    if (!is_number(option))
        return tti_print_choose(facts, option->key, tti_print_chosen(facts, option->key, value));
    tti_number_write(option->least + value, 0, number);
    return tti_print_choose(facts, option->key, number);
}

/* ---- Both ---- */

int tti_print_job_make(tti_print_job *job, int pages)
{
    make_job(job, pages);
    make_printer(job, pages);
    return job->value < 0 ? job->value : 0; /* if the last one is there, all are */
}

void tti_print_job_fill(const tti_print_job *job, const tti_print_facts *facts)
{
    fill_job(job, facts);
    fill_printer(job, facts);
}

void tti_print_job_show(const tti_print_job *job, const tti_print_facts *facts)
{
    show_job(job, facts);
    show_printer(job, facts);
}

int tti_print_job_event(const tti_print_job *job, const tt_event *event,
                        const tti_print_facts *facts)
{
    int value = 0; /* a field has none */
    int result;

    if (event->type != TT_EVENT_CHANGE)
        return 0;
    tt_value(event->item, &value);
    if (value < 0)
        return 0;
    result = job_event(job, event->item, value, facts);
    return result != 0 ? result : printer_event(job, event->item, value, facts);
}
