#include "printers.h"
#include "helper.h"
#include "item.h"
#include "twotone.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* No printer has more. */
enum { PRINTERS_MOST = 1000, PAPERS_MOST = 1000, OPTIONS_MOST = 300, OFFERS_MOST = 10000 };
enum { CONFLICTS_MOST = 100, LABEL_MOST = 200, QUESTION_MOST = 16000 };
enum { PARTS_MOST = 10 };
enum { ANSWER_MOST = 20000 }; /* lines: more than all of the above */
enum { LENGTH_MOST = 100000 }; /* a kilometre, in hundredths of a millimetre */

enum { NO_QUESTION, LIST, ABOUT, CHECK, PRINT };

/* A helper, and the question that is open. */
typedef struct {
    tti_helper *helper; /* or NULL */
    int asked;
    int lines; /* of the answer until now */
} talk;

struct tti_printers {
    int pdf;
    /* Looking for printers in the network takes some seconds. Nobody has to wait for that with
     * the first printer, so there are two. */
    talk search, other;
    tti_printer *all;
    int count;
    int usual;
    tti_abilities now;
    char **conflicts;
    int conflict_count;
    int job;
    char *words;
};

/* The parts of a line. Those that are missing are "". */
typedef struct {
    char *parts[PARTS_MOST];
} fields;

/* ---- What the helper says ---- */

/* The label is for the user, so whatever cannot be shown is repaired. */
static char *label_from(char *text)
{
    tti_text_repair(text);
    if (strlen(text) > LABEL_MOST) {
        int end = LABEL_MOST;
        while (end > 0 && ((unsigned char)text[end] & 0xC0) == 0x80)
            end--;
        text[end] = '\0';
    }
    return tti_text_copy(text);
}

/* A number of these, or -1. */
static int number_from(const char *text, int most)
{
    char *end;
    long number = strtol(text, &end, 10);

    return end == text || *end != '\0' || number < 0 || number > most ? -1 : (int)number;
}

/* Room for one more. 0 if there is none. */
static int grow(void **table, int count, size_t size, int most)
{
    void *more;

    if (count == most)
        return 0;
    if (count % 16 != 0) /* there is some */
        return 1;
    more = realloc(*table, (size_t)(count + 16) * size);
    if (more == NULL)
        return 0;
    *table = more;
    return 1;
}

static int find_printer(const tti_printers *printers, const char *name)
{
    for (int i = 0; i < printers->count; i++)
        if (strcmp(printers->all[i].name, name) == 0)
            return i;
    return -1;
}

static void free_printer(tti_printer *printer)
{
    free(printer->name);
    free(printer->label);
}

static int remove_printer(tti_printers *printers, const char *name)
{
    int which = find_printer(printers, name);

    if (which < 0)
        return TTI_PRINTERS_NOTHING;
    free_printer(&printers->all[which]);
    printers->count--;
    memmove(&printers->all[which], &printers->all[which + 1],
            (size_t)(printers->count - which) * sizeof *printers->all);
    if (printers->usual == which)
        printers->usual = -1;
    else if (printers->usual > which)
        printers->usual--;
    return TTI_PRINTERS_FOUND;
}

static int add_printer(tti_printers *printers, const fields *line)
{
    tti_printer found;

    if (line->parts[1][0] == '\0' || find_printer(printers, line->parts[1]) >= 0 ||
        !grow((void **)&printers->all, printers->count, sizeof found, PRINTERS_MOST))
        return TTI_PRINTERS_NOTHING;
    found.name = tti_text_copy(line->parts[1]);
    found.label = label_from(line->parts[line->parts[2][0] == '\0' ? 1 : 2]);
    if (found.name == NULL || found.label == NULL) {
        free_printer(&found);
        return TTI_PRINTERS_NOTHING;
    }
    if (strcmp(line->parts[3], "1") == 0)
        printers->usual = printers->count;
    printers->all[printers->count++] = found;
    return TTI_PRINTERS_FOUND;
}

static void free_paper(tti_paper *paper)
{
    free(paper->name);
    free(paper->label);
}

int tti_paper_has_room(const tti_paper *paper)
{
    return paper->width - paper->left - paper->right >= TTI_ROOM_LEAST &&
           paper->height - paper->above - paper->below >= TTI_ROOM_LEAST;
}

static int is_paper(const tti_paper *paper)
{
    return paper->left >= 0 && paper->right >= 0 && paper->above >= 0 && paper->below >= 0 &&
           tti_paper_has_room(paper);
}

