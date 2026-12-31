/* The settings of a print that are remembered: until the program ends, and in files. They are read
 * back as they were, whatever is in them, and nothing that somebody else writes there does harm. */
#define _XOPEN_SOURCE 700 /* for SIGXFSZ */

#include "check.h"
#include "print_memory.h"

#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

static char root[] = "/tmp/twotone-memory-test-XXXXXX";
static tti_wishes wishes, other;

static const char *in_folder(const char *name)
{
    static char path[600];

    snprintf(path, sizeof path, "%s/a/b/twotone/print%s", root, name);
    return path;
}

static int count_files(void)
{
    DIR *folder = opendir(in_folder(""));
    int count = -2; /* "." and ".." */

    if (folder == NULL)
        return -1;
    while (readdir(folder) != NULL)
        count++;
    closedir(folder);
    return count;
}

static int is_same(const tti_wishes *a, const tti_wishes *b)
{
    char *first = tti_memory_text(a);
    char *second = tti_memory_text(b);
    int answer = first != NULL && second != NULL && strcmp(first, second) == 0;

    free(first);
    free(second);
    return answer;
}

static void change_all(tti_wishes *all)
{
    all->is_reversed = all->is_landscape = all->is_upside_down = all->has_frames = 1;
    for (int i = 0; i < TTI_EDGES; i++)
        all->margins[i] = 11000 + i;
    all->own_width = 100000;
    all->own_height = 150000;
    all->turn = TTI_TURN_CALENDAR;
    all->a_side = 16;
    all->order = TTI_ORDER_DOWN_LEFT;
    all->size = TTI_SIZE_OTHER;
    all->percent = 71;
    CHECK(tti_wish_set(all, "media", "iso_a5_148x210mm") == 0);
    CHECK(tti_wish_set(all, "job-account-id", "  a b =%\\ \xC4\x85 ") == 0);
    CHECK(tti_wish_set(all, "empty", "") == 0);
}

static void test_text(void)
{
    char *text;

    change_all(&wishes);
    wishes.what = TTI_WHAT_THESE;
    wishes.which = TTI_PAGES_ODD;
    strcpy(wishes.these, "2-3");
    text = tti_memory_text(&wishes);
    CHECK(text != NULL && strstr(text, "2-3") == NULL && strstr(text, "a letter") == NULL);
    tti_memory_read(text, &other);
    free(text);
    CHECK(is_same(&wishes, &other));
    CHECK(other.own_height == 150000 && other.margins[TTI_EDGE_BELOW] == 11003);
    CHECK(other.a_side == 16 && other.percent == 71 && other.turn == TTI_TURN_CALENDAR);
    CHECK(strcmp(tti_wish_of(&other, "job-account-id"), "  a b =%\\ \xC4\x85 ") == 0);
    CHECK(strcmp(tti_wish_of(&other, "empty"), "") == 0);
    /* The document is another one. */
    CHECK(other.what == TTI_WHAT_ALL && other.these[0] == '\0' && other.which == TTI_PAGES_ALL);
    CHECK(strcmp(other.name, "another") == 0);
    /* It stays the same when the settings change. */
    tti_memory_read("", &wishes);
    CHECK(wishes.what == TTI_WHAT_THESE && strcmp(wishes.these, "2-3") == 0);
    CHECK(wishes.which == TTI_PAGES_ODD && wishes.count == 0 && wishes.a_side == 1);
}

/* Each of these leaves everything as usual. */
static void test_nonsense(void)
{
    static const char *const texts[] = {
        "", "\n\n", " ", "cups", "cups ", "cups  ", "cups key", "cups  value", "landscape",
        "landscape ", "landscape 2", "landscape -1", "landscape 1 1", "landscape one",
        "Landscape 1", "percent 9", "percent 401", "percent 99999999999999999999", "pages-a-side 3",
        "pages-a-side 0", "pages-a-side -1", "order 4", "size 3", "both-sides 4",
        "margin-left -1", "margin-left 2000000000", "own-width 10000001",
        "own-width 100000", "own-height 100000", "own-width 100000\nown-height 999",
        "\xFF\xFE 1\n\x01 2"};
    tti_wishes usual;

    tti_wishes_start(&usual, "another");
    for (size_t i = 0; i < sizeof texts / sizeof *texts; i++) {
        tti_memory_read(texts[i], &other);
        if (!is_same(&usual, &other))
            fprintf(stderr, "\"%s\" changes something\n", texts[i]);
        CHECK(is_same(&usual, &other));
    }
    /* The rest of the file still counts. */
    tti_memory_read("nonsense\nlandscape 7\r\npercent 50\nframes 1", &other);
    CHECK(other.percent == 50 && other.has_frames && !other.is_landscape);
    tti_memory_read("cups a\x01z b\xFF\t\n", &other);
    CHECK(other.count == 1 && strcmp(tti_wish_of(&other, "a?z"), "b??") == 0);
    tti_wishes_free(&usual);
}

