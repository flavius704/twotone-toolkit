#include "print_wishes.h"
#include "field.h"
#include "item.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { OTHERS_MOST = 250 }; /* the helper takes 300 settings of a job */

/* What a page looks like if nobody says anything: room for the holes at the left. */
static const int usual_margins[TTI_EDGES] = {[TTI_EDGE_LEFT] = 20000, [TTI_EDGE_RIGHT] = 10000,
                                             [TTI_EDGE_ABOVE] = 15000, [TTI_EDGE_BELOW] = 15000};

/* For a PDF file, with the names that CUPS has for them: so a paper can stay the same when the
 * user goes on to a printer. */
static const tti_paper file_papers[] = {
    {.name = "iso_a3_297x420mm", .label = "A3", .width = 297000, .height = 420000},
    {.name = "iso_a4_210x297mm", .label = "A4", .width = 210000, .height = 297000},
    {.name = "iso_a5_148x210mm", .label = "A5", .width = 148000, .height = 210000},
    {.name = "iso_a6_105x148mm", .label = "A6", .width = 105000, .height = 148000},
    {.name = "iso_b5_176x250mm", .label = "B5", .width = 176000, .height = 250000},
    {.name = "na_letter_8.5x11in", .label = "US Letter", .width = 215900, .height = 279400},
    {.name = "na_legal_8.5x14in", .label = "US Legal", .width = 215900, .height = 355600},
};
enum { FILE_PAPERS = sizeof file_papers / sizeof *file_papers, FILE_A4 = 1, FILE_LETTER = 5 };
enum { FILE_OWN_LEAST = 25000, FILE_OWN_MOST = 1200000 };

/* ---- What the user wants ---- */

void tti_wishes_start(tti_wishes *wishes, const char *name)
{
    memset(wishes, 0, sizeof *wishes);
    memcpy(wishes->margins, usual_margins, sizeof usual_margins);
    wishes->a_side = 1;
    wishes->percent = 100;
    snprintf(wishes->name, sizeof wishes->name, "%s", name);
    tti_text_repair(wishes->name); /* it can be cut off in the middle of a letter */
}

static void remove_wish(tti_wishes *wishes, int number)
{
    tti_wish *place = &wishes->others[number];

    free(place->key);
    free(place->value);
    wishes->count--;
    memmove(place, place + 1, (size_t)(wishes->count - number) * sizeof *place);
}

void tti_wishes_free(tti_wishes *wishes)
{
    while (wishes->count > 0)
        remove_wish(wishes, 0);
    free(wishes->others);
    wishes->others = NULL;
}

/* Its number, or -1. */
static int find_wish(const tti_wishes *wishes, const char *key)
{
    for (int i = 0; i < wishes->count; i++)
        if (strcmp(wishes->others[i].key, key) == 0)
            return i;
    return -1;
}

const char *tti_wish_of(const tti_wishes *wishes, const char *key)
{
    int number = find_wish(wishes, key);

    return number < 0 ? NULL : wishes->others[number].value;
}

/* They are kept in the order of their names. So the same wishes are the same text, however the
 * user has come to them. */
static void insert_wish(tti_wishes *wishes, tti_wish wish)
{
    tti_wish *place = wishes->others;
    tti_wish *end = place + wishes->count;

    while (place < end && strcmp(place->key, wish.key) < 0)
        place++;
    memmove(place + 1, place, (size_t)(end - place) * sizeof *place);
    *place = wish;
    wishes->count++;
}

int tti_wish_set(tti_wishes *wishes, const char *key, const char *value)
{
    int number = find_wish(wishes, key);
    tti_wish wish;
    tti_wish *more;

    if (value == NULL) {
        if (number >= 0)
            remove_wish(wishes, number);
        return 0;
    }
    if (number < 0 && wishes->count >= OTHERS_MOST)
        return TT_ERROR_FULL;
    wish = (tti_wish){tti_text_copy(key), tti_text_copy(value)};
    more = number >= 0 ? wishes->others
                       : realloc(wishes->others, (size_t)(wishes->count + 1) * sizeof *more);
    if (more != NULL)
        wishes->others = more;
    if (more == NULL || wish.key == NULL || wish.value == NULL) {
        free(wish.key);
        free(wish.value);
        return TT_ERROR_MEMORY;
    }
    if (number >= 0)
        remove_wish(wishes, number);
    insert_wish(wishes, wish);
    return 0;
}

