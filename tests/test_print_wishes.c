/* What the user wants of a print: what a printer does not offer is taken back, and the job, the
 * pages and the line in words follow from the rest. */
#include "check.h"
#include "print_wishes.h"
#include "twotone.h"

#include <stdlib.h>
#include <string.h>

static tti_offer offers[] = {
    {"one-sided", "Off"}, {"two-sided-long-edge", "On"}, {"two-sided-short-edge", "On, short"},
    {"no-hold", "No"}, {"evening", "Evening"}, {"weekend", "Weekend"}, {"indefinite", "On hold"},
    {"none", "None"}, {"secret", "Secret"}, {"tray-1", "Tray 1"}, {"auto", "Automatic"},
};
static tti_option options[] = {
    {.key = "sides", .label = "Sides", .usual = "one-sided", .first = 0, .count = 3},
    {.key = "job-hold-until", .label = "Hold", .usual = "no-hold", .first = 3, .count = 4},
    {.key = "job-sheets", .label = "Covers", .usual = "none", .first = 7, .count = 2},
    {.key = "media-source", .label = "Tray", .usual = "auto", .first = 9, .count = 2},
    {.key = "copies", .label = "Copies", .usual = "1", .least = 1, .most = 99},
    {.key = "job-account-id", .label = "Account", .usual = "", .is_text = 1},
};
static tti_paper papers[] = {
    {"iso_a5_148x210mm", "A5", 148000, 210000, 4000, 4000, 4000, 4000},
    {"iso_a4_210x297mm", "A4", 210000, 297000, 3000, 3000, 5000, 6000},
};
static const tti_abilities printer = {
    .state = 3, .takes_jobs = 1, .papers = papers, .paper_count = 2, .usual_paper = -1,
    .own_least = {50000, 50000}, .own_most = {216000, 1000000},
    .options = options, .option_count = 6, .offers = offers, .offer_count = 11};
/* It says that it prints on one side only, or that it can turn the paper over at one edge. */
static tti_option one_edge = {.key = "sides", .label = "Sides", .usual = "one-sided", .count = 1};
static const tti_abilities simple = {.takes_jobs = 1, .papers = papers, .paper_count = 1,
                                     .options = &one_edge, .option_count = 1,
                                     .offers = offers, .offer_count = 11};
static const tti_abilities poor = {.takes_jobs = 1, .papers = papers, .paper_count = 1};

static tti_wishes wishes;

static const char *line(const tti_abilities *now, int count, int current)
{
    static char text[300];
    tti_sheets sheets;

    if (tti_wishes_sheets(&wishes, now, count, current, &sheets, text, sizeof text))
        tti_wishes_say(&wishes, now, &sheets, count, text, sizeof text);
    return text;
}

static int says(const char *text, const char *wanted)
{
    if (strcmp(text, wanted) != 0)
        fprintf(stderr, "\"%s\" and not \"%s\"\n", text, wanted);
    return strcmp(text, wanted) == 0;
}

/* What CUPS would get, or "nothing". */
static const char *sent_at(const tti_abilities *now, const char *key, time_t pressed, time_t at)
{
    static char value[100];
    char words[100];
    tti_sheets sheets;
    tti_job_settings settings;

    strcpy(value, "nothing");
    CHECK(tti_wishes_sheets(&wishes, now, 3, 0, &sheets, words, sizeof words));
    CHECK(tti_wishes_settings(&wishes, now, pressed, at, &settings) == 0);
    for (int i = 0; i < settings.count; i++)
        if (strcmp(settings.all[i].key, key) == 0) {
            CHECK(strcmp(value, "nothing") == 0); /* once */
            snprintf(value, sizeof value, "%s", settings.all[i].value);
        }
    free(settings.all);
    return value;
}

static const char *sent(const tti_abilities *now, const char *key)
{
    return sent_at(now, key, 0, 0);
}

static void start(void)
{
    tti_wishes_free(&wishes);
    tti_wishes_start(&wishes, "notes.txt");
}