/* The window shows the pages before the printer has said which paper it has. */
static void check_pages(void)
{
    tti_sheets sheets;
    char words[200];
    int width, height;

    tti_wishes_sheets(&other, NULL, 3, 1, &sheets, words, sizeof words);
    tti_sheets_side_size(&sheets, &width, &height);
    CHECK(width >= TTI_ROOM_LEAST && height >= TTI_ROOM_LEAST);
    tti_sheets_area(&sheets, &width, &height);
    CHECK(width > 0 && height > 0);
    for (int i = 0; i < sheets.a_side; i++) {
        tti_placed page = tti_sheets_place(&sheets, i);
        CHECK(page.width > 0 && page.height > 0 && page.shown_width > 0);
    }
}

/* A text with bytes changed anywhere: nothing may break, and what comes out can be read again. */
static void test_damage(void)
{
    char *text;
    size_t length;

    change_all(&wishes);
    text = tti_memory_text(&wishes);
    if (text == NULL)
        exit(1);
    length = strlen(text);
    srand(7);
    for (int i = 0; i < 20000; i++) {
        text[(size_t)rand() % length] = (char)(rand() % 256);
        tti_memory_read(text, &other);
        CHECK(other.percent >= TTI_PERCENT_LEAST && other.percent <= TTI_PERCENT_MOST);
        check_pages();
        if (i % 100 == 0) {
            char *again = tti_memory_text(&other);
            tti_memory_read(again, &wishes);
            CHECK(is_same(&wishes, &other));
            free(text);
            change_all(&wishes);
            text = tti_memory_text(&wishes);
            length = strlen(text);
            free(again);
        }
    }
    free(text);
}

static void test_program(void)
{
    tti_memory_read("percent 50", &wishes);
    tti_memory_keep("one", &wishes);
    tti_memory_read("percent 60", &wishes);
    tti_memory_keep(NULL, &wishes);
    tti_memory_recall("one", &other);
    CHECK(other.percent == 50);
    tti_memory_recall(NULL, &other);
    CHECK(other.percent == 60);
    tti_memory_recall("two", &other);
    CHECK(other.percent == 100);
    tti_memory_read("percent 70", &wishes);
    tti_memory_keep("one", &wishes);
    tti_memory_recall("one", &other);
    CHECK(other.percent == 70);
    CHECK(count_files() == -1); /* all that without a file */
    tti_memory_forget();
    tti_memory_recall("one", &other);
    CHECK(other.percent == 100);
}

static void write_as(const char *printer, int percent)
{
    tti_memory_read("", &wishes);
    wishes.percent = percent;
    CHECK(tti_memory_save(printer, &wishes, 0) == 0);
}

static int percent_of(const char *printer)
{
    tti_memory_recall(printer, &other);
    return other.percent;
}

static void test_files(void)
{
    static const char *const names[] = {"one", "../../one", "a/b", ".", "..", "", "%2F", "/",
                                        "k\xC4\x85 \n", "ONE", "file"};
    enum { NAMES = sizeof names / sizeof *names };
    struct stat about;

    write_as(NULL, 20); /* the folders are not there yet */
    for (int i = 0; i < NAMES; i++)
        write_as(names[i], 30 + i);
    CHECK(count_files() == NAMES + 1);
    CHECK(percent_of(NULL) == 20);
    for (int i = 0; i < NAMES; i++)
        CHECK(percent_of(names[i]) == 30 + i);
    CHECK(stat(in_folder("/printer-..%2F..%2Fone"), &about) == 0);
    CHECK((about.st_mode & 0777) == 0600);

    /* A trial changes nothing, and leaves nothing. */
    CHECK(tti_memory_save("one", &wishes, 1) == 0);
    CHECK(tti_memory_save("new", &wishes, 1) == 0);
    CHECK(percent_of("one") == 30 && count_files() == NAMES + 1);

    /* What this program has kept comes first, until the file is newer. */
    tti_memory_read("percent 90", &wishes);
    tti_memory_keep("one", &wishes);
    CHECK(tti_memory_save("one", &wishes, 1) == 0 && percent_of("one") == 90);
    write_as("one", 91);
    CHECK(percent_of("one") == 91);
    tti_memory_forget();
    CHECK(percent_of("one") == 91);
}

/* The user can have come to them in any way. */
static void test_order(void)
{
    static const char *const keys[] = {"b", "a", "c", "media"};

    tti_memory_read("", &wishes);
    tti_memory_read("", &other);
    for (int i = 0; i < 4; i++) {
        CHECK(tti_wish_set(&wishes, keys[i], "1") == 0);
        CHECK(tti_wish_set(&other, keys[3 - i], "1") == 0);
    }
    CHECK(is_same(&wishes, &other));
    CHECK(tti_wish_set(&other, "b", "2") == 0 && !is_same(&wishes, &other));
    CHECK(tti_wish_set(&other, "b", NULL) == 0 && !is_same(&wishes, &other));
    CHECK(strcmp(tti_wish_of(&other, "c"), "1") == 0 && other.count == 3);
    CHECK(tti_wish_set(&other, "b", "1") == 0 && is_same(&wishes, &other));
}

