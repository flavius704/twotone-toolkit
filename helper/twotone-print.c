/* The only program of the toolkit that is linked with CUPS. The library starts it when a print
 * window opens, and asks it with lines of text. Whatever a printer does, or does not do, happens
 * here: a program that prints only ever waits for the next line.
 *
 * A question is a line with a word and what belongs to it, then perhaps lines "set KEY VALUE", and
 * an empty line. TAB stands between the parts of a line. The answer is some lines, and "done" or
 * "failed REASON" at the end. The questions:
 *
 *   list                  the printers, as they are found
 *   about PRINTER         its state, papers and options
 *   check PRINTER         which of these settings exclude each other?
 *   print PRINTER TITLE   prints the PDF file that is open as descriptor 3
 *
 * The end of the input is the end of this program, even if CUPS never answers. */
#include <cups/cups.h>
#include <cups/pwg.h>

#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

enum { PDF = 3 };                 /* the descriptor */
enum { SEARCH = 3000 };           /* milliseconds, for printers in the network */
enum { CONNECT = 30000 };
enum { LINE_MOST = 8192, SETTINGS_MOST = 300, CHOICES_MOST = 1000 };
enum { SECONDS_TO_CANCEL = 3 };

#define WORD_LETTERS "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_."

typedef struct {
    char *word, *printer, *title;
    int count;
    cups_option_t *settings;
} question;

/* The printer that was asked about last. CUPS wants all this for everything about it. */
static struct {
    char *name;
    cups_dest_t *dest;
    http_t *http;
    cups_dinfo_t *info;
} printer;

/* A job that has begun and is not complete yet. */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int is_sending, is_over;

/* What the library has already done with the pages, or would do. CUPS must not do it a second
 * time, not even if somebody has set it as the usual way for this printer, or for the whole
 * server: that only counts for what a job does not say itself. (Only a name that somebody has set
 * for the whole server with capital letters still wins: CUPS takes that for another one.) The
 * direction is "upright" (3), which every printer knows; some filters look at "landscape" first. */
static const cups_option_t done_already[] = {
    {"number-up", "1"},       {"page-border", "none"},   {"page-set", "all"},
    {"outputorder", "normal"}, {"print-scaling", "none"}, {"fit-to-page", "false"},
    {"mirror", "false"},      {"booklet", "none"},       {"page-delivery", "same-order-face-down"},
    {"page-ranges", "1-2147483647"}, {"orientation-requested", "3"},
    {"landscape", "false"},
};
enum { DONE_ALREADY = sizeof done_already / sizeof *done_already };

/* CUPS does not care about capital letters in the names either. */
static int is_one_of(const char *key, const char *const *names, size_t count)
{
    for (size_t i = 0; i < count; i++)
        if (strcasecmp(key, names[i]) == 0)
            return 1;
    return 0;
}

/* ---- Lines ---- */

/* The next part of an answer. What comes from a printer must not look like a new line. */
static void part(const char *text)
{
    putchar('\t');
    for (; text != NULL && *text != '\0'; text++)
        putchar((unsigned char)*text < ' ' || *text == 0x7F ? ' ' : *text);
}

static void number(int value) { printf("\t%d", value); }

static void answer_failed(const char *reason)
{
    printf("failed");
    part(reason == NULL || *reason == '\0' ? "Unknown error" : reason);
    printf("\n");
}

/* A copy of the line without its end, or NULL at the end of the input. */
static char *read_line(void)
{
    static char line[LINE_MOST];
    size_t length;

    if (fgets(line, sizeof line, stdin) == NULL)
        return NULL;
    length = strlen(line);
    if (length == 0 || line[length - 1] != '\n')
        return NULL; /* too long, or cut off: the other side is not the library */
    line[length - 1] = '\0';
    return strdup(line);
}

/* Cuts the first part off. The rest is "" if there is none. */
static char *rest_of(char *line)
{
    char *tab = strchr(line, '\t');

    if (tab == NULL)
        return line + strlen(line);
    *tab = '\0';
    return tab + 1;
}