int tti_wish_choose(tti_wishes *wishes, const tti_abilities *now, const char *key,
                    const char *value)
{
    const tti_option *option = tti_option_of(now, key);
    int is_usual = option != NULL && strcmp(option->usual, value) == 0;

    return tti_wish_set(wishes, key, is_usual ? NULL : value);
}

/* ---- What there is ---- */

const tti_option *tti_option_of(const tti_abilities *now, const char *key)
{
    for (int i = 0; now != NULL && i < now->option_count; i++)
        if (strcmp(now->options[i].key, key) == 0)
            return &now->options[i];
    return NULL;
}

const char *tti_wish_or_usual(const tti_wishes *wishes, const tti_abilities *now, const char *key)
{
    const char *wish = tti_wish_of(wishes, key);
    const tti_option *option = tti_option_of(now, key);

    if (wish != NULL)
        return wish;
    return option == NULL ? "" : option->usual;
}

static int is_offered(const tti_abilities *now, const tti_option *option, const char *value,
                      size_t length)
{
    for (int i = option->first; i < option->first + option->count; i++)
        if (strlen(now->offers[i].value) == length &&
            strncmp(now->offers[i].value, value, length) == 0)
            return 1;
    return 0;
}

int tti_is_offered(const tti_abilities *now, const char *key, const char *value)
{
    const tti_option *option = tti_option_of(now, key);

    return option != NULL && is_offered(now, option, value, strlen(value));
}

/* A book is turned over at an edge beside the text, a calendar at the one above it. Which of
 * them is the long one depends on how the side stands. */
static const char *sides_of(const tti_wishes *wishes, const tti_abilities *now, int turn)
{
    tti_paper paper = tti_wishes_paper(wishes, now);
    tti_sheets sheets = {.a_side = wishes->a_side, .is_landscape = wishes->is_landscape,
                         .paper_width = paper.width, .paper_height = paper.height};
    int width, height;

    if (turn == TTI_TURN_NONE)
        return "one-sided";
    tti_sheets_side_size(&sheets, &width, &height);
    return (turn == TTI_TURN_BOOK) == (height >= width) ? "two-sided-long-edge"
                                                        : "two-sided-short-edge";
}

int tti_wishes_can_turn(const tti_wishes *wishes, const tti_abilities *now, int turn)
{
    return tti_is_offered(now, "sides", sides_of(wishes, now, turn));
}

int tti_wishes_turn(const tti_wishes *wishes, const tti_abilities *now)
{
    const tti_option *option = tti_option_of(now, "sides");
    const char *usual = option == NULL ? "" : option->usual;
    int turn = wishes->turn != TTI_TURN_USUAL                 ? wishes->turn
               : strcmp(usual, "two-sided-long-edge") == 0    ? TTI_TURN_BOOK
               : strcmp(usual, "two-sided-short-edge") == 0   ? TTI_TURN_CALENDAR
                                                              : TTI_TURN_NONE;

    return tti_wishes_can_turn(wishes, now, turn) ? turn : TTI_TURN_NONE;
}

int tti_wishes_time_is_wrong(const tti_wishes *wishes, const tti_abilities *now)
{
    const char *wish = tti_wish_of(wishes, "job-hold-until");

    return wish != NULL && tti_option_of(now, "job-hold-until") != NULL &&
           !tti_is_offered(now, "job-hold-until", wish) && !tti_time_to_utc(wish, 0, NULL);
}

static int is_in_range(const tti_option *option, const char *value)
{
    int number;

    return option->least < option->most && tti_number_read(value, 0, &number) &&
           number >= option->least && number <= option->most;
}

/* One cover, or one before and one after: "secret,none". */
static int are_covers(const tti_abilities *now, const tti_option *option, const char *value)
{
    size_t first = strcspn(value, ",");

    return is_offered(now, option, value, first) &&
           (value[first] == '\0' ||
            is_offered(now, option, value + first + 1, strlen(value + first + 1)));
}