static void add_paper(tti_abilities *now, const fields *line)
{
    int numbers[6];
    tti_paper paper;

    for (int i = 0; i < 6; i++) {
        numbers[i] = number_from(line->parts[3 + i], LENGTH_MOST);
        if (numbers[i] > 0)
            numbers[i] *= 10;
    }
    paper = (tti_paper){NULL,       NULL,       numbers[0], numbers[1],
                        numbers[2], numbers[3], numbers[4], numbers[5]};
    if (line->parts[1][0] == '\0' || !is_paper(&paper) ||
        !grow((void **)&now->papers, now->paper_count, sizeof paper, PAPERS_MOST))
        return;
    paper.name = tti_text_copy(line->parts[1]);
    paper.label = label_from(line->parts[2]);
    if (paper.name == NULL || paper.label == NULL)
        free_paper(&paper);
    else
        now->papers[now->paper_count++] = paper;
}

static void choose_usual_paper(tti_abilities *now, const char *name)
{
    for (int i = 0; i < now->paper_count; i++)
        if (strcmp(now->papers[i].name, name) == 0) {
            now->usual_paper = i;
            return;
        }
}

static void set_own_sizes(tti_abilities *now, const fields *line)
{
    int numbers[4];

    for (int i = 0; i < 4; i++) {
        numbers[i] = number_from(line->parts[1 + i], LENGTH_MOST);
        if (numbers[i] <= 0)
            return;
    }
    if (numbers[2] < numbers[0] || numbers[3] < numbers[1] || 10 * numbers[2] < TTI_ROOM_LEAST ||
        10 * numbers[3] < TTI_ROOM_LEAST)
        return;
    for (int i = 0; i < 2; i++) {
        now->own_least[i] = 10 * numbers[i] < TTI_ROOM_LEAST ? TTI_ROOM_LEAST : 10 * numbers[i];
        now->own_most[i] = 10 * numbers[2 + i];
    }
}

static void free_option(tti_option *option)
{
    free(option->key);
    free(option->label);
    free(option->usual);
}

static void add_option(tti_abilities *now, const fields *line)
{
    tti_option option = {.first = now->offer_count};

    now->is_refused = 1; /* until there is room for it */
    if (line->parts[1][0] == '\0' ||
        !grow((void **)&now->options, now->option_count, sizeof option, OPTIONS_MOST))
        return;
    option.key = tti_text_copy(line->parts[1]);
    option.usual = tti_text_copy(line->parts[2]);
    option.label = label_from(line->parts[line->parts[3][0] == '\0' ? 1 : 3]);
    if (option.key == NULL || option.usual == NULL || option.label == NULL)
        free_option(&option);
    else {
        now->options[now->option_count++] = option;
        now->is_refused = 0;
    }
}

static void add_offer(tti_abilities *now, const fields *line)
{
    tti_offer offer;

    if (now->option_count == 0 || now->is_refused || line->parts[1][0] == '\0' ||
        !grow((void **)&now->offers, now->offer_count, sizeof offer, OFFERS_MOST))
        return;
    offer.value = tti_text_copy(line->parts[1]);
    offer.label = label_from(line->parts[line->parts[2][0] == '\0' ? 1 : 2]);
    if (offer.value == NULL || offer.label == NULL) {
        free(offer.value);
        free(offer.label);
        return;
    }
    now->offers[now->offer_count++] = offer;
    now->options[now->option_count - 1].count++;
}

static void set_range(tti_abilities *now, const fields *line)
{
    int least = number_from(line->parts[1], INT_MAX);
    int most = number_from(line->parts[2], INT_MAX);

    if (now->option_count == 0 || now->is_refused || least < 0 || most <= least)
        return;
    now->options[now->option_count - 1].least = least;
    now->options[now->option_count - 1].most = most;
}

static void set_state(tti_abilities *now, const fields *line)
{
    now->state = number_from(line->parts[1], 5);
    if (now->state < 3)
        now->state = 0;
    free(now->reasons);
    now->reasons = label_from(line->parts[2]);
    now->takes_jobs = strcmp(line->parts[3], "0") != 0;
    now->waiting = number_from(line->parts[4], INT_MAX);
    if (now->waiting < 0)
        now->waiting = 0;
}

static void forget_abilities(tti_abilities *now)
{
    for (int i = 0; i < now->paper_count; i++)
        free_paper(&now->papers[i]);
    for (int i = 0; i < now->option_count; i++)
        free_option(&now->options[i]);
    for (int i = 0; i < now->offer_count; i++) {
        free(now->offers[i].value);
        free(now->offers[i].label);
    }
    free(now->papers);
    free(now->options);
    free(now->offers);
    free(now->reasons);
    *now = (tti_abilities){.usual_paper = -1};
}