/* 0 at the end of the input. */
static int read_question(question *next)
{
    char *line;

    memset(next, 0, sizeof *next);
    next->word = read_line();
    if (next->word == NULL)
        return 0;
    next->printer = rest_of(next->word);
    next->title = rest_of(next->printer);
    while ((line = read_line()) != NULL && *line != '\0') {
        char *key = rest_of(line);
        char *value = rest_of(key);
        if (strcmp(line, "set") == 0 && next->count < SETTINGS_MOST)
            next->count = cupsAddOption(key, value, next->count, &next->settings);
        free(line);
    }
    if (line == NULL)
        return 0;
    free(line);
    return 1;
}

static void forget_question(question *old)
{
    cupsFreeOptions(old->count, old->settings);
    free(old->word);
}

/* ---- The printers ---- */

static const char NOT_THERE[] = "CUPS does not answer. Is it running?";

/* Always the CUPS of this computer, or the one that the user has set, and never the printer
 * itself: that one is asked by CUPS. */
static http_t *connect_to_cups(void)
{
    return httpConnect2(cupsServer(), ippPort(), NULL, AF_UNSPEC, cupsEncryption(), 1, CONNECT,
                        NULL);
}

static const char *said(const cups_dest_t *dest, const char *key)
{
    const char *value = cupsGetOption(key, dest->num_options, dest->options);

    return value == NULL ? "" : value;
}

static int tell_printer(void *nothing, unsigned flags, cups_dest_t *dest)
{
    (void)nothing;
    printf(flags & CUPS_DEST_FLAGS_REMOVED ? "gone" : "printer");
    part(dest->name);
    if (!(flags & CUPS_DEST_FLAGS_REMOVED)) {
        part(said(dest, "printer-info"));
        number(dest->is_default != 0);
    }
    printf("\n");
    fflush(stdout);
    return 1;
}

static void list(void)
{
    http_t *http = connect_to_cups();

    /* Without this, a CUPS that does not run looks like one without printers. */
    if (http == NULL) {
        answer_failed(NOT_THERE);
        return;
    }
    httpClose(http);
    cupsEnumDests(CUPS_DEST_FLAGS_NONE, SEARCH, NULL, 0, CUPS_PRINTER_FAX | CUPS_PRINTER_SCANNER,
                  tell_printer, NULL);
    printf("done\n");
}

static void forget_printer(void)
{
    cupsFreeDestInfo(printer.info);
    if (printer.http != NULL)
        httpClose(printer.http);
    if (printer.dest != NULL)
        cupsFreeDests(1, printer.dest);
    free(printer.name);
    memset(&printer, 0, sizeof printer);
}

/* 0 if it cannot be reached. The answer says so already. */
static int open_printer(const char *name)
{
    if (printer.name != NULL && strcmp(printer.name, name) == 0)
        return 1;
    forget_printer();
    printer.http = connect_to_cups();
    if (printer.http == NULL) {
        answer_failed(NOT_THERE);
        return 0;
    }
    printer.dest = cupsGetNamedDest(printer.http, name, NULL);
    if (printer.dest == NULL) {
        answer_failed("This printer does not exist any more");
        forget_printer();
        return 0;
    }
    printer.info = cupsCopyDestInfo(printer.http, printer.dest);
    if (printer.info == NULL) {
        answer_failed(cupsLastErrorString());
        forget_printer();
        return 0;
    }
    printer.name = strdup(name);
    if (printer.name == NULL)
        exit(1);
    return 1;
}

/* ---- What a printer can do ---- */

/* One of the values, as CUPS wants to have it. "" for kinds that are no simple choice. */
static const char *value_of(ipp_attribute_t *values, int i, char *text, size_t size)
{
    int down;
    ipp_res_t unit;
    int across;

    switch (ippGetValueTag(values)) {
    case IPP_TAG_INTEGER:
    case IPP_TAG_ENUM: snprintf(text, size, "%d", ippGetInteger(values, i)); return text;
    case IPP_TAG_BOOLEAN: return ippGetBoolean(values, i) ? "true" : "false";
    case IPP_TAG_RESOLUTION:
        across = ippGetResolution(values, i, &down, &unit);
        if (across == down)
            snprintf(text, size, "%d%s", across, unit == IPP_RES_PER_INCH ? "dpi" : "dpcm");
        else
            snprintf(text, size, "%dx%d%s", across, down,
                     unit == IPP_RES_PER_INCH ? "dpi" : "dpcm");
        return text;
    case IPP_TAG_KEYWORD:
    case IPP_TAG_NAME:
    case IPP_TAG_NAMELANG:
    case IPP_TAG_TEXT:
    case IPP_TAG_TEXTLANG: return ippGetString(values, i, NULL);
    default: return "";
    }
}

