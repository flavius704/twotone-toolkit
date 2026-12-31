/* The printers and what they can do, as the helper has told us. Everything in here came from
 * outside: it is checked, and repaired where it is text. */
#ifndef TTI_PRINTERS_H
#define TTI_PRINTERS_H

typedef struct tti_printers tti_printers;

typedef struct {
    char *name, *label;
} tti_printer;

/* In thousandths of a millimetre, like all lengths of printing. */
typedef struct {
    char *name, *label;
    int width, height;
    int left, right, above, below; /* where nothing can be printed */
} tti_paper;

/* So much is always left between them: a millimetre. No label is smaller. */
enum { TTI_ROOM_LEAST = 1000 };
int tti_paper_has_room(const tti_paper *paper);

typedef struct {
    char *value, *label;
} tti_offer;

typedef struct {
    char *key, *label;
    char *usual;           /* the value if nobody says anything; "" if that is not known */
    int first, count;      /* of the offers */
    int least, most;       /* if it is a number; otherwise both are 0 */
    int is_text;
} tti_option;

typedef struct {
    int state; /* 3: idle, 4: it prints, 5: stopped. 0: not known */
    char *reasons;
    int takes_jobs;
    int waiting; /* jobs */
    tti_paper *papers;
    int paper_count;
    int usual_paper; /* or -1 */
    int own_least[2], own_most[2]; /* width and height of a paper of the user's own, or 0 */
    tti_option *options;
    int option_count;
    int is_refused; /* the last one: what follows does not belong to the one before */
    tti_offer *offers;
    int offer_count;
} tti_abilities;

enum {
    TTI_PRINTERS_NOTHING, /* new */
    TTI_PRINTERS_FOUND,   /* one more, or one less */
    TTI_PRINTERS_LISTED,  /* these are all */
    TTI_PRINTERS_NO_LIST, /* they cannot be found: tti_printers_words(), as for all that fail */
    TTI_PRINTERS_KNOWN,   /* the abilities of the one that was asked about */
    TTI_PRINTERS_NOT_KNOWN,
    TTI_PRINTERS_CHECKED, /* tti_printers_conflicts() */
    TTI_PRINTERS_NOT_CHECKED,
    TTI_PRINTERS_PRINTED, /* tti_printers_job() */
    TTI_PRINTERS_NOT_PRINTED
};

/* A setting for a question. */
typedef struct {
    const char *key, *value;
} tti_setting;

/* pdf: the file to print, for later. Asks for the list at once. NULL if there is no memory. */
tti_printers *tti_printers_start(int pdf);
void tti_printers_stop(tti_printers *printers); /* NULL is allowed */
/* One thing that is new since the last call. Call it until there is nothing. */
int tti_printers_news(tti_printers *printers);
/* If a question is still open, the helper is ended, and another one gets this question: so a
 * printer that never answers is left behind. */
int tti_printers_about(tti_printers *printers, const char *name);
int tti_printers_check(tti_printers *printers, const char *name, const tti_setting *settings,
                       int count);
int tti_printers_print(tti_printers *printers, const char *name, const char *title,
                       const tti_setting *settings, int count);
/* Nobody wants the answer any more, and there will be none. The list still comes. */
void tti_printers_forget(tti_printers *printers);

const tti_printer *tti_printers_all(const tti_printers *printers, int *count);
int tti_printers_usual(const tti_printers *printers); /* its number, or -1 */
const tti_abilities *tti_printers_abilities(const tti_printers *printers);
const tti_option *tti_printers_option(const tti_printers *printers, const char *key);
/* Keys, of which each one excludes another. */
char *const *tti_printers_conflicts(const tti_printers *printers, int *count);
int tti_printers_job(const tti_printers *printers);
const char *tti_printers_words(const tti_printers *printers);

#endif