static void check_table(void)
{
    start();
    CHECK(tti_wish_of(&wishes, "copies") == NULL && tti_wish_set(&wishes, "copies", NULL) == 0);
    CHECK(tti_wish_set(&wishes, "copies", "2") == 0 && tti_wish_set(&wishes, "x", "y") == 0);
    CHECK(tti_wish_set(&wishes, "copies", tti_wish_of(&wishes, "copies")) == 0);
    CHECK(tti_wish_set(&wishes, "copies", "3") == 0 && wishes.count == 2);
    CHECK(says(tti_wish_of(&wishes, "copies"), "3") && says(tti_wish_of(&wishes, "x"), "y"));
    CHECK(tti_wish_set(&wishes, "copies", NULL) == 0 && wishes.count == 1);
    CHECK(says(tti_wish_or_usual(&wishes, &printer, "copies"), "1"));
    CHECK(says(tti_wish_or_usual(&wishes, NULL, "copies"), ""));
    for (int i = 0; i < 300; i++) {
        char key[20];
        snprintf(key, sizeof key, "key%d", i);
        CHECK(tti_wish_set(&wishes, key, "") == (i < 249 ? 0 : TT_ERROR_FULL));
    }
}

/* What the tabs ask for. A wish for what is usual is no wish: at another printer, something else
 * may be usual. */
static void check_offers(void)
{
    static char *const usual[] = {"one-sided", "two-sided-long-edge", "two-sided-short-edge"};
    static const int turns[] = {TTI_TURN_NONE, TTI_TURN_BOOK, TTI_TURN_CALENDAR};
    int least[2], most[2], count;

    start();
    CHECK(tti_wish_choose(&wishes, &printer, "job-sheets", "secret") == 0 && wishes.count == 1);
    CHECK(tti_wish_choose(&wishes, &printer, "job-sheets", "none") == 0 && wishes.count == 0);
    CHECK(tti_wish_choose(&wishes, NULL, "job-sheets", "none") == 0 && wishes.count == 1);
    CHECK(tti_option_of(&printer, "copies") == &options[4]);
    CHECK(tti_option_of(&printer, "copy") == NULL && tti_option_of(NULL, "copies") == NULL);
    CHECK(tti_is_offered(&printer, "media-source", "tray-1"));
    CHECK(!tti_is_offered(&printer, "media-source", "tray"));
    CHECK(!tti_is_offered(&printer, "media-source", "secret")); /* of another option */
    CHECK(!tti_is_offered(&poor, "media-source", "auto") && !tti_is_offered(NULL, "sides", ""));

    CHECK(tti_papers_of(&printer, &count) == papers && count == 2);
    CHECK(tti_papers_of(NULL, &count) != NULL && count > 2);
    CHECK(tti_own_paper(&printer, least, most) && least[1] == 50000 && most[0] == 216000);
    CHECK(tti_own_paper(NULL, least, most) && least[0] > 0 && least[0] < most[0]);
    CHECK(!tti_own_paper(&poor, least, most));

    for (int i = 0; i < 3; i++) {
        options[0].usual = usual[i];
        start();
        CHECK(tti_wishes_turn(&wishes, &printer) == turns[i]);
        wishes.turn = TTI_TURN_CALENDAR;
        CHECK(tti_wishes_turn(&wishes, &printer) == TTI_TURN_CALENDAR);
        CHECK(tti_wishes_turn(&wishes, &poor) == TTI_TURN_NONE); /* it prints one side only */
    }
    options[0].usual = usual[0];

    start();
    CHECK(!tti_wishes_time_is_wrong(&wishes, &printer));
    CHECK(tti_wish_set(&wishes, "job-hold-until", "weekend") == 0);
    CHECK(!tti_wishes_time_is_wrong(&wishes, &printer));
    CHECK(tti_wish_set(&wishes, "job-hold-until", "22:30") == 0);
    CHECK(!tti_wishes_time_is_wrong(&wishes, &printer));
    CHECK(tti_wish_set(&wishes, "job-hold-until", "24:30") == 0);
    CHECK(tti_wishes_time_is_wrong(&wishes, &printer));
    CHECK(!tti_wishes_time_is_wrong(&wishes, NULL)); /* a file is never held back */
}