/* What the user calls it. */
static const char *label_of(const char *key, const char *value, ipp_tag_t tag)
{
    const char *label = cupsLocalizeDestValue(printer.http, printer.dest, printer.info, key, value);

    if ((label == NULL || strcmp(label, value) == 0) && tag == IPP_TAG_ENUM)
        label = ippEnumString(key, atoi(value));
    return label == NULL ? value : label;
}

static void tell_choices(const char *key, ipp_attribute_t *values)
{
    char text[100];

    if (ippGetValueTag(values) == IPP_TAG_RANGE) {
        int most;
        int least = ippGetRange(values, 0, &most);
        printf("range\t%d\t%d\n", least, most);
        return;
    }
    for (int i = 0; i < ippGetCount(values) && i < CHOICES_MOST; i++) {
        const char *value = value_of(values, i, text, sizeof text);
        if (value == NULL || *value == '\0')
            continue;
        printf("choice");
        part(value);
        part(label_of(key, value, ippGetValueTag(values)));
        printf("\n");
    }
}

/* What is chosen if nobody says anything: by the user for this printer, or by the printer. */
static void tell_usual(const char *key)
{
    const char *value = cupsGetOption(key, printer.dest->num_options, printer.dest->options);
    ipp_attribute_t *usual, *paper;
    char text[100];

    if (value == NULL) {
        usual = cupsFindDestDefault(printer.http, printer.dest, printer.info, key);
        paper = cupsFindDestDefault(printer.http, printer.dest, printer.info, "media-col");
        if (usual == NULL && paper != NULL && ippGetValueTag(paper) == IPP_TAG_BEGIN_COLLECTION)
            usual = ippFindAttribute(ippGetCollection(paper, 0), key, IPP_TAG_ZERO);
        value = usual == NULL ? "" : value_of(usual, 0, text, sizeof text);
    }
    part(value);
}

static int is_done_already(const char *key)
{
    for (int i = 0; i < DONE_ALREADY; i++)
        if (strcasecmp(key, done_already[i].name) == 0)
            return 1;
    return 0;
}

/* Those that the library asks for in another way, or never. */
static int is_known_otherwise(const char *key)
{
    static const char *const others[] = {
        "media", "media-col", "job-name", "document-name", "number-up-layout",
        "job-pages-per-set", "ipp-attribute-fidelity"};

    return is_done_already(key) || is_one_of(key, others, sizeof others / sizeof *others);
}

static void tell_option(const char *key)
{
    ipp_attribute_t *values = cupsFindDestSupported(printer.http, printer.dest, printer.info, key);
    int is_text = strcmp(key, "job-account-id") == 0;
    ipp_tag_t tag = ippGetValueTag(values);

    if (values == NULL || is_known_otherwise(key) || tag == IPP_TAG_BEGIN_COLLECTION)
        return;
    /* For some, a printer only says that it knows them. */
    if (tag == IPP_TAG_BOOLEAN && !is_text)
        return;
    printf("option");
    part(key);
    tell_usual(key);
    part(cupsLocalizeDestOption(printer.http, printer.dest, printer.info, key));
    printf("\n");
    if (is_text)
        printf("text\n");
    else if (strcmp(key, "job-priority") == 0) /* here it is the number of steps */
        printf("range\t1\t100\n");
    else
        tell_choices(key, values);
}

static void tell_paper(const char *word, const cups_size_t *size)
{
    const char *label = NULL;
    cups_size_t copy = *size;

    printf("%s", word);
    part(size->media);
    label = cupsLocalizeDestMedia(printer.http, printer.dest, printer.info,
                                  CUPS_MEDIA_FLAGS_DEFAULT, &copy);
    part(label == NULL ? size->media : label);
    printf("\t%d\t%d\t%d\t%d\t%d\t%d\n", size->width, size->length, size->left, size->right,
           size->top, size->bottom);
}

