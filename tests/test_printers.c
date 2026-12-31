/* The helper that talks to CUPS, and what the library makes of its answers.
 * Usage: test_printers real           in with-cups.sh, with a printer "test"
 *        test_printers bad PROGRAM    with a helper that does everything wrong */
#include "check.h"
#include "drawing.h"
#include "event.h"
#include "face.h"
#include "pdf.h"
#include "printers.h"

#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static FILE *pdf;

static void sleep_ms(int time) { nanosleep(&(struct timespec){0, time * 1000000L}, NULL); }

/* The next news, or 0 after this time. */
static int wait_for_news(tti_printers *printers, int time)
{
    int64_t end = tti_clock_ms() + time;
    int news;

    while ((news = tti_printers_news(printers)) == TTI_PRINTERS_NOTHING && tti_clock_ms() < end)
        sleep_ms(5);
    return news;
}

/* Everything up to this one, which has to come. The list can end at any time. */
static void wait_for(tti_printers *printers, int wanted)
{
    int news;

    do
        news = wait_for_news(printers, 20000);
    while ((news == TTI_PRINTERS_FOUND || news == TTI_PRINTERS_LISTED) && wanted != news);
    if (wanted != news)
        fprintf(stderr, "%s\n", tti_printers_words(printers));
    CHECK(news == wanted);
}

/* A program that waits for its own children must not find any of ours. */
static void check_no_child(void)
{
    CHECK(waitpid(-1, NULL, WNOHANG) == -1 && errno == ECHILD);
}

/* ---- With CUPS ---- */

/* Three pages that look different from each side, and different if they are scaled or moved. */
static void make_pdf(void)
{
    static const tti_placed whole = {210000, 297000, 0, 0, 210000};
    tti_faces faces = {0};
    tti_drawing drawing = {0};
    tti_pdf *made = tti_pdf_new(pdf, &faces);
    int error;

    for (int page = 0; page < 3; page++) {
        tti_drawing_clear(&drawing);
        tti_drawing_add(&drawing, &(tti_drawn){.what = TTI_DRAWN_UNITS, .numbers = {210, 297}});
        tti_drawing_add(&drawing, &(tti_drawn){.what = TTI_DRAWN_BOX,
                                               .numbers = {20, 30, 50 + 40 * page, 20, 0, 0}});
        tti_drawing_add(&drawing, &(tti_drawn){.what = TTI_DRAWN_BOX,
                                               .numbers = {150, 240, 30, 30, 0, 0x808080}});
        tti_pdf_page(made, 210000, 297000);
        tti_pdf_draw(made, &drawing, &whole);
        tti_pdf_page_end(made);
    }
    tti_drawing_free(&drawing);
    tti_pdf_finish(made, "Three pages");
    CHECK(tti_pdf_error(made, &error) == 0 && fflush(pdf) == 0);
    tti_pdf_free(made);
}

/* For check_helper.sh, to compare it with what arrives. */
static void keep_pdf(void)
{
    char name[1000];
    FILE *copy;
    int byte;

    snprintf(name, sizeof name, "%s/sent.pdf", getenv("CUPS_ROOT"));
    copy = fopen(name, "wb");
    CHECK(copy != NULL);
    rewind(pdf);
    while (copy != NULL && (byte = getc(pdf)) != EOF)
        putc(byte, copy);
    CHECK(copy != NULL && fclose(copy) == 0);
}

static void check_abilities(const tti_printers *printers)
{
    const tti_abilities *now = tti_printers_abilities(printers);
    const tti_option *sides = tti_printers_option(printers, "sides");
    const tti_option *copies = tti_printers_option(printers, "copies");
    const tti_option *source = tti_printers_option(printers, "media-source");
    int found = -1;

    CHECK(now->state == 3 && now->takes_jobs && now->waiting == 0);
    for (int i = 0; i < now->paper_count; i++)
        if (strcmp(now->papers[i].name, "iso_a4_210x297mm") == 0)
            found = i;
    CHECK(found >= 0 && now->usual_paper >= 0);
    CHECK(strcmp(now->papers[found].label, "A4") == 0);
    CHECK(now->papers[found].width == 210000 && now->papers[found].height == 297000);
    CHECK(now->papers[found].left > 0 && now->papers[found].left < 10000);
    CHECK(sides != NULL && sides->count == 3 && strcmp(sides->usual, "one-sided") == 0);
    CHECK(strcmp(now->offers[sides->first].value, "one-sided") == 0);
    CHECK(copies != NULL && copies->least == 1 && copies->most > 1 && copies->count == 0);
    CHECK(source != NULL && source->count > 1);
    /* The library arranges these itself. */
    CHECK(tti_printers_option(printers, "number-up") == NULL);
    CHECK(tti_printers_option(printers, "page-ranges") == NULL);
    CHECK(tti_printers_option(printers, "media") == NULL);
}