/* Another printer: what it does not have is taken back, and only that. */
static void check_fit(void)
{
    static const char *const good[][2] = {
        {"media", "iso_a5_148x210mm"}, {"job-sheets", "secret,none"}, {"job-sheets", "secret"},
        {"job-hold-until", "7:05"}, {"job-hold-until", "weekend"}, {"copies", "99"},
        {"job-account-id", "whatever, really"}, {"media-source", "tray-1"}};
    static const char *const bad[][2] = {
        {"media", "iso_a3_297x420mm"}, {"job-sheets", "secret,"}, {"job-sheets", ",secret"},
        {"job-sheets", "secret,none,none"}, {"job-sheets", ""}, {"job-hold-until", "24:00"},
        {"job-hold-until", "soon"}, {"copies", "100"}, {"copies", "0"}, {"copies", "two"},
        {"media-source", "tray"}, {"media-source", "tray-10"}, {"colour", "red"}};

    for (size_t i = 0; i < sizeof good / sizeof *good; i++) {
        start();
        CHECK(tti_wish_set(&wishes, good[i][0], good[i][1]) == 0);
        tti_wishes_fit(&wishes, &printer);
        CHECK(tti_wish_of(&wishes, good[i][0]) != NULL);
    }
    /* A name is as long as the field for it lets the user type. */
    for (int i = 0; i < 2; i++) {
        char account[TTI_JOB_NAME_MOST + 2];
        memset(account, 'x', sizeof account);
        account[TTI_JOB_NAME_MOST + i] = '\0';
        start();
        CHECK(tti_wish_set(&wishes, "job-account-id", account) == 0);
        tti_wishes_fit(&wishes, &printer);
        CHECK(wishes.count == !i);
    }
    start();
    CHECK(tti_wish_set(&wishes, "media-source", "tray-1") == 0);
    /* For a file, only the size of the paper counts. */
    wishes.own_width = wishes.own_height = 100000;
    tti_wishes_fit(&wishes, NULL);
    CHECK(wishes.own_width == 100000 && wishes.count == 1);
    wishes.own_width = 10000;
    tti_wishes_fit(&wishes, NULL);
    CHECK(wishes.own_width == 0 && wishes.count == 1);
    start();
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        CHECK(tti_wish_set(&wishes, bad[i][0], bad[i][1]) == 0);
        CHECK(tti_wish_set(&wishes, "job-account-id", "mine") == 0);
        tti_wishes_fit(&wishes, &printer);
        CHECK(tti_wish_of(&wishes, bad[i][0]) == NULL && wishes.count == 1);
    }
    wishes.own_width = 216000;
    wishes.own_height = 1000000;
    tti_wishes_fit(&wishes, &printer);
    CHECK(wishes.own_width == 216000 && wishes.count == 1);
    wishes.own_height++;
    tti_wishes_fit(&wishes, &printer);
    CHECK(wishes.own_width == 0 && wishes.own_height == 0);
    wishes.own_width = wishes.own_height = 100000;
    tti_wishes_fit(&wishes, &poor);
    CHECK(wishes.own_width == 0 && wishes.count == 0);
}