static void add_ability(tti_abilities *now, const fields *line)
{
    const char *word = line->parts[0];

    if (strcmp(word, "state") == 0)
        set_state(now, line);
    else if (strcmp(word, "paper") == 0)
        add_paper(now, line);
    else if (strcmp(word, "usual") == 0)
        choose_usual_paper(now, line->parts[1]);
    else if (strcmp(word, "own") == 0)
        set_own_sizes(now, line);
    else if (strcmp(word, "option") == 0)
        add_option(now, line);
    else if (strcmp(word, "choice") == 0)
        add_offer(now, line);
    else if (strcmp(word, "range") == 0)
        set_range(now, line);
    else if (strcmp(word, "text") == 0 && now->option_count > 0 && !now->is_refused)
        now->options[now->option_count - 1].is_text = 1;
}

static void forget_conflicts(tti_printers *printers)
{
    for (int i = 0; i < printers->conflict_count; i++)
        free(printers->conflicts[i]);
    free(printers->conflicts);
    printers->conflicts = NULL;
    printers->conflict_count = 0;
}

static void add_conflict(tti_printers *printers, const char *key)
{
    char *copy;

    if (*key == '\0' ||
        !grow((void **)&printers->conflicts, printers->conflict_count, sizeof copy,
              CONFLICTS_MOST))
        return;
    copy = tti_text_copy(key);
    if (copy != NULL)
        printers->conflicts[printers->conflict_count++] = copy;
}

static int fail(tti_printers *printers, talk *with, const char *words)
{
    static const int news[] = {TTI_PRINTERS_NOTHING, TTI_PRINTERS_NO_LIST, TTI_PRINTERS_NOT_KNOWN,
                               TTI_PRINTERS_NOT_CHECKED, TTI_PRINTERS_NOT_PRINTED};
    char copy[4 * LABEL_MOST];
    int asked = with->asked;

    snprintf(copy, sizeof copy, "%s", words);
    tti_helper_stop(with->helper);
    *with = (talk){0};
    free(printers->words);
    printers->words = label_from(copy);
    return news[asked];
}

/* The answer is complete. */
static int finish(talk *with)
{
    static const int news[] = {TTI_PRINTERS_NOTHING, TTI_PRINTERS_LISTED, TTI_PRINTERS_KNOWN,
                               TTI_PRINTERS_CHECKED, TTI_PRINTERS_PRINTED};
    int asked = with->asked;

    with->asked = NO_QUESTION;
    if (asked == LIST) { /* it is not needed any more */
        tti_helper_stop(with->helper);
        with->helper = NULL;
    }
    return news[asked];
}

static fields split(char *text)
{
    fields line;

    for (int i = 0; i < PARTS_MOST; i++) {
        char *tab = strchr(text, '\t');
        line.parts[i] = text;
        text = tab == NULL ? text + strlen(text) : tab + 1;
        if (tab != NULL)
            *tab = '\0';
    }
    return line;
}

static int take_line(tti_printers *printers, talk *with, char *text)
{
    fields line = split(text);
    const char *word = line.parts[0];

    if (++with->lines > ANSWER_MOST)
        return fail(printers, with, "The program twotone-print never stops talking");
    if (with->asked == NO_QUESTION)
        return TTI_PRINTERS_NOTHING;
    if (strcmp(word, "done") == 0)
        return finish(with);
    if (strcmp(word, "failed") == 0)
        return fail(printers, with, line.parts[1]);
    if (with->asked == LIST && strcmp(word, "printer") == 0)
        return add_printer(printers, &line);
    if (with->asked == LIST && strcmp(word, "gone") == 0)
        return remove_printer(printers, line.parts[1]);
    if (with->asked == ABOUT)
        add_ability(&printers->now, &line);
    if (with->asked == CHECK && strcmp(word, "conflict") == 0)
        add_conflict(printers, line.parts[1]);
    if (with->asked == PRINT && strcmp(word, "job") == 0)
        printers->job = number_from(line.parts[1], INT_MAX);
    return TTI_PRINTERS_NOTHING;
}

static int news_from(tti_printers *printers, talk *with)
{
    const char *fault;
    char *line;
    int news = TTI_PRINTERS_NOTHING;

    if (with->helper == NULL)
        return TTI_PRINTERS_NOTHING;
    /* First this one: when it is there, all lines are, too. */
    fault = tti_helper_fault(with->helper);
    while (news == TTI_PRINTERS_NOTHING && with->helper != NULL &&
           (line = tti_helper_line(with->helper)) != NULL) {
        news = take_line(printers, with, line);
        free(line);
    }
    if (news == TTI_PRINTERS_NOTHING && fault != NULL && with->asked != NO_QUESTION)
        return fail(printers, with, fault);
    return news;
}

int tti_printers_news(tti_printers *printers)
{
    int news = news_from(printers, &printers->search);

    return news != TTI_PRINTERS_NOTHING ? news : news_from(printers, &printers->other);
}