static int is_possible(const tti_abilities *now, const tti_wish *wish)
{
    const tti_option *option = tti_option_of(now, wish->key);

    if (strcmp(wish->key, "media") == 0) {
        for (int i = 0; i < now->paper_count; i++)
            if (strcmp(now->papers[i].name, wish->value) == 0)
                return 1;
        return 0;
    }
    if (option == NULL)
        return 0;
    if (strcmp(wish->key, "job-sheets") == 0)
        return are_covers(now, option, wish->value);
    if (strcmp(wish->key, "job-hold-until") == 0 && tti_time_to_utc(wish->value, 0, NULL))
        return 1;
    if (option->is_text) /* longer than in the window, if somebody has written it into a file */
        return strlen(wish->value) <= TTI_JOB_NAME_MOST;
    return is_in_range(option, wish->value) ||
           is_offered(now, option, wish->value, strlen(wish->value));
}

void tti_wishes_fit(tti_wishes *wishes, const tti_abilities *now)
{
    int least[2], most[2];

    /* A file has nothing to do with the others, and they stay for the next printer. */
    for (int i = wishes->count - 1; now != NULL && i >= 0; i--)
        if (!is_possible(now, &wishes->others[i]))
            remove_wish(wishes, i);
    if (!tti_own_paper(now, least, most) || wishes->own_width < least[0] ||
        wishes->own_width > most[0] || wishes->own_height < least[1] ||
        wishes->own_height > most[1])
        wishes->own_width = wishes->own_height = 0;
    /* Last: at which edge the paper is turned depends on the paper. */
    if (now != NULL && tti_wishes_turn(wishes, now) != wishes->turn)
        wishes->turn = TTI_TURN_USUAL;
}

/* ---- The user's country ---- */

/* The two letters of it in what the user has set, such as "LT" in "lt_LT.UTF-8". */
static int is_country(const char *variable, const char *const *countries, int count)
{
    const char *const names[] = {"LC_ALL", variable, "LANG"};
    const char *value = NULL;

    for (int i = 0; i < 3 && (value == NULL || *value == '\0'); i++)
        value = getenv(names[i]);
    value = value == NULL ? NULL : strchr(value, '_');
    for (int i = 0; value != NULL && i < count; i++)
        if (strncmp(value + 1, countries[i], 2) == 0)
            return 1;
    return 0;
}

int tti_has_inches(void)
{
    static const char *const countries[] = {"US", "LR", "MM"};

    return is_country("LC_MEASUREMENT", countries, 3);
}

static int has_letter_paper(void)
{
    static const char *const countries[] = {"US", "CA", "MX"};

    return is_country("LC_PAPER", countries, 3);
}

/* ---- Paper ---- */

const tti_paper *tti_papers_of(const tti_abilities *now, int *count)
{
    *count = now == NULL ? FILE_PAPERS : now->paper_count;
    return now == NULL ? file_papers : now->papers;
}

int tti_own_paper(const tti_abilities *now, int least[2], int most[2])
{
    for (int i = 0; i < 2; i++) {
        least[i] = now == NULL ? FILE_OWN_LEAST : now->own_least[i];
        most[i] = now == NULL ? FILE_OWN_MOST : now->own_most[i];
    }
    return most[0] > 0 && most[1] > 0;
}

/* A printer without a size of its own to begin with gets A4, if it has that. */
int tti_wishes_usual_paper(const tti_abilities *now)
{
    const tti_paper *a4 = &file_papers[FILE_A4];

    if (now == NULL)
        return has_letter_paper() ? FILE_LETTER : FILE_A4;
    if (now->usual_paper >= 0)
        return now->usual_paper;
    for (int i = 0; i < now->paper_count; i++)
        if (now->papers[i].width == a4->width && now->papers[i].height == a4->height)
            return i;
    return 0;
}