static void check_papers(void)
{
    char text[100];
    tti_paper paper;
    tti_sheets sheets;

    start();
    CHECK(says(tti_wishes_paper(&wishes, &printer).label, "A4"));
    CHECK(says(tti_wishes_paper(&wishes, &poor).label, "A5"));
    CHECK(says(sent(&printer, "media"), "iso_a4_210x297mm"));
    CHECK(tti_wish_set(&wishes, "media", "iso_a5_148x210mm") == 0);
    CHECK(says(sent(&printer, "media"), "iso_a5_148x210mm"));
    paper = tti_wishes_paper(&wishes, NULL); /* the same one in a file */
    CHECK(paper.width == 148000 && paper.left == 0);
    wishes.own_width = 100500;
    wishes.own_height = 60000;
    CHECK(tti_wishes_paper_number(&wishes, &printer) == -1);
    CHECK(says(sent(&printer, "media"), "custom_100.50x60.00mm_100.50x60.00mm"));
    paper = tti_wishes_paper(&wishes, &printer);
    CHECK(paper.left == 4000 && paper.above == 5000 && paper.below == 6000);
    tti_paper_say(&paper, text, sizeof text);
    CHECK(says(text, "your own size, 100.5 x 60 mm"));
    /* The user empties the account that is usual there: that is not the same as saying nothing. */
    start();
    options[5].usual = "mine";
    CHECK(says(sent(&printer, "job-account-id"), "nothing"));
    CHECK(tti_wish_choose(&wishes, &printer, "job-account-id", "") == 0);
    CHECK(says(sent(&printer, "job-account-id"), ""));
    options[5].usual = "";
    /* A printer that knows no paper at all is no reason to stop. */
    start();
    CHECK(says(tti_wishes_paper(&wishes, &(tti_abilities){.usual_paper = -1}).label, "A4"));
    CHECK(says(sent(&(tti_abilities){.usual_paper = -1}, "media"), "nothing"));
    CHECK(tti_wishes_sheets(&wishes, &printer, 3, 0, &sheets, text, sizeof text));
    CHECK(sheets.margins[TTI_EDGE_LEFT] == 20000 && sheets.margins[TTI_EDGE_RIGHT] == 10000);
    CHECK(sheets.needs[TTI_EDGE_BELOW] == 6000 && sheets.paper_height == 297000);
}

static void check_country(void)
{
    tti_paper letter = {.label = "US Letter", .width = 215900, .height = 279400};
    char text[100];

    start();
    setenv("LANG", "en_US.UTF-8", 1);
    CHECK(tti_has_inches() && tti_length_step() == 254);
    CHECK(says(tti_wishes_paper(&wishes, NULL).label, "US Letter"));
    tti_paper_say(&letter, text, sizeof text);
    CHECK(says(text, "US Letter, 8.5 x 11 in"));
    tti_length_say(4200, text, sizeof text);
    CHECK(says(text, "0.17 in"));
    setenv("LC_MEASUREMENT", "lt_LT.UTF-8", 1);
    CHECK(!tti_has_inches() && says(tti_wishes_paper(&wishes, NULL).label, "US Letter"));
    tti_paper_say(&letter, text, sizeof text);
    CHECK(says(text, "US Letter, 215.9 x 279.4 mm"));
    setenv("LC_ALL", "en_CA", 1);
    CHECK(!tti_has_inches() && says(tti_wishes_paper(&wishes, NULL).label, "US Letter"));
    setenv("LC_ALL", "C", 1);
    CHECK(!tti_has_inches() && says(tti_wishes_paper(&wishes, NULL).label, "A4"));
    tti_length_say(4210, text, sizeof text); /* rather too much than too little */
    CHECK(says(text, "4.3 mm"));
    unsetenv("LC_MEASUREMENT");
}

/* A printer that cannot do it is not asked for it, and nothing else is promised. */
static void check_one_side(void)
{
    start();
    wishes.turn = TTI_TURN_BOOK;
    CHECK(says(sent(&simple, "sides"), "one-sided"));
    CHECK(says(line(&simple, 3, 0), "3 pages on 3 sheets of A5, now."));
    CHECK(!tti_wishes_can_turn(&wishes, &simple, TTI_TURN_BOOK) &&
          !tti_wishes_can_turn(&wishes, &simple, TTI_TURN_CALENDAR));
    tti_wishes_fit(&wishes, &printer);
    CHECK(wishes.turn == TTI_TURN_BOOK);
    tti_wishes_fit(&wishes, NULL);
    CHECK(wishes.turn == TTI_TURN_BOOK);
    tti_wishes_fit(&wishes, &simple);
    CHECK(wishes.turn == TTI_TURN_USUAL);

    one_edge.count = 2; /* the long one */
    CHECK(tti_wishes_can_turn(&wishes, &simple, TTI_TURN_BOOK) &&
          !tti_wishes_can_turn(&wishes, &simple, TTI_TURN_CALENDAR));
    wishes.turn = TTI_TURN_BOOK;
    wishes.is_landscape = 1;
    CHECK(says(sent(&simple, "sides"), "one-sided"));
    wishes.is_landscape = 0;
    CHECK(says(sent(&simple, "sides"), "two-sided-long-edge"));
    /* Not on a wide paper of the user's own, but this printer has none, so it is taken back. */
    wishes.own_width = 200000;
    wishes.own_height = 100000;
    CHECK(!tti_wishes_can_turn(&wishes, &simple, TTI_TURN_BOOK));
    tti_wishes_fit(&wishes, &simple);
    CHECK(wishes.own_width == 0 && wishes.turn == TTI_TURN_BOOK);
    one_edge.count = 1;
}