/* ---- Questions ---- */

/* A part of a line. A line break in a title must not become one of the question. */
static int add_part(char *question, const char *between, const char *text)
{
    size_t length = strlen(question);

    if (length + strlen(between) + strlen(text) + 3 > QUESTION_MOST)
        return 0;
    memcpy(question + length, between, strlen(between) + 1);
    length += strlen(between);
    for (; *text != '\0'; text++)
        question[length++] = (char)((unsigned char)*text < ' ' ? ' ' : *text);
    question[length] = '\0';
    return 1;
}

/* A new helper, if there is none, or if it has ended or still thinks about something else. */
static int have_helper(const tti_printers *printers, talk *with)
{
    if (with->helper != NULL && with->asked == NO_QUESTION &&
        tti_helper_fault(with->helper) == NULL)
        return 1;
    tti_helper_stop(with->helper);
    *with = (talk){.helper = tti_helper_start(printers->pdf)};
    return with->helper != NULL;
}

static int ask(const tti_printers *printers, talk *with, int kind, const char *name,
               const char *title, const tti_setting *settings, int count)
{
    static const char *const words[] = {"", "list", "about", "check", "print"};
    char *question = malloc(QUESTION_MOST);
    int fits;

    if (question == NULL || !have_helper(printers, with)) {
        free(question);
        return TT_ERROR_MEMORY;
    }
    question[0] = '\0';
    fits = add_part(question, "", words[kind]) && add_part(question, "\t", name) &&
           add_part(question, "\t", title);
    for (int i = 0; i < count && fits; i++)
        fits = add_part(question, "\nset\t", settings[i].key) &&
               add_part(question, "\t", settings[i].value);
    if (fits) {
        memcpy(question + strlen(question), "\n\n", 3);
        /* If this fails, the helper ends, and the next news say so. */
        tti_helper_ask(with->helper, question);
        with->asked = kind;
        with->lines = 0;
    }
    free(question);
    return fits ? 0 : TT_ERROR_VALUE;
}

int tti_printers_about(tti_printers *printers, const char *name)
{
    forget_abilities(&printers->now);
    return ask(printers, &printers->other, ABOUT, name, "", NULL, 0);
}

int tti_printers_check(tti_printers *printers, const char *name, const tti_setting *settings,
                       int count)
{
    forget_conflicts(printers);
    return ask(printers, &printers->other, CHECK, name, "", settings, count);
}

int tti_printers_print(tti_printers *printers, const char *name, const char *title,
                       const tti_setting *settings, int count)
{
    printers->job = 0;
    return ask(printers, &printers->other, PRINT, name, title, settings, count);
}

void tti_printers_forget(tti_printers *printers)
{
    if (printers->other.asked == NO_QUESTION)
        return;
    tti_helper_stop(printers->other.helper);
    printers->other = (talk){0};
}

tti_printers *tti_printers_start(int pdf)
{
    tti_printers *printers = calloc(1, sizeof *printers);

    if (printers == NULL)
        return NULL;
    printers->pdf = pdf;
    printers->usual = -1;
    printers->now.usual_paper = -1;
    if (ask(printers, &printers->search, LIST, "", "", NULL, 0) != 0) {
        tti_printers_stop(printers);
        return NULL;
    }
    return printers;
}

void tti_printers_stop(tti_printers *printers)
{
    if (printers == NULL)
        return;
    tti_helper_stop(printers->search.helper);
    tti_helper_stop(printers->other.helper);
    for (int i = 0; i < printers->count; i++)
        free_printer(&printers->all[i]);
    free(printers->all);
    forget_abilities(&printers->now);
    forget_conflicts(printers);
    free(printers->words);
    free(printers);
}

/* ---- */

const tti_printer *tti_printers_all(const tti_printers *printers, int *count)
{
    *count = printers->count;
    return printers->all;
}

int tti_printers_usual(const tti_printers *printers) { return printers->usual; }

const tti_abilities *tti_printers_abilities(const tti_printers *printers)
{
    return &printers->now;
}

const tti_option *tti_printers_option(const tti_printers *printers, const char *key)
{
    for (int i = 0; i < printers->now.option_count; i++)
        if (strcmp(printers->now.options[i].key, key) == 0)
            return &printers->now.options[i];
    return NULL;
}

char *const *tti_printers_conflicts(const tti_printers *printers, int *count)
{
    *count = printers->conflict_count;
    return printers->conflicts;
}

int tti_printers_job(const tti_printers *printers) { return printers->job; }

const char *tti_printers_words(const tti_printers *printers)
{
    return printers->words == NULL ? "" : printers->words;
}