static void check_real(void)
{
    static const tti_setting settings[] = {
        {"copies", "2"},           {"sides", "two-sided-short-edge"}, {"media", "iso_a4_210x297mm"},
        {"media-source", "manual"}, {"job-hold-until", "no-hold"}};
    tti_printers *printers;
    const tti_printer *all;
    int count;
    int printer = atoi(getenv("CUPS_PRINTER"));

    make_pdf();
    keep_pdf();
    printers = tti_printers_start(fileno(pdf));
    wait_for(printers, TTI_PRINTERS_LISTED);
    all = tti_printers_all(printers, &count);
    CHECK(count == 1 && strcmp(all[0].name, "test") == 0);
    CHECK(tti_printers_about(printers, "test") == 0);
    wait_for(printers, TTI_PRINTERS_KNOWN);
    check_abilities(printers);
    CHECK(tti_printers_check(printers, "test", settings, 5) == 0);
    wait_for(printers, TTI_PRINTERS_CHECKED);
    tti_printers_conflicts(printers, &count);
    CHECK(count == 0);
    CHECK(tti_printers_print(printers, "test", "A title\nwith two lines", settings, 5) == 0);
    wait_for(printers, TTI_PRINTERS_PRINTED);
    CHECK(tti_printers_job(printers) == 1);

    /* Now one that is not there. */
    CHECK(tti_printers_about(printers, "nowhere") == 0);
    wait_for(printers, TTI_PRINTERS_NOT_KNOWN);
    CHECK(strstr(tti_printers_words(printers), "does not exist") != NULL);
    tti_printers_stop(printers);

    /* A printer that hangs: CUPS still knows what it has said before. */
    CHECK(kill(printer, SIGSTOP) == 0);
    printers = tti_printers_start(fileno(pdf));
    CHECK(tti_printers_about(printers, "test") == 0);
    wait_for(printers, TTI_PRINTERS_KNOWN);
    CHECK(kill(printer, SIGCONT) == 0);
    tti_printers_stop(printers);

    /* No CUPS at all. */
    setenv("CUPS_SERVER", "/nowhere/socket", 1);
    printers = tti_printers_start(fileno(pdf));
    wait_for(printers, TTI_PRINTERS_NO_LIST);
    CHECK(strstr(tti_printers_words(printers), "Is it running?") != NULL);
    tti_printers_stop(printers);
}

/* ---- With a bad helper ---- */

static tti_printers *start_bad(const char *how)
{
    tti_printers *printers;

    setenv("BAD_HELPER", how, 1);
    printers = tti_printers_start(fileno(pdf));
    CHECK(printers != NULL);
    return printers;
}

/* These never say what they should. The window goes on, and another question works. */
static void check_silence(const char *how)
{
    tti_printers *printers = start_bad(how);
    int64_t before = tti_clock_ms();

    CHECK(wait_for_news(printers, 200) == TTI_PRINTERS_NOTHING);
    setenv("BAD_HELPER", "liar", 1);
    CHECK(tti_printers_about(printers, "first") == 0);
    CHECK(tti_printers_about(printers, "second") == 0); /* the first is forgotten */
    wait_for(printers, TTI_PRINTERS_KNOWN);
    tti_printers_stop(printers);
    CHECK(tti_clock_ms() - before < 10000);
}

static void check_end(const char *how, int found)
{
    tti_printers *printers = start_bad(how);
    int count;

    wait_for(printers, TTI_PRINTERS_NO_LIST);
    CHECK(strstr(tti_printers_words(printers), "twotone-print") != NULL);
    tti_printers_all(printers, &count);
    CHECK(count == found);
    CHECK(wait_for_news(printers, 50) == TTI_PRINTERS_NOTHING); /* only once */
    tti_printers_stop(printers);
}

/* It never stops talking. The program that waits for it has other things to do as well. */
static void check_flood(void)
{
    tti_printers *printers = start_bad("flood");
    int64_t before = tti_clock_ms();
    int news = TTI_PRINTERS_NOTHING;

    CHECK(tti_printers_about(printers, "it") == 0);
    while (news != TTI_PRINTERS_NOT_KNOWN && news != TTI_PRINTERS_NO_LIST &&
           tti_clock_ms() - before < 10000) {
        int64_t start = tti_clock_ms();
        news = tti_printers_news(printers);
        CHECK(tti_clock_ms() - start < 1000);
        sleep_ms(1);
    }
    CHECK(strstr(tti_printers_words(printers), "never stops talking") != NULL);
    tti_printers_stop(printers);
}