/* Which edge a sheet is turned at. */
static void check_sides(void)
{
    static const struct {
        int a_side, is_landscape, turn;
        const char *wanted;
    } all[] = {{1, 0, TTI_TURN_BOOK, "two-sided-long-edge"},
               {1, 1, TTI_TURN_BOOK, "two-sided-short-edge"},
               {1, 0, TTI_TURN_CALENDAR, "two-sided-short-edge"},
               {1, 1, TTI_TURN_CALENDAR, "two-sided-long-edge"},
               {2, 0, TTI_TURN_BOOK, "two-sided-short-edge"}, /* two pages: it lies across */
               {2, 1, TTI_TURN_BOOK, "two-sided-long-edge"},
               {1, 1, TTI_TURN_NONE, "one-sided"}};

    start();
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) {
        wishes.a_side = all[i].a_side;
        wishes.is_landscape = all[i].is_landscape;
        wishes.turn = all[i].turn;
        CHECK(says(sent(&printer, "sides"), all[i].wanted));
    }
    /* A paper that is wider than high, such as an envelope. */
    wishes = (tti_wishes){.a_side = 1, .turn = TTI_TURN_BOOK, .own_width = 200000,
                          .own_height = 100000};
    CHECK(says(sent(&printer, "sides"), "two-sided-short-edge"));
    wishes.own_width = 0;
    CHECK(says(sent(&poor, "sides"), "nothing"));
}

static const char *utc(const char *text, time_t now)
{
    static char result[8];

    return tti_time_to_utc(text, now, result) ? result : "";
}

/* The user's time, across midnight and the change to summer time. */
static void check_times(void)
{
    static const char *const wrong[] = {"", "7", "24:00", "7:60", "7:", ":30", "007:30", "7:030",
                                        "7:30h", "-7:30", "7 :30", "evening"};
    enum { NOON = 1767178800 }; /* 2025-12-31 11:00 in Greenwich */
    enum { BEFORE_SUMMER = 1774738800 }; /* 2026-03-28 23:00 there: 1:00 on the 29th in Vilnius */

    setenv("TZ", "EET-2EEST,M3.5.0/3,M10.5.0/4", 1);
    CHECK(says(utc("22:30", NOON), "20:30") && says(utc(" 1.05 ", NOON), "23:05"));
    CHECK(says(utc("7:05", NOON), "05:05") && says(utc("13:00", NOON), "11:00"));
    CHECK(says(utc("2:59", BEFORE_SUMMER), "00:59")); /* a minute later it is 4:00 */
    CHECK(says(utc("4:00", BEFORE_SUMMER), "01:00"));
    CHECK(says(utc("0:30", BEFORE_SUMMER), "21:30")); /* tomorrow, and in summer */
    for (size_t i = 0; i < sizeof wrong / sizeof *wrong; i++)
        CHECK(!tti_time_to_utc(wrong[i], NOON, NULL));
    start();
    CHECK(tti_wish_set(&wishes, "job-hold-until", "2:00") == 0);
    CHECK(says(sent(&printer, "job-hold-until"), "00:00"));
    CHECK(says(line(&printer, 1, 0), "1 page on 1 sheet of A4, at 2:00."));

    /* It is pressed ten seconds before that time, and the pages take a while. */
    CHECK(tti_wish_set(&wishes, "job-hold-until", "13:00") == 0);
    CHECK(says(sent_at(&printer, "job-hold-until", NOON - 10, NOON - 10), "11:00"));
    CHECK(says(sent_at(&printer, "job-hold-until", NOON - 10, NOON - 6), "11:00"));
    CHECK(says(sent_at(&printer, "job-hold-until", NOON - 10, NOON - 5), "no-hold"));
    CHECK(says(sent_at(&printer, "job-hold-until", NOON - 10, NOON + 3600), "no-hold"));
    CHECK(says(sent_at(&printer, "job-hold-until", NOON, NOON + 3600), "11:00")); /* tomorrow */
    CHECK(tti_wish_set(&wishes, "job-hold-until", "weekend") == 0);
    CHECK(says(sent_at(&printer, "job-hold-until", NOON, NOON + 3600), "weekend"));
    unsetenv("TZ");
}