int tti_wishes_paper_number(const tti_wishes *wishes, const tti_abilities *now)
{
    const char *wish = tti_wish_of(wishes, "media");
    int count;
    const tti_paper *all = tti_papers_of(now, &count);

    if (wishes->own_width > 0)
        return -1;
    for (int i = 0; wish != NULL && i < count; i++)
        if (strcmp(all[i].name, wish) == 0)
            return i;
    return tti_wishes_usual_paper(now);
}

static int larger(int a, int b) { return a > b ? a : b; }

/* Nobody says what a printer needs around a paper of one's own. It is hardly more than the most
 * that it needs around the others. */
static tti_paper own_paper(const tti_wishes *wishes, const tti_abilities *now)
{
    tti_paper paper = {.label = "your own size", .width = wishes->own_width,
                       .height = wishes->own_height};

    for (int i = 0; now != NULL && i < now->paper_count; i++) {
        paper.left = larger(paper.left, now->papers[i].left);
        paper.right = larger(paper.right, now->papers[i].right);
        paper.above = larger(paper.above, now->papers[i].above);
        paper.below = larger(paper.below, now->papers[i].below);
    }
    if (!tti_paper_has_room(&paper))
        paper.left = paper.right = paper.above = paper.below = 0;
    return paper;
}

tti_paper tti_wishes_paper(const tti_wishes *wishes, const tti_abilities *now)
{
    int count;
    const tti_paper *all = tti_papers_of(now, &count);
    int number = tti_wishes_paper_number(wishes, now);

    if (number < 0)
        return own_paper(wishes, now);
    /* A printer that names no paper at all: something has to be there. */
    return count == 0 ? file_papers[FILE_A4] : all[number];
}

/* ---- Lengths in words ---- */

int tti_length_step(void) { return tti_has_inches() ? 254 : 100; }

static void length_without_unit(int length, char *text)
{
    int step = tti_length_step();
    int places = tti_has_inches() ? 2 : 1;

    tti_number_write(length / step + (length % step != 0), places, text);
}

void tti_length_say(int length, char *text, size_t size)
{
    char number[TTI_NUMBER_SIZE];

    length_without_unit(length, number);
    snprintf(text, size, "%s %s", number, tti_has_inches() ? "in" : "mm");
}

/* "210" and not "210,0". */
static void length_shortly(int length, char *text)
{
    size_t end;

    /* Papers are measured in one of the two units: 8.5 inches are 215.9 mm, and those exactly. */
    length_without_unit(length, text);
    end = strlen(text);
    while (end > 0 && text[end - 1] == '0')
        end--;
    if (end > 0 && (text[end - 1] == ',' || text[end - 1] == '.'))
        end--;
    text[end] = '\0';
}

void tti_paper_say(const tti_paper *paper, char *text, size_t size)
{
    char width[TTI_NUMBER_SIZE], height[TTI_NUMBER_SIZE];

    length_shortly(paper->width, width);
    length_shortly(paper->height, height);
    snprintf(text, size, "%s, %s x %s %s", paper->label, width, height,
             tti_has_inches() ? "in" : "mm");
    tti_text_repair(text);
}

/* ---- The pages on the paper ---- */

static int choose_pages(const tti_wishes *wishes, int current, tti_ranges *pages, char *words,
                        size_t size)
{
    if (wishes->what == TTI_WHAT_THESE && tti_ranges_read(pages, wishes->these, words, size))
        return 1;
    memset(pages, 0, sizeof *pages); /* what is left of a wrong text */
    tti_ranges_all(pages);
    if (wishes->what == TTI_WHAT_CURRENT && current > 0)
        pages->from[0] = pages->to[0] = current;
    return wishes->what != TTI_WHAT_THESE;
}

