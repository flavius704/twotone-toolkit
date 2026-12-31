/* What the user wants of a print, and what follows from it: the pages on the paper, the settings
 * of the job, and the line that says all that in words. Nothing in here knows a window.
 *
 * Lengths are thousandths of a millimetre. */
#ifndef TTI_PRINT_WISHES_H
#define TTI_PRINT_WISHES_H

#include "print_sheets.h"
#include "printers.h"

#include <time.h>

enum { TTI_WHAT_ALL, TTI_WHAT_CURRENT, TTI_WHAT_SELECTION, TTI_WHAT_THESE };
/* Both sides, and how to turn over. */
enum { TTI_TURN_USUAL, TTI_TURN_NONE, TTI_TURN_BOOK, TTI_TURN_CALENDAR };
enum { TTI_SIZE_AS_IS, TTI_SIZE_FITTED, TTI_SIZE_OTHER };
enum { TTI_THESE_MOST = 300, TTI_JOB_NAME_MOST = 255 };

typedef struct {
    char *key, *value;
} tti_wish;

typedef struct {
    int what;                       /* TTI_WHAT_ALL and so on */
    char these[TTI_THESE_MOST + 1]; /* "1-3, 5, 9-" */
    int which;                      /* TTI_PAGES_ALL and so on */
    int is_reversed;
    int is_landscape, is_upside_down;
    int margins[TTI_EDGES];
    int own_width, own_height; /* a paper that is in no list, or 0 */
    int turn, a_side, order, has_frames;
    int size, percent;
    char name[TTI_JOB_NAME_MOST + 1]; /* of the job */
    /* Everything else, as CUPS calls it: only what is not as usual. A time to print at is
     * the one of the user, not the one in Greenwich. */
    tti_wish *others;
    int count;
} tti_wishes;

void tti_wishes_start(tti_wishes *wishes, const char *name);
void tti_wishes_free(tti_wishes *wishes);

/* NULL: as usual. */
const char *tti_wish_of(const tti_wishes *wishes, const char *key);
/* 0, or an error. NULL takes it back. */
int tti_wish_set(tti_wishes *wishes, const char *key, const char *value);
/* The same, but what is usual there is no wish. */
int tti_wish_choose(tti_wishes *wishes, const tti_abilities *now, const char *key,
                    const char *value);
/* Takes back what this printer does not offer. For a file, that is only a size of paper. */
void tti_wishes_fit(tti_wishes *wishes, const tti_abilities *now);

/* What a printer offers under this name, or NULL. now can be NULL everywhere: a PDF file. */
const tti_option *tti_option_of(const tti_abilities *now, const char *key);
/* The wish, or what is usual. "" if that is not known. */
const char *tti_wish_or_usual(const tti_wishes *wishes, const tti_abilities *now, const char *key);

int tti_is_offered(const tti_abilities *now, const char *key, const char *value);
/* Can the printer do that with these pages? */
int tti_wishes_can_turn(const tti_wishes *wishes, const tti_abilities *now, int turn);
/* How the paper is turned over: never TTI_TURN_USUAL, and only what the printer can do. */
int tti_wishes_turn(const tti_wishes *wishes, const tti_abilities *now);
/* The job shall wait for a time that is none. */
int tti_wishes_time_is_wrong(const tti_wishes *wishes, const tti_abilities *now);

/* The papers there are, and the one that is wanted. Its texts belong to somebody else. */
const tti_paper *tti_papers_of(const tti_abilities *now, int *count);
/* The one that is taken without a wish. */
int tti_wishes_usual_paper(const tti_abilities *now);
int tti_wishes_paper_number(const tti_wishes *wishes, const tti_abilities *now); /* or -1: own */
tti_paper tti_wishes_paper(const tti_wishes *wishes, const tti_abilities *now);
/* The smallest and the largest width and height of an own one. 0: there is none. */
int tti_own_paper(const tti_abilities *now, int least[2], int most[2]);

/* Which pages stand where. count is what the program has said, and current the page that the
 * user sees there, or 0. Returns 0 and says why if that cannot be. */
int tti_wishes_sheets(const tti_wishes *wishes, const tti_abilities *now, int count, int current,
                      tti_sheets *sheets, char *words, size_t size);

/* The settings of the job. */
typedef struct {
    tti_setting *all;
    int count;
    char media[130], until[8];
} tti_job_settings;
/* 0, or an error. Its texts belong to the wishes and to the abilities. Free all. A time to print
 * at is the next one after "pressed". If it is over now, the job does not wait any more. */
int tti_wishes_settings(const tti_wishes *wishes, const tti_abilities *now, time_t pressed,
                        time_t at, tti_job_settings *settings);
/* "22:30" here, as "20:30" in Greenwich, for the next time that it is so late. Returns that
 * time, or 0 if the text is none. result can be NULL: then it returns only 1 or 0. */
time_t tti_time_to_utc(const char *text, time_t now, char result[8]);

/* "3 pages on 2 sheets of A4, both sides, now." */
void tti_wishes_say(const tti_wishes *wishes, const tti_abilities *now, const tti_sheets *sheets,
                    int count, char *text, size_t size);

/* Does the user measure in inches? Lengths are shown with one digit after the comma in
 * millimetres, or with two in inches: how much the last one is. */
int tti_has_inches(void);
int tti_length_step(void);
void tti_length_say(int length, char *text, size_t size); /* "4,2 mm", rounded up */
void tti_paper_say(const tti_paper *paper, char *text, size_t size); /* "A4, 210 x 297 mm" */

#endif