static void check_line(void)
{
    tti_sheets sheets;
    char words[100];

    start();
    CHECK(says(line(&printer, 3, 0), "3 pages on 3 sheets of A4, now."));
    wishes.turn = TTI_TURN_BOOK;
    CHECK(says(line(&printer, 3, 0), "3 pages on 2 sheets of A4, both sides, now."));
    CHECK(says(line(&printer, TTI_PRINT_NOT_KNOWN, 0),
               "On A4, both sides, now. How many pages it will be is not known yet."));
    CHECK(says(line(NULL, 3, 0), "3 pages of A4."));
    wishes.is_reversed = 1; /* nobody knows which one is the last */
    CHECK(tti_wishes_sheets(&wishes, NULL, TTI_PRINT_NOT_KNOWN, 0, &sheets, words, sizeof words));
    CHECK(!sheets.is_reversed);
    CHECK(tti_wishes_sheets(&wishes, NULL, 3, 0, &sheets, words, sizeof words));
    CHECK(sheets.is_reversed);
    wishes.a_side = 4;
    CHECK(says(line(NULL, 5, 0), "5 pages on 2 sides of A4."));
    wishes.a_side = 1;
    CHECK(tti_wish_set(&wishes, "copies", "2") == 0);
    CHECK(tti_wish_set(&wishes, "job-hold-until", "evening") == 0);
    CHECK(says(line(&printer, 1, 0),
               "1 page on 1 sheet of A4, both sides, 2 times, tonight, after 18:00."));
    start();
    wishes.what = TTI_WHAT_CURRENT;
    CHECK(says(line(&printer, 9, 4), "1 page on 1 sheet of A4, now."));
    CHECK(says(line(&printer, 9, 0), "9 pages on 9 sheets of A4, now."));
    wishes.what = TTI_WHAT_THESE;
    strcpy(wishes.these, "1-3, 5, 9-");
    CHECK(says(line(&printer, 10, 0), "6 pages on 6 sheets of A4, now."));
    wishes.which = TTI_PAGES_EVEN;
    CHECK(says(line(&printer, 10, 0), "2 pages on 2 sheets of A4, now."));
    CHECK(says(line(&printer, 1, 0), "None of these pages exists."));
    CHECK(says(line(&printer, 0, 0), "There is no page to print."));
    strcpy(wishes.these, "");
    CHECK(says(line(&printer, 3, 0), "Which pages? Such as 1-3, 5, 9-"));
    strcpy(wishes.these, "1, abc");
    CHECK(strstr(line(&printer, 3, 0), "abc") != NULL);
}

int main(void)
{
    /* So that the numbers look the same everywhere. */
    setenv("LC_ALL", "C", 1);
    check_table();
    check_offers();
    check_fit();
    check_papers();
    setenv("LC_ALL", "", 1);
    setenv("LC_NUMERIC", "C", 1);
    unsetenv("LC_PAPER");
    unsetenv("LC_MEASUREMENT");
    check_country();
    check_one_side();
    check_sides();
    check_times();
    check_line();
    tti_wishes_free(&wishes);
    return CHECK_RESULT();
}