int tti_wishes_sheets(const tti_wishes *wishes, const tti_abilities *now, int count, int current,
                      tti_sheets *sheets, char *words, size_t size)
{
    tti_paper paper = tti_wishes_paper(wishes, now);
    int is_alone = wishes->a_side == 1;
    int is_possible;

    memset(sheets, 0, sizeof *sheets); /* they are compared as bytes */
    is_possible = choose_pages(wishes, current, &sheets->pages, words, size);
    sheets->which = wishes->which;
    /* The last one is not known before everything is drawn. */
    sheets->is_reversed = wishes->is_reversed && count != TTI_PRINT_NOT_KNOWN;
    sheets->has_both_sides = tti_wishes_turn(wishes, now) != TTI_TURN_NONE;
    sheets->a_side = wishes->a_side;
    sheets->order = wishes->order;
    sheets->has_frames = wishes->has_frames;
    sheets->is_fitted = is_alone && wishes->size == TTI_SIZE_FITTED;
    sheets->percent = is_alone && wishes->size == TTI_SIZE_OTHER ? wishes->percent : 100;
    sheets->is_landscape = wishes->is_landscape;
    sheets->is_upside_down = wishes->is_upside_down;
    sheets->paper_width = paper.width;
    sheets->paper_height = paper.height;
    sheets->needs[TTI_EDGE_LEFT] = paper.left;
    sheets->needs[TTI_EDGE_RIGHT] = paper.right;
    sheets->needs[TTI_EDGE_ABOVE] = paper.above;
    sheets->needs[TTI_EDGE_BELOW] = paper.below;
    memcpy(sheets->margins, wishes->margins, sizeof sheets->margins);
    return is_possible;
}

/* ---- The job ---- */

/* One or two digits, and then what comes after them. */
static int read_digits(const char **text, int most)
{
    int value = 0;
    int count = 0;

    for (; **text >= '0' && **text <= '9' && count < 3; count++)
        value = value * 10 + *(*text)++ - '0';
    return count == 0 || count > 2 || value > most ? -1 : value;
}

/* The next time that it is so late, or -1. */
static time_t next_time(int hours, int minutes, time_t now)
{
    struct tm here;
    time_t then;

    if (localtime_r(&now, &here) == NULL)
        return -1;
    here.tm_hour = hours;
    here.tm_min = minutes;
    here.tm_sec = 0;
    here.tm_isdst = -1; /* it can be summer time tomorrow, and not today */
    then = mktime(&here);
    if (then != (time_t)-1 && then <= now) {
        here.tm_mday++; /* a day has not always 24 hours */
        here.tm_hour = hours;
        here.tm_min = minutes;
        here.tm_isdst = -1;
        then = mktime(&here);
    }
    return then;
}

time_t tti_time_to_utc(const char *text, time_t now, char result[8])
{
    struct tm there;
    int hours, minutes;
    time_t then;

    text += strspn(text, " ");
    hours = read_digits(&text, 23);
    if (hours < 0 || (*text != ':' && *text != '.'))
        return 0;
    text++;
    minutes = read_digits(&text, 59);
    if (minutes < 0 || text[strspn(text, " ")] != '\0')
        return 0;
    if (result == NULL)
        return 1;
    then = next_time(hours, minutes, now);
    if (then == (time_t)-1 || gmtime_r(&then, &there) == NULL)
        return 0;
    snprintf(result, 8, "%02d:%02d", there.tm_hour % 24, there.tm_min % 60);
    return then;
}

/* As CUPS wants the name of a paper that has none, in hundredths of a millimetre. */
static void name_own_paper(int width, int height, char *text, size_t size)
{
    char all[60];

    snprintf(all, sizeof all, "%d.%02dx%d.%02dmm", width / 1000, width % 1000 / 10, height / 1000,
             height % 1000 / 10);
    snprintf(text, size, "custom_%s_%s", all, all);
}

static void add_setting(tti_job_settings *settings, const char *key, const char *value)
{
    if (value != NULL && *value != '\0')
        settings->all[settings->count++] = (tti_setting){key, value};
}

/* CUPS takes a time that is over for the one of tomorrow. So if making the pages has taken until
 * then, or almost, the job must not wait. */
static const char *time_for_cups(const char *until, time_t pressed, time_t at, char utc[8])
{
    enum { ALMOST = 5 }; /* seconds: handing it over takes a moment, too */
    time_t then = tti_time_to_utc(until, pressed, utc);

    return then == 0 ? until : then <= at + ALMOST ? "no-hold" : utc;
}