/* What was chosen for a printer before is not kept for the files, except for the paper. */
static void test_file_alone(void)
{
    char text[1000] = "";
    FILE *file;

    change_all(&wishes);
    CHECK(tti_memory_save(NULL, &wishes, 0) == 0);
    file = fopen(in_folder("/file"), "r");
    CHECK(file != NULL && fread(text, 1, sizeof text - 1, file) > 0 && fclose(file) == 0);
    CHECK(strstr(text, "job-account-id") == NULL);
    tti_memory_recall(NULL, &other);
    CHECK(other.count == 1 && strcmp(tti_wish_of(&other, "media"), "iso_a5_148x210mm") == 0);
    CHECK(other.a_side == 16 && other.own_width == 100000);
    tti_memory_keep(NULL, &wishes);
    tti_memory_recall(NULL, &other);
    CHECK(other.count == 1);
    tti_memory_forget();
    CHECK(tti_wish_set(&wishes, "media", NULL) == 0);
    CHECK(tti_memory_save(NULL, &wishes, 0) == 0);
    tti_memory_recall(NULL, &other);
    CHECK(other.count == 0);
}

/* A disk without room, as far as a test can have one: a file can only be this long. */
static void test_full(void)
{
    struct rlimit old, new;
    int before = count_files();
    int is_short;
    FILE *file;

    signal(SIGXFSZ, SIG_IGN);
    CHECK(getrlimit(RLIMIT_FSIZE, &old) == 0);
    new = old;
    new.rlim_cur = 100;
    CHECK(setrlimit(RLIMIT_FSIZE, &new) == 0);
    file = fopen(in_folder("/long"), "w");
    for (int i = 0; file != NULL && i < 200; i++)
        fputc('x', file);
    is_short = file != NULL && fclose(file) != 0; /* the Hurd does not count */
    unlink(in_folder("/long"));
    if (is_short) {
        CHECK(tti_memory_save("one", &wishes, 1) == EFBIG);
        CHECK(tti_memory_save("one", &wishes, 0) == EFBIG);
        CHECK(count_files() == before && percent_of("one") == 91);
    }
    CHECK(setrlimit(RLIMIT_FSIZE, &old) == 0);
}

/* Folders that cannot be made. The reason is that, and not that the file is not there. */
static void test_no_folder(void)
{
    char path[600];

    if (geteuid() == 0) /* may do everything */
        return;
    snprintf(path, sizeof path, "%s/closed", root);
    CHECK(mkdir(path, 0500) == 0);
    setenv("XDG_CONFIG_HOME", path, 1);
    CHECK(tti_memory_save("one", &wishes, 1) == EACCES);
}

static void test_faults(void)
{
    char long_name[400];
    int before = count_files();
    FILE *file;

    memset(long_name, 'x', sizeof long_name);
    long_name[sizeof long_name - 1] = '\0';
    CHECK(tti_memory_save(long_name, &wishes, 1) == ENAMETOOLONG);
    CHECK(percent_of(long_name) == 100);

    /* The place is taken by something else. */
    CHECK(mkdir(in_folder("/printer-folder"), 0700) == 0);
    CHECK(percent_of("folder") == 100);
    CHECK(tti_memory_save("folder", &wishes, 1) == EISDIR);
    CHECK(tti_memory_save("folder", &wishes, 0) == EISDIR);
    CHECK(count_files() == before + 1);
    rmdir(in_folder("/printer-folder"));
    CHECK(mkfifo(in_folder("/printer-pipe"), 0600) == 0);
    CHECK(percent_of("pipe") == 100); /* and does not wait */
    unlink(in_folder("/printer-pipe"));

    /* A file where the folder should be. */
    setenv("XDG_CONFIG_HOME", in_folder("/taken"), 1);
    file = fopen(getenv("XDG_CONFIG_HOME"), "w");
    CHECK(file != NULL && fclose(file) == 0);
    CHECK(tti_memory_save("one", &wishes, 1) == ENOTDIR);
    CHECK(percent_of("one") == 100);
}

/* Only what this test has made. */
static void clean_up(void)
{
    char command[100];

    snprintf(command, sizeof command, "rm -r '%s'", root);
    CHECK(system(command) == 0);
}

int main(void)
{
    char config[sizeof root + 10];

    if (mkdtemp(root) == NULL)
        return 1;
    snprintf(config, sizeof config, "%s/a/b", root);
    setenv("XDG_CONFIG_HOME", config, 1);
    tti_wishes_start(&wishes, "a letter");
    tti_wishes_start(&other, "another");
    test_text();
    test_nonsense();
    test_damage();
    test_program();
    test_order();
    test_files();
    test_file_alone();
    test_full();
    test_faults();
    test_no_folder();
    tti_wishes_free(&wishes);
    tti_wishes_free(&other);
    clean_up();
    return CHECK_RESULT();
}