/* Nobody wants to know it any more. The printers are found nevertheless. */
static void check_forgotten(void)
{
    tti_printers *printers = start_bad("liar");

    tti_printers_forget(printers); /* nothing is asked */
    CHECK(tti_printers_about(printers, "it") == 0);
    tti_printers_forget(printers);
    wait_for(printers, TTI_PRINTERS_LISTED);
    CHECK(wait_for_news(printers, 100) == TTI_PRINTERS_NOTHING);
    CHECK(tti_printers_about(printers, "it") == 0);
    wait_for(printers, TTI_PRINTERS_KNOWN);
    tti_printers_stop(printers);
}

static void check_many(void)
{
    tti_printers *printers = start_bad("many");
    const tti_printer *all;
    int count;

    wait_for(printers, TTI_PRINTERS_LISTED);
    all = tti_printers_all(printers, &count);
    CHECK(count == 1000 && strcmp(all[999].label, "Printer 999") == 0);
    tti_printers_stop(printers);
}

static void check_lies(void)
{
    static const tti_setting settings[] = {{"speed", "fast"}};
    tti_printers *printers = start_bad("liar");
    const tti_abilities *now;
    int count;

    wait_for(printers, TTI_PRINTERS_LISTED);
    CHECK(tti_printers_about(printers, "it") == 0);
    wait_for(printers, TTI_PRINTERS_KNOWN);
    now = tti_printers_abilities(printers);
    CHECK(now->state == 0 && now->takes_jobs && now->waiting == 0);
    CHECK(now->paper_count == 1 && now->usual_paper == 0 && now->papers[0].width == 210000);
    CHECK(now->own_most[0] == 0 && now->option_count == 1 && now->offer_count == 1);
    CHECK(now->options[0].count == 1 && now->options[0].first == 0 && now->options[0].most == 0);
    CHECK(strcmp(now->options[0].label, "speed") == 0 && now->options[0].usual[0] == '\0');
    CHECK(wait_for_news(printers, 50) == TTI_PRINTERS_NOTHING); /* what nobody has asked */
    CHECK(tti_printers_check(printers, "it", settings, 1) == 0);
    wait_for(printers, TTI_PRINTERS_NOT_CHECKED);
    CHECK(tti_printers_print(printers, "it", "", settings, 1) == 0);
    wait_for(printers, TTI_PRINTERS_PRINTED);
    CHECK(tti_printers_job(printers) == -1);
    tti_printers_conflicts(printers, &count);
    CHECK(count == 1);
    tti_printers_stop(printers);
}

static void check_question(void)
{
    static char long_text[20000];
    tti_printers *printers = start_bad("liar");
    tti_setting setting = {"key", long_text};

    memset(long_text, 'x', sizeof long_text - 1);
    CHECK(tti_printers_print(printers, "it", "", &setting, 1) == TT_ERROR_VALUE);
    CHECK(tti_printers_about(printers, long_text) == TT_ERROR_VALUE);
    CHECK(tti_printers_about(printers, "it") == 0);
    tti_printers_stop(printers);
}

static void check_bad(void)
{
    check_silence("mute");
    check_silence("silent");
    check_end("wrong", 0);
    check_end("ends", 1);
    check_end("endless", 0);
    check_many();
    check_flood();
    check_forgotten();
    check_lies();
    check_question();
    for (int i = 0; i < 20; i++) { /* whatever is in it */
        tti_printers *printers = start_bad("noise");
        wait_for_news(printers, i % 2 ? 1000 : 10);
        CHECK(tti_printers_about(printers, "it") == 0);
        wait_for_news(printers, i % 2 ? 1000 : 10);
        tti_printers_stop(printers);
    }
    setenv("TT_PRINT_HELPER", "/nowhere/twotone-print", 1);
    check_end("", 0);
    setenv("TT_PRINT_HELPER", "/", 1); /* that is no program */
    check_end("", 0);
}

int main(int count, char **arguments)
{
    pdf = tmpfile();
    if (count < 2 || pdf == NULL || tti_events_start() != 0)
        return 2;
    if (strcmp(arguments[1], "real") == 0)
        check_real();
    else if (count > 2 && setenv("TT_PRINT_HELPER", arguments[2], 1) == 0)
        check_bad();
    sleep_ms(300); /* the last threads end by themselves */
    check_no_child();
    fclose(pdf);
    tti_events_stop();
    return CHECK_RESULT();
}