int tti_wishes_settings(const tti_wishes *wishes, const tti_abilities *now, time_t pressed,
                        time_t at, tti_job_settings *settings)
{
    enum { OF_OUR_OWN = 2 };

    memset(settings, 0, sizeof *settings);
    settings->all = calloc((size_t)(wishes->count + OF_OUR_OWN), sizeof *settings->all);
    if (settings->all == NULL)
        return TT_ERROR_MEMORY;
    if (wishes->own_width > 0) {
        name_own_paper(wishes->own_width, wishes->own_height, settings->media,
                       sizeof settings->media);
        add_setting(settings, "media", settings->media);
    } else if (now != NULL && now->paper_count > 0) {
        add_setting(settings, "media", tti_wishes_paper(wishes, now).name);
    }
    if (tti_option_of(now, "sides") != NULL)
        add_setting(settings, "sides", sides_of(wishes, now, tti_wishes_turn(wishes, now)));
    for (int i = 0; i < wishes->count; i++) {
        const tti_wish *wish = &wishes->others[i];
        const char *value = wish->value;
        if (strcmp(wish->key, "media") == 0 || strcmp(wish->key, "sides") == 0)
            continue;
        if (strcmp(wish->key, "job-hold-until") == 0)
            value = time_for_cups(value, pressed, at, settings->until);
        /* Also if it is empty: an account that is as usual was taken away then. */
        settings->all[settings->count++] = (tti_setting){wish->key, value};
    }
    return 0;
}

/* ---- What will happen ---- */

/* "3 pages", "1 sheet" */
static void add_count(char *text, size_t size, const char *before, int count, const char *what)
{
    size_t length = strlen(text);

    snprintf(text + length, size - length, "%s%d %s%s", before, count, what,
             count == 1 ? "" : "s");
}

static void add_words(char *text, size_t size, const char *before, const char *words)
{
    size_t length = strlen(text);

    snprintf(text + length, size - length, "%s%s", before, words);
}

static void add_time(char *text, size_t size, const char *until)
{
    static const char *const known[][2] = {
        {"evening", "tonight, after 18:00"}, {"weekend", "at the weekend"},
        {"indefinite", "when you release it"}, {"no-hold", "now"}, {"", "now"}};

    for (size_t i = 0; i < sizeof known / sizeof *known; i++)
        if (strcmp(until, known[i][0]) == 0) {
            add_words(text, size, ", ", known[i][1]);
            return;
        }
    /* A time, or something that somebody has set for this printer. */
    add_words(text, size, tti_time_to_utc(until, 0, NULL) ? ", at " : ", ", until);
}

static void add_job(const tti_wishes *wishes, const tti_abilities *now, const tti_sheets *sheets,
                    char *text, size_t size)
{
    int copies;

    if (sheets->has_both_sides)
        add_words(text, size, ", ", "both sides");
    if (tti_number_read(tti_wish_or_usual(wishes, now, "copies"), 0, &copies) && copies > 1)
        add_count(text, size, ", ", copies, "time");
    add_time(text, size, tti_wish_or_usual(wishes, now, "job-hold-until"));
}

void tti_wishes_say(const tti_wishes *wishes, const tti_abilities *now, const tti_sheets *sheets,
                    int count, char *text, size_t size)
{
    const char *paper = tti_wishes_paper(wishes, now).label;

    *text = '\0';
    if (count == TTI_PRINT_NOT_KNOWN) {
        add_words(text, size, "On ", paper);
    } else {
        int pages = tti_sheets_pages(sheets, count);
        if (pages == 0) {
            snprintf(text, size, count == 0 ? "There is no page to print."
                                            : "None of these pages exists.");
            return;
        }
        add_count(text, size, "", pages, "page");
        if (now != NULL)
            add_count(text, size, " on ", tti_sheets_sheets(sheets, count), "sheet");
        else if (sheets->a_side > 1)
            add_count(text, size, " on ", tti_sheets_sides(sheets, count), "side");
        add_words(text, size, " of ", paper);
    }
    if (now != NULL)
        add_job(wishes, now, sheets, text, size);
    if (count == TTI_PRINT_NOT_KNOWN)
        add_words(text, size, ". ", "How many pages it will be is not known yet");
    add_words(text, size, ".", "");
    tti_text_repair(text); /* it can be cut off in the middle of a letter */
}