/* The largest and the smallest size that a user can give, if there are such. */
static void tell_own_sizes(void)
{
    static const char *const words[] = {"custom_min_", "custom_max_"};
    ipp_attribute_t *names =
        cupsFindDestSupported(printer.http, printer.dest, printer.info, "media");
    int limits[4] = {0, 0, 0, 0};

    for (int i = 0; names != NULL && i < ippGetCount(names); i++)
        for (int which = 0; which < 2; which++) {
            const char *name = ippGetString(names, i, NULL);
            pwg_media_t *size;
            if (name == NULL || strncmp(name, words[which], strlen(words[which])) != 0)
                continue;
            size = pwgMediaForPWG(name);
            if (size != NULL) {
                limits[2 * which] = size->width;
                limits[2 * which + 1] = size->length;
            }
        }
    if (limits[0] > 0 && limits[1] > 0 && limits[2] >= limits[0] && limits[3] >= limits[1])
        printf("own\t%d\t%d\t%d\t%d\n", limits[0], limits[1], limits[2], limits[3]);
}

static void tell_papers(void)
{
    cups_size_t size;
    int count = cupsGetDestMediaCount(printer.http, printer.dest, printer.info,
                                      CUPS_MEDIA_FLAGS_DEFAULT);

    for (int i = 0; i < count && i < CHOICES_MOST; i++)
        if (cupsGetDestMediaByIndex(printer.http, printer.dest, printer.info, i,
                                    CUPS_MEDIA_FLAGS_DEFAULT, &size))
            tell_paper("paper", &size);
    if (cupsGetDestMediaDefault(printer.http, printer.dest, printer.info,
                                CUPS_MEDIA_FLAGS_DEFAULT, &size))
        tell_paper("usual", &size);
    tell_own_sizes();
}

static void tell_state(void)
{
    cups_job_t *jobs = NULL;
    int count = cupsGetJobs2(printer.http, &jobs, printer.name, 0, CUPS_WHICHJOBS_ACTIVE);

    cupsFreeJobs(count > 0 ? count : 0, jobs);
    printf("state\t%s", said(printer.dest, "printer-state"));
    part(said(printer.dest, "printer-state-reasons"));
    number(strcmp(said(printer.dest, "printer-is-accepting-jobs"), "false") != 0);
    number(count > 0 ? count : 0);
    printf("\n");
}

static void about(const question *asked)
{
    ipp_attribute_t *keys;

    if (!open_printer(asked->printer))
        return;
    tell_state();
    tell_papers();
    keys = cupsFindDestSupported(printer.http, printer.dest, printer.info,
                                 "job-creation-attributes");
    for (int i = 0; keys != NULL && i < ippGetCount(keys); i++)
        if (ippGetString(keys, i, NULL) != NULL)
            tell_option(ippGetString(keys, i, NULL));
    tell_option("media-source");
    tell_option("media-type");
    printf("done\n");
}

/* ---- Printing ---- */

/* CUPS knows a tray and a kind of paper only as parts of a collection, which then has to say the
 * size, too. So "media", "media-source" and "media-type" of a question become "media-col". "media"
 * stays beside it, with the same size: without it, CUPS adds what is usual for the whole server,
 * and that wins. */
static void join_paper(question *asked)
{
    static const char *const parts[] = {"media-source", "media-type"};
    const char *media = cupsGetOption("media", asked->count, asked->settings);
    char all[1000];
    size_t length;
    int is_needed = 0;
    cups_size_t size;

    if (media == NULL || !cupsGetDestMediaByName(printer.http, printer.dest, printer.info, media,
                                                 CUPS_MEDIA_FLAGS_DEFAULT, &size))
        return;
    snprintf(all, sizeof all, "{media-size={x-dimension=%d y-dimension=%d}", size.width,
             size.length);
    for (int i = 0; i < 2; i++) {
        const char *value = cupsGetOption(parts[i], asked->count, asked->settings);
        /* Only what is a plain word. Anything else could change the meaning of the whole. */
        if (value == NULL || value[strspn(value, WORD_LETTERS)] != '\0')
            continue;
        length = strlen(all);
        snprintf(all + length, sizeof all - length, " %s=%s", parts[i], value);
        is_needed = 1;
    }
    length = strlen(all);
    if (!is_needed || length + 2 > sizeof all)
        return;
    memcpy(all + length, "}", 2);
    for (int i = 0; i < 2; i++)
        asked->count = cupsRemoveOption(parts[i], asked->count, &asked->settings);
    asked->count = cupsAddOption("media-col", all, asked->count, &asked->settings);
}

/* Each setting that another one excludes, in the order of the question. */
static void check(const question *asked)
{
    if (!open_printer(asked->printer))
        return;
    for (int i = 0; i < asked->count; i++) {
        cups_option_t *conflicts = NULL;
        cups_option_t *ways_out = NULL;
        int count = 0;
        int ways = 0;
        int found = cupsCopyDestConflicts(printer.http, printer.dest, printer.info, asked->count,
                                          asked->settings, asked->settings[i].name,
                                          asked->settings[i].value, &count, &conflicts, &ways,
                                          &ways_out);
        if (found > 0) {
            printf("conflict");
            part(asked->settings[i].name);
            part(asked->settings[i].value);
            printf("\n");
        }
        cupsFreeOptions(count, conflicts);
        cupsFreeOptions(ways, ways_out);
    }
    printf("done\n");
}

/* Settings that the user has made for this printer with other programs, and that the window does
 * not know: a colour profile, or something that only this printer has. What is a property of the
 * printer and no setting is left out. So are the older names, those of PPD files, for what the
 * window shows: they would win against it. */
static void add_own_usual(question *asked)
{
    static const char *const others[] = {
        "device-uri", "auth-info-required", "scaling", "natural-scaling", "ppi",
        "position", "fitplot", "fill-page", "page-left", "page-right", "page-top", "page-bottom",
        "PageSize", "PageRegion", "InputSlot", "ManualFeed", "MediaType", "Duplex", "JCLDuplex",
        "EFDuplex", "EFDuplexing", "KD03Duplex", "OutputBin", "Collate", "ColorModel", "ColorMode",
        "Resolution", "cupsPrintQuality"};

    for (int i = 0; i < printer.dest->num_options; i++) {
        const cups_option_t *usual = &printer.dest->options[i];
        int is_left_out = is_known_otherwise(usual->name) ||
                          is_one_of(usual->name, others, sizeof others / sizeof *others) ||
                          strncasecmp(usual->name, "printer-", 8) == 0 ||
                          strncasecmp(usual->name, "marker-", 7) == 0 ||
                          cupsGetOption(usual->name, asked->count, asked->settings) != NULL;
        if (!is_left_out)
            asked->count = cupsAddOption(usual->name, usual->value, asked->count,
                                         &asked->settings);
    }
}

/* Has the user given up? If not, a job begins now, or goes on. */
static int may_send(int is_beginning)
{
    int result;

    pthread_mutex_lock(&lock);
    result = !is_over;
    if (is_beginning)
        is_sending = result;
    pthread_mutex_unlock(&lock);
    return result;
}

static void sent(void)
{
    pthread_mutex_lock(&lock);
    is_sending = 0;
    if (is_over)
        _exit(0);
    pthread_mutex_unlock(&lock);
}

/* NULL, or why it did not work. */
static const char *send_file(int job, const char *title, int count, cups_option_t *settings)
{
    static char bytes[65536];
    ssize_t length = 0;

    if (lseek(PDF, 0, SEEK_SET) != 0)
        return "The pages are not there";
    if (cupsStartDestDocument(printer.http, printer.dest, printer.info, job, title,
                              CUPS_FORMAT_PDF, count, settings, 1) != HTTP_STATUS_CONTINUE)
        return cupsLastErrorString();
    while (may_send(0) && (length = read(PDF, bytes, sizeof bytes)) > 0)
        if (cupsWriteRequestData(printer.http, bytes, (size_t)length) != HTTP_STATUS_CONTINUE)
            return cupsLastErrorString();
    if (length < 0)
        return strerror(errno);
    if (!may_send(0))
        return "Cancelled";
    return cupsFinishDestDocument(printer.http, printer.dest, printer.info) >=
                   IPP_STATUS_REDIRECTION_OTHER_SITE
               ? cupsLastErrorString()
               : NULL;
}

/* Another CUPS gets the job, with our settings, and what it does with them is not known here. If
 * the queue has a driver, CUPS does not say so any more, but the address does. "implicitclass" is
 * what cups-browsed makes. */
static int goes_to_another_cups(void)
{
    const char *address = said(printer.dest, "device-uri");

    return (strtoul(said(printer.dest, "printer-type"), NULL, 10) & CUPS_PRINTER_REMOTE) != 0 ||
           strstr(address, "/printers/") != NULL || strstr(address, "/classes/") != NULL ||
           strncmp(address, "implicitclass:", 14) == 0;
}

/* Whether our own filters are the last ones that see our settings. Without a driver the printer
 * gets them, and in a class there can be a queue without one. */
static int has_driver_here(void)
{
    const char *model = said(printer.dest, "printer-make-and-model");
    unsigned long type = strtoul(said(printer.dest, "printer-type"), NULL, 10);

    return *model != '\0' && strstr(model, "Raw Printer") == NULL &&
           (type & CUPS_PRINTER_CLASS) == 0 && !goes_to_another_cups();
}

static void print(question *asked)
{
    const char *reason;
    int job = 0;

    for (int i = 0; i < DONE_ALREADY; i++)
        asked->count = cupsAddOption(done_already[i].name, done_already[i].value, asked->count,
                                     &asked->settings);
    if (!open_printer(asked->printer) || !may_send(1))
        return;
    /* The pages have the shape of the paper already. With any direction but "none" (7),
     * libcupsfilters 2.2 makes them a little smaller, whatever "print-scaling" says. Older ones do
     * not know 7, say so in the log of CUPS, and leave the pages as they are. But a printer that
     * does not know it refuses the whole job, and nobody is told: so only for our own filters. */
    if (has_driver_here())
        asked->count = cupsAddOption("orientation-requested", "7", asked->count, &asked->settings);
    add_own_usual(asked);
    join_paper(asked);
    if (cupsCreateDestJob(printer.http, printer.dest, printer.info, &job, asked->title,
                          asked->count, asked->settings) >= IPP_STATUS_REDIRECTION_OTHER_SITE) {
        answer_failed(cupsLastErrorString());
        sent();
        return;
    }
    reason = send_file(job, asked->title, asked->count, asked->settings);
    if (reason == NULL && !may_send(0)) /* the user was a moment too late, but not for CUPS */
        reason = "Cancelled";
    if (reason != NULL) {
        char copy[1000]; /* the next call of CUPS has another reason */
        snprintf(copy, sizeof copy, "%s", reason);
        cupsCancelDestJob(printer.http, printer.dest, job);
        answer_failed(copy);
    } else {
        printf("job\t%d\ndone\n", job);
    }
    sent();
}

/* ---- */

static void *answer(void *data)
{
    question *asked = data;

    if (strcmp(asked->word, "list") == 0)
        list();
    else if (strcmp(asked->word, "about") == 0)
        about(asked);
    else if (strcmp(asked->word, "check") == 0)
        check(asked);
    else if (strcmp(asked->word, "print") == 0)
        print(asked);
    else
        answer_failed("Not a question");
    fflush(stdout);
    return NULL;
}

/* Nobody listens any more. Half a job must not stay in the printer. */
static void end(void)
{
    int is_waiting;

    pthread_mutex_lock(&lock);
    is_over = 1;
    is_waiting = is_sending;
    pthread_mutex_unlock(&lock);
    if (is_waiting)
        sleep(SECONDS_TO_CANCEL);
    _exit(0);
}

/* The usual one asks in the terminal, and nobody would see that. */
static const char *no_password(const char *prompt, http_t *http, const char *method,
                               const char *resource, void *nothing)
{
    (void)prompt, (void)http, (void)method, (void)resource, (void)nothing;
    return NULL;
}

int main(void)
{
    question asked = {0};
    pthread_t thread;
    int is_busy = 0;
    pid_t own;

    /* The library waits for the first of the two, and then has no child any more that a program
     * could find by accident. */
    own = fork();
    if (own != 0)
        _exit(own < 0);
    for (int fd = PDF + 1; fd < 1024; fd++)
        close(fd); /* what the program has forgotten to keep for itself, perhaps a machine */
    signal(SIGPIPE, SIG_IGN); /* CUPS writes to printers that disappear */
    /* All our windows are in English. */
    setenv("LC_ALL", "en_US.UTF-8", 1);
    setenv("LANG", "en_US.UTF-8", 1);
    cupsSetPasswordCB2(no_password, NULL);
    printf("twotone-print 1\n");
    fflush(stdout);
    for (;;) {
        question next;
        if (!read_question(&next))
            end();
        if (is_busy)
            pthread_join(thread, NULL);
        forget_question(&asked);
        asked = next;
        if (pthread_create(&thread, NULL, answer, &asked) != 0)
            return 1;
        is_busy = 1;
    }
}
