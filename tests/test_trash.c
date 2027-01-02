/* The trash, in a folder of its own: HOME and XDG_DATA_HOME lead there, never to the user's. */
#define _XOPEN_SOURCE 700 /* for S_ISVTX */
#define _FILE_OFFSET_BITS 64 /* as in the library, or our lstat() has another name than its own */
#include "check.h"
#include "trash.h"
#include "twotone.h"

#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <signal.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

enum { ROOM = 4096 };

static char base[ROOM]; /* all is in here */

/* The path of something in the base folder. Good until the fourth call after it. */
static const char *in_base(const char *name)
{
    static char paths[4][3 * ROOM];
    static int next;
    char *path = paths[next++ % 4];

    snprintf(path, sizeof paths[0], "%s/%s", base, name);
    return path;
}

static void write_file(const char *path, const char *text)
{
    FILE *file = fopen(path, "w");

    CHECK(file != NULL);
    if (file == NULL)
        return;
    fputs(text, file);
    fclose(file);
}

static const char *read_file(const char *path)
{
    static char text[3 * ROOM];
    FILE *file = fopen(path, "r");
    size_t count = file == NULL ? 0 : fread(text, 1, sizeof text - 1, file);

    if (file != NULL)
        fclose(file);
    text[count] = '\0';
    return text;
}

static int is_there(const char *path)
{
    struct stat about;

    return lstat(path, &about) == 0;
}

static int has_text(const char *path, const char *text)
{
    return is_there(path) && strcmp(read_file(path), text) == 0;
}

static int remove_one(const char *path, const struct stat *about, int type, struct FTW *where)
{
    (void)about;
    (void)type;
    (void)where;
    return remove(path);
}

/* ---- What a disk can do to us ---- */

static const char *appears;  /* another program makes this file at the worst moment */
static int is_answer_lost;   /* it is done, but the network says that it is not */
static const char *unseen;   /* and it is there, but this system cannot see it yet: it is here */
static const char *also_back; /* another program brings this back in the middle of it */
static char remembered[2][ROOM]; /* the network still shows the first, which is now the second */
static const char *linked;   /* another program gives the file this name as well, after the move */
static int remembers;        /* rename() fills in the two names above */
static int keeps_old_name;   /* rename() fails in the middle, as on the Hurd */
static int has_second_names; /* FAT does not know them */

static void let_appear(void)
{
    if (appears != NULL)
        write_file(appears, "new");
    appears = NULL;
}

/* Another program makes a folder in this one, if it is one. */
static void make_inside(const char *folder)
{
    char path[ROOM + 4];

    snprintf(path, sizeof path, "%s/new", folder);
    CHECK(mkdir(path, 0755) == 0 || errno == ENOTDIR);
}

/* These take the place of those of the system, also for the library. */
int lstat(const char *path, struct stat *about)
{
    if (remembered[0][0] != '\0' && strcmp(path, remembered[0]) == 0)
        path = remembered[1];
    return fstatat(AT_FDCWD, path, about, AT_SYMLINK_NOFOLLOW);
}

int rename(const char *from, const char *to)
{
    int result;

    let_appear();
    if (keeps_old_name) {
        CHECK(link(from, to) == 0);
        errno = EACCES;
        return -1;
    }
    result = renameat(AT_FDCWD, from, AT_FDCWD, unseen != NULL ? unseen : to);
    if (!is_answer_lost)
        return result;
    if (linked != NULL)
        CHECK(link(to, linked) == 0);
    if (remembers) {
        snprintf(remembered[0], ROOM, "%s", from);
        snprintf(remembered[1], ROOM, "%s", to);
        make_inside(to);
    }
    errno = ENOENT;
    return -1;
}

int linkat(int from_folder, const char *from, int to_folder, const char *to, int flags)
{
    struct stat about;

    let_appear();
    (void)from_folder;
    (void)to_folder;
    (void)flags;
    if (!has_second_names || lstat(from, &about) != 0 || S_ISLNK(about.st_mode)) {
        errno = EPERM; /* link() follows links on some systems */
        return -1;
    }
    if (link(from, to) != 0)
        return -1;
    if (also_back != NULL) {
        const char *entry = also_back;
        also_back = NULL;
        CHECK(tt_take_back(entry) == TT_ERROR_SYSTEM && errno == EEXIST && is_there(entry));
    }
    return 0;
}

/* ---- The trash of the user ---- */

static void check_there_and_back(void)
{
    char entry[ROOM];
    char expected[2 * ROOM];
    struct stat before;
    struct stat after;
    int year, month, day, hour, minute, second;
    const char *date;

    write_file(in_base("files/wood elf.jpg"), "elf");
    CHECK(chmod(in_base("files/wood elf.jpg"), 0640) == 0);
    CHECK(stat(in_base("files/wood elf.jpg"), &before) == 0);
    CHECK(tt_trash(in_base("files/wood elf.jpg"), entry, sizeof entry) == 0);
    CHECK(!is_there(in_base("files/wood elf.jpg")));
    CHECK(strcmp(entry, in_base("data/Trash/info/wood elf.jpg.trashinfo")) == 0);
    CHECK(has_text(in_base("data/Trash/files/wood elf.jpg"), "elf"));

    /* What another program reads there. */
    snprintf(expected, sizeof expected,
             "[Trash Info]\nPath=%s/files/wood%%20elf.jpg\nDeletionDate=", base);
    CHECK(strncmp(read_file(entry), expected, strlen(expected)) == 0);
    date = read_file(entry) + strlen(expected);
    CHECK(strlen(date) == strlen("2027-01-02T01:02:03\n"));
    CHECK(sscanf(date, "%4d-%2d-%2dT%2d:%2d:%2d\n", &year, &month, &day, &hour, &minute,
                 &second) == 6);
    CHECK(year >= 2026 && month >= 1 && month <= 12 && day >= 1 && day <= 31);

    CHECK(tt_take_back(entry) == 0);
    CHECK(has_text(in_base("files/wood elf.jpg"), "elf"));
    CHECK(stat(in_base("files/wood elf.jpg"), &after) == 0);
    CHECK(after.st_mode == before.st_mode && after.st_mtime == before.st_mtime);
    CHECK(after.st_ino == before.st_ino);
    CHECK(!is_there(entry) && !is_there(in_base("data/Trash/files/wood elf.jpg")));
    CHECK(tt_take_back(entry) == TT_ERROR_SYSTEM && errno == ENOENT);
    CHECK(unlink(in_base("files/wood elf.jpg")) == 0);
}

/* The same name again and again: each one keeps its own place, and the way back is in any
 * order. */
static void check_same_name(void)
{
    enum { COUNT = 12 };
    static char entries[COUNT][ROOM];
    char text[20];

    for (int i = 0; i < COUNT; i++) {
        snprintf(text, sizeof text, "%d", i);
        write_file(in_base("files/same"), text);
        CHECK(tt_trash(in_base("files/same"), entries[i], ROOM) == 0);
    }
    for (int i = 0; i < COUNT; i++) {
        int which = i * 5 % COUNT;
        snprintf(text, sizeof text, "%d", which);
        CHECK(tt_take_back(entries[which]) == 0);
        CHECK(has_text(in_base("files/same"), text));
        CHECK(unlink(in_base("files/same")) == 0);
    }
}

/* Something without a description, or a description without a file, is left as it is. */
static void check_leftovers(void)
{
    char entry[ROOM];

    write_file(in_base("data/Trash/files/left"), "old");
    write_file(in_base("data/Trash/info/left.2.trashinfo"), "old");
    CHECK(mkdir(in_base("data/Trash/files/left.3"), 0700) == 0);
    write_file(in_base("files/left"), "new");
    CHECK(tt_trash(in_base("files/left"), entry, sizeof entry) == 0);
    CHECK(strcmp(entry, in_base("data/Trash/info/left.4.trashinfo")) == 0);
    CHECK(has_text(in_base("data/Trash/files/left"), "old"));
    CHECK(has_text(in_base("data/Trash/info/left.2.trashinfo"), "old"));
    CHECK(!is_there(in_base("data/Trash/info/left.trashinfo")));
    CHECK(!is_there(in_base("data/Trash/info/left.3.trashinfo")));
    CHECK(tt_take_back(entry) == 0 && has_text(in_base("files/left"), "new"));
    CHECK(unlink(in_base("files/left")) == 0);
}

static void check_names(void)
{
    static const char *const names[] = {"100%", "%41", "a\nPath=b", "\xC4\x8D\xC5\xA1", "-rf",
                                        ".hidden", "..more", "a+b&c=d;#?", "\x01\x7F",
                                        "x.trashinfo"};
    char longest[256];
    char entry[ROOM];
    char path[2 * ROOM];

    for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
        snprintf(path, sizeof path, "%s/files/%s", base, names[i]);
        write_file(path, names[i]);
        CHECK(tt_trash(path, entry, sizeof entry) == 0);
        CHECK(!is_there(path));
        CHECK(tt_take_back(entry) == 0);
        CHECK(has_text(path, names[i]));
        CHECK(unlink(path) == 0);
    }
    /* As long as a name can be: the description would have a longer one. Each letter has two
     * bytes, and none may be cut in the middle. */
    for (int i = 0; i < 254; i++)
        longest[i] = i == 0 ? 'a' : i % 2 == 1 ? '\xC4' : '\x8D';
    longest[253] = '\0';
    snprintf(path, sizeof path, "%s/files/%s", base, longest);
    write_file(path, "long");
    CHECK(tt_trash(path, entry, sizeof entry) == 0);
    CHECK(strstr(entry, "\xC4\x8D.trashinfo") != NULL);
    CHECK(tt_take_back(entry) == 0 && has_text(path, "long"));
    CHECK(unlink(path) == 0);
}

static void check_folders_and_links(void)
{
    char entry[ROOM];
    char target[20] = "";

    CHECK(mkdir(in_base("files/folder"), 0755) == 0);
    write_file(in_base("files/folder/inside"), "in");
    CHECK(tt_trash(in_base("files/folder///"), entry, sizeof entry) == 0);
    CHECK(!is_there(in_base("files/folder")));
    CHECK(has_text(in_base("data/Trash/files/folder/inside"), "in"));
    CHECK(tt_take_back(entry) == 0 && has_text(in_base("files/folder/inside"), "in"));

    /* The link goes, not what it points to, also if that does not exist. */
    CHECK(symlink("folder", in_base("files/link")) == 0);
    CHECK(tt_trash(in_base("files/link"), entry, sizeof entry) == 0);
    CHECK(!is_there(in_base("files/link")) && is_there(in_base("files/folder/inside")));
    CHECK(tt_take_back(entry) == 0);
    CHECK(readlink(in_base("files/link"), target, sizeof target - 1) == 6);
    CHECK(strcmp(target, "folder") == 0);

    /* But a link on the way there is followed, so that the description has the real place. */
    CHECK(tt_trash(in_base("files/link/inside"), entry, sizeof entry) == 0);
    CHECK(unlink(in_base("files/link")) == 0);
    CHECK(tt_take_back(entry) == 0 && has_text(in_base("files/folder/inside"), "in"));
    CHECK(unlink(in_base("files/folder/inside")) == 0);

    CHECK(chdir(in_base("files/folder")) == 0);
    write_file("here", "here");
    CHECK(tt_trash("here", entry, sizeof entry) == 0 && !is_there("here"));
    CHECK(tt_take_back(entry) == 0 && has_text(in_base("files/folder/here"), "here"));
    CHECK(unlink("here") == 0 && chdir("/") == 0);
    CHECK(rmdir(in_base("files/folder")) == 0);
}

/* The way back never replaces anything. */
static void check_place_is_taken(void)
{
    char entry[ROOM];

    CHECK(mkdir(in_base("files/gone"), 0755) == 0);
    write_file(in_base("files/gone/a"), "old");
    CHECK(tt_trash(in_base("files/gone/a"), entry, sizeof entry) == 0);
    write_file(in_base("files/gone/a"), "new");
    CHECK(tt_take_back(entry) == TT_ERROR_SYSTEM && errno == EEXIST);
    CHECK(has_text(in_base("files/gone/a"), "new") && is_there(entry));
    CHECK(has_text(in_base("data/Trash/files/a"), "old"));
    CHECK(unlink(in_base("files/gone/a")) == 0);
    CHECK(symlink("nowhere", in_base("files/gone/a")) == 0);
    CHECK(tt_take_back(entry) == TT_ERROR_SYSTEM && errno == EEXIST);
    CHECK(!is_there(in_base("files/gone/nowhere")));

    CHECK(unlink(in_base("files/gone/a")) == 0 && rmdir(in_base("files/gone")) == 0);
    CHECK(tt_take_back(entry) == TT_ERROR_SYSTEM && errno == ENOENT);
    CHECK(has_text(in_base("data/Trash/files/a"), "old") && is_there(entry));
    CHECK(mkdir(in_base("files/gone"), 0755) == 0);
    CHECK(tt_take_back(entry) == 0 && has_text(in_base("files/gone/a"), "old"));

    CHECK(mkdir(in_base("files/gone/b"), 0755) == 0);
    CHECK(tt_trash(in_base("files/gone/b"), entry, sizeof entry) == 0);
    CHECK(mkdir(in_base("files/gone/b"), 0755) == 0); /* also not an empty folder */
    CHECK(tt_take_back(entry) == TT_ERROR_SYSTEM && errno == EEXIST);
    CHECK(rmdir(in_base("files/gone/b")) == 0 && tt_take_back(entry) == 0);
    CHECK(rmdir(in_base("files/gone/b")) == 0 && unlink(in_base("files/gone/a")) == 0);
    CHECK(rmdir(in_base("files/gone")) == 0);
}

/* After an error the file is where it was, and nothing of it is in the trash. */
static void check_refused(void)
{
    char entry[ROOM] = "";
    char small[20];
    int length = (int)strlen(in_base("data/Trash/info/stay.trashinfo"));

    CHECK(tt_trash(NULL, entry, sizeof entry) == TT_ERROR_VALUE);
    CHECK(tt_trash("", entry, sizeof entry) == TT_ERROR_VALUE);
    CHECK(tt_trash("/", entry, sizeof entry) == TT_ERROR_SYSTEM);
    CHECK(tt_trash(in_base("files/."), entry, sizeof entry) == TT_ERROR_SYSTEM);
    CHECK(tt_trash(in_base("files/.."), entry, sizeof entry) == TT_ERROR_SYSTEM);
    CHECK(tt_trash(in_base("files/none"), entry, sizeof entry) == TT_ERROR_SYSTEM &&
          errno == ENOENT);
    CHECK(tt_trash(in_base("none/none"), entry, sizeof entry) == TT_ERROR_SYSTEM &&
          errno == ENOENT);

    CHECK(mkdir(in_base("files/locked"), 0755) == 0);
    write_file(in_base("files/locked/stay"), "stay");
    CHECK(tt_trash(in_base("files/locked/stay"), entry, 0) == TT_ERROR_VALUE);
    CHECK(tt_trash(in_base("files/locked/stay"), small, sizeof small) == TT_ERROR_FULL);
    CHECK(tt_trash(in_base("files/locked/stay"), entry, length) == TT_ERROR_FULL);
    CHECK(has_text(in_base("files/locked/stay"), "stay"));
    CHECK(!is_there(in_base("data/Trash/info/stay.trashinfo")));
    if (geteuid() != 0) { /* root may do all */
        CHECK(chmod(in_base("files/locked"), 0555) == 0);
        CHECK(tt_trash(in_base("files/locked/stay"), entry, sizeof entry) == TT_ERROR_SYSTEM &&
              errno == EACCES);
        CHECK(chmod(in_base("files/locked"), 0755) == 0);
        CHECK(has_text(in_base("files/locked/stay"), "stay"));
    }
    CHECK(!is_there(in_base("data/Trash/info/stay.trashinfo")));
    CHECK(!is_there(in_base("data/Trash/files/stay")));
    keeps_old_name = 1;
    CHECK(tt_trash(in_base("files/locked/stay"), entry, sizeof entry) == TT_ERROR_SYSTEM &&
          errno == EACCES);
    keeps_old_name = 0;
    CHECK(has_text(in_base("files/locked/stay"), "stay"));
    CHECK(!is_there(in_base("data/Trash/info/stay.trashinfo")));
    CHECK(!is_there(in_base("data/Trash/files/stay")));

    /* The folder that has the trash in it, and what is there already. */
    CHECK(tt_trash(in_base("data"), entry, sizeof entry) == TT_ERROR_SYSTEM);
    CHECK(is_there(in_base("data/Trash/files")));
    CHECK(tt_trash(in_base("files/locked/stay"), entry, length + 1) == 0);
    CHECK(tt_trash(in_base("data/Trash/files/stay"), small, sizeof small) == TT_ERROR_VALUE);
    CHECK(tt_trash(in_base("data/Trash"), small, sizeof small) == TT_ERROR_VALUE);
    CHECK(tt_take_back(entry) == 0);
    CHECK(tt_trash(in_base("files/locked/stay"), NULL, 0) == 0);
    CHECK(has_text(in_base("data/Trash/files/stay"), "stay"));
    CHECK(rmdir(in_base("files/locked")) == 0);
}

/* Descriptions that another program wrote, or somebody who means no good. */
static void check_descriptions(void)
{
    static const struct {
        const char *text, *place; /* NULL: refused */
    } tries[] = {
        {"[Trash Info]\nPath=../files/one\n", NULL},
        {"[Trash Info]\nPath=a/..\n", NULL},
        {"[Trash Info]\nPath=%2E%2E/files/one\n", NULL},
        {"[Trash Info]\nPath=\n", NULL},
        {"[Trash Info]\nPath=a%00b\n", NULL},
        {"[Trash Info]\nPath=a%\n", NULL},
        {"[Trash Info]\nPath=a%2\n", NULL},
        {"[Trash Info]\nPath=a%zz\n", NULL},
        {"[Trash Info]\nDeletionDate=2027-01-01T00:00:00\n", NULL},
        {"Path=one\n", NULL},
        {"", NULL},
        /* In the user's trash, it can count from XDG_DATA_HOME on. */
        {"[Trash Info]\nColour=red\nPath=o%6ee\nPath=two\n", "data/one"},
        {"[Trash Info]\nDeletionDate=never\nPath=..one\n", "data/..one"},
        {"[Trash Info]\nPath=on", NULL}, /* the rest is missing */
    };
    static const char *const itself[] = {"Trash/files/one", "Trash/files/./one",
                                         "Trash/info/one.trashinfo"};
    char entry[ROOM];

    snprintf(entry, sizeof entry, "%s", in_base("data/Trash/info/one.trashinfo"));
    for (size_t i = 0; i < sizeof tries / sizeof *tries; i++) {
        write_file(in_base("data/Trash/files/one"), "one");
        write_file(entry, tries[i].text);
        if (tries[i].place == NULL) {
            CHECK(tt_take_back(entry) == TT_ERROR_SYSTEM && errno == EINVAL);
            CHECK(is_there(entry) && is_there(in_base("data/Trash/files/one")));
        } else {
            CHECK(tt_take_back(entry) == 0 && has_text(in_base(tries[i].place), "one"));
            CHECK(unlink(in_base(tries[i].place)) == 0);
        }
    }
    /* It names its own place in the trash, and must not be deleted there. */
    for (size_t i = 0; i < sizeof itself / sizeof *itself; i++) {
        char text[100];
        snprintf(text, sizeof text, "[Trash Info]\nPath=%s\n", itself[i]);
        write_file(in_base("data/Trash/files/one"), "one");
        write_file(entry, text);
        for (has_second_names = 0; has_second_names < 2; has_second_names++) {
            CHECK(tt_take_back(entry) == TT_ERROR_SYSTEM && errno == EEXIST);
            CHECK(is_there(entry) && has_text(in_base("data/Trash/files/one"), "one"));
        }
        has_second_names = 1;
    }
    CHECK(unlink(entry) == 0 && unlink(in_base("data/Trash/files/one")) == 0);
    CHECK(tt_take_back(NULL) == TT_ERROR_VALUE && tt_take_back("") == TT_ERROR_VALUE);
    CHECK(tt_take_back("info/a.trashinfo") == TT_ERROR_VALUE);
    CHECK(tt_take_back("/info/a.trashinfo") == TT_ERROR_VALUE);
    CHECK(tt_take_back("/a.trashinfo") == TT_ERROR_VALUE);
    CHECK(tt_take_back("/x/info/.trashinfo") == TT_ERROR_VALUE);
    CHECK(tt_take_back("/x/files/a.trashinfo") == TT_ERROR_VALUE);
    CHECK(tt_take_back("/x/info/a") == TT_ERROR_VALUE);
}

/* Another program saves a file there while ours is on its way back. */
static void check_somebody_comes_first(void)
{
    char entry[ROOM];
    char path[2 * ROOM];

    snprintf(path, sizeof path, "%s/files/busy", base);
    write_file(path, "old");
    CHECK(tt_trash(path, entry, sizeof entry) == 0);
    appears = path;
    CHECK(tt_take_back(entry) == TT_ERROR_SYSTEM && errno == EEXIST);
    CHECK(has_text(path, "new") && has_text(in_base("data/Trash/files/busy"), "old"));
    CHECK(unlink(path) == 0);
    also_back = entry; /* only one of the two has done it */
    CHECK(tt_take_back(entry) == 0 && has_text(path, "old"));
    CHECK(also_back == NULL && !is_there(entry));
    CHECK(!is_there(in_base("data/Trash/files/busy")) && unlink(path) == 0);
}

/* rename() says no, but it is done. Then the file must not be lost, in both directions. */
static void check_answer_is_lost(void)
{
    char entry[ROOM];

    has_second_names = 0;
    write_file(in_base("files/far"), "far");
    is_answer_lost = 1;
    CHECK(tt_trash(in_base("files/far"), entry, sizeof entry) == 0);
    CHECK(has_text(in_base("data/Trash/files/far"), "far") && is_there(entry));
    CHECK(tt_take_back(entry) == 0 && has_text(in_base("files/far"), "far"));
    CHECK(!is_there(entry));

    /* It still seems to be in the old place. Who took the new one away would delete it. */
    remembers = 1;
    CHECK(tt_trash(in_base("files/far"), entry, sizeof entry) == 0);
    remembers = 0;
    remembered[0][0] = '\0';
    CHECK(has_text(in_base("data/Trash/files/far"), "far") && is_there(entry));
    CHECK(tt_take_back(entry) == 0 && has_text(in_base("files/far"), "far"));

    linked = in_base("files/also");
    CHECK(tt_trash(in_base("files/far"), entry, sizeof entry) == 0);
    linked = NULL;
    CHECK(has_text(in_base("data/Trash/files/far"), "far") && is_there(entry));
    CHECK(tt_take_back(entry) == 0 && has_text(in_base("files/far"), "far"));
    CHECK(unlink(in_base("files/also")) == 0);

    /* A folder, which has another one in it by now and so counts more names. */
    CHECK(mkdir(in_base("files/folder"), 0755) == 0);
    remembers = 1;
    CHECK(tt_trash(in_base("files/folder"), entry, sizeof entry) == 0);
    remembers = 0;
    remembered[0][0] = '\0';
    CHECK(is_there(in_base("data/Trash/files/folder/new")) && is_there(entry));
    CHECK(tt_take_back(entry) == 0);
    CHECK(rmdir(in_base("files/folder/new")) == 0 && rmdir(in_base("files/folder")) == 0);

    /* Another program brings it back just now: its name there is not ours to take away. */
    is_answer_lost = 0;
    CHECK(tt_trash(in_base("files/far"), entry, sizeof entry) == 0);
    keeps_old_name = 1;
    CHECK(tt_take_back(entry) == 0);
    keeps_old_name = 0;
    CHECK(unlink(in_base("data/Trash/files/far")) == 0); /* the other one does this */
    CHECK(has_text(in_base("files/far"), "far"));
    CHECK(unlink(entry) == 0);
    is_answer_lost = 1;

    /* Without its description, nobody would know where it was. */
    unseen = in_base("files/unseen");
    CHECK(tt_trash(in_base("files/far"), entry, sizeof entry) == TT_ERROR_SYSTEM);
    CHECK(is_there(in_base("data/Trash/info/far.trashinfo")));
    CHECK(unlink(in_base("data/Trash/info/far.trashinfo")) == 0);
    unseen = NULL;
    is_answer_lost = 0;
    has_second_names = 1;
    CHECK(unlink(in_base("files/unseen")) == 0);
}

/* There is no room for the description. The Hurd does not know this limit. */
static void check_full_disk(void)
{
    char entry[ROOM];
    struct rlimit before;
    struct rlimit small;
    int result;
    int error;

    write_file(in_base("files/full"), "full");
    CHECK(getrlimit(RLIMIT_FSIZE, &before) == 0);
    small = before;
    small.rlim_cur = 10;
    signal(SIGXFSZ, SIG_IGN);
    CHECK(setrlimit(RLIMIT_FSIZE, &small) == 0);
    result = tt_trash(in_base("files/full"), entry, sizeof entry);
    error = errno;
    CHECK(setrlimit(RLIMIT_FSIZE, &before) == 0);
    if (result == 0) {
        CHECK(tt_take_back(entry) == 0);
    } else {
        CHECK(result == TT_ERROR_SYSTEM && error == EFBIG && entry[0] == '\0');
        CHECK(!is_there(in_base("data/Trash/info/full.trashinfo")));
    }
    CHECK(has_text(in_base("files/full"), "full") && unlink(in_base("files/full")) == 0);
}

/* Half of a description could name another file, so more than can be read is refused. */
static void check_long_description(void)
{
    FILE *file;

    write_file(in_base("data/Trash/files/one"), "one");
    write_file(in_base("data/Trash/info/one.trashinfo"), "[Trash Info]\nPath=one\n");
    file = fopen(in_base("data/Trash/info/one.trashinfo"), "a");
    CHECK(file != NULL);
    for (int i = 0; file != NULL && i < 100000; i++)
        fputs("Nobody has so much to say about one file, and we do not read it.\n", file);
    CHECK(file != NULL && fclose(file) == 0);
    CHECK(tt_take_back(in_base("data/Trash/info/one.trashinfo")) == TT_ERROR_SYSTEM &&
          errno == EFBIG);
    CHECK(has_text(in_base("data/Trash/files/one"), "one"));
    CHECK(unlink(in_base("data/Trash/files/one")) == 0);
    CHECK(unlink(in_base("data/Trash/info/one.trashinfo")) == 0);
}

/* Without XDG_DATA_HOME it is in the home folder, and all of the way there is made. */
static void check_home(void)
{
    char entry[ROOM];

    unsetenv("XDG_DATA_HOME");
    write_file(in_base("files/a"), "a");
    CHECK(tt_trash(in_base("files/a"), entry, sizeof entry) == 0);
    CHECK(strcmp(entry, in_base("home/.local/share/Trash/info/a.trashinfo")) == 0);
    CHECK(tt_take_back(entry) == 0 && has_text(in_base("files/a"), "a"));
    setenv("XDG_DATA_HOME", "not/whole", 1); /* the specification wants it to be ignored */
    CHECK(tt_trash(in_base("files/a"), entry, sizeof entry) == 0);
    CHECK(strcmp(entry, in_base("home/.local/share/Trash/info/a.trashinfo")) == 0);
    setenv("XDG_DATA_HOME", in_base("data"), 1);
}

/* ---- Other disks ---- */

static void check_choice(void)
{
    char own[2 * ROOM];
    char in_shared[2 * ROOM];
    char *trash;
    struct stat about;

    CHECK(mkdir(in_base("top"), 0755) == 0);
    snprintf(own, sizeof own, "%s/top/.Trash-%lu", base, (unsigned long)geteuid());
    snprintf(in_shared, sizeof in_shared, "%s/top/.Trash/%lu", base, (unsigned long)geteuid());

    /* One for all without the sticky bit, or as a link, may not be used. */
    CHECK(mkdir(in_base("top/.Trash"), 0777) == 0);
    trash = tti_trash_at(in_base("top"));
    CHECK(trash != NULL && strcmp(trash, own) == 0 && !is_there(in_shared));
    CHECK(stat(own, &about) == 0 && (about.st_mode & 0777) == 0700);
    free(trash);
    CHECK(rename(in_base("top/.Trash"), in_base("top/real")) == 0);
    CHECK(chmod(in_base("top/real"), 01777) == 0);
    CHECK(symlink("real", in_base("top/.Trash")) == 0);
    trash = tti_trash_at(in_base("top"));
    CHECK(trash != NULL && strcmp(trash, own) == 0 && !is_there(in_shared));
    free(trash);

    CHECK(unlink(in_base("top/.Trash")) == 0);
    CHECK(rename(in_base("top/real"), in_base("top/.Trash")) == 0);
    trash = tti_trash_at(in_base("top"));
    CHECK(trash != NULL && strcmp(trash, in_shared) == 0 && is_there(in_shared));
    free(trash);

    /* In place of our folder there is a link: somebody wants to have what we throw away. */
    CHECK(rmdir(in_shared) == 0 && symlink(base, in_shared) == 0);
    trash = tti_trash_at(in_base("top"));
    CHECK(trash != NULL && strcmp(trash, own) == 0);
    free(trash);
    CHECK(rmdir(own) == 0 && symlink(base, own) == 0);
    errno = 0;
    CHECK(tti_trash_at(in_base("top")) == NULL && errno == ENOTDIR);
}

/* A description there counts from the top folder on, and can say nothing about other disks. */
static void check_back_on_other(void)
{
    static const char *const folders[] = {"disk/.Trash-7", "disk/.Trash/7"};

    CHECK(mkdir(in_base("disk"), 0755) == 0 && mkdir(in_base("disk/.Trash"), 0755) == 0);
    CHECK(chmod(in_base("disk/.Trash"), 01777) == 0);
    for (int i = 0; i < 2; i++) {
        char path[2 * ROOM];
        char text[3 * ROOM];
        char entry[3 * ROOM];

        CHECK(mkdir(in_base(folders[i]), 0700) == 0);
        snprintf(path, sizeof path, "%s/files", folders[i]);
        CHECK(mkdir(in_base(path), 0700) == 0);
        snprintf(path, sizeof path, "%s/info", folders[i]);
        CHECK(mkdir(in_base(path), 0700) == 0);
        snprintf(path, sizeof path, "%s/files/b", folders[i]);
        write_file(in_base(path), "b");
        snprintf(entry, sizeof entry, "%s/%s/info/b.trashinfo", base, folders[i]);
        snprintf(text, sizeof text, "[Trash Info]\nPath=%s/files/b\n", base);
        write_file(entry, text);
        CHECK(tt_take_back(entry) == TT_ERROR_SYSTEM && errno == EINVAL);
        write_file(entry, "[Trash Info]\nPath=b\n");
        CHECK(tt_take_back(entry) == 0 && has_text(in_base("disk/b"), "b"));
        CHECK(unlink(in_base("disk/b")) == 0);
    }
}

static int is_refused(const char *entry, int error)
{
    return tt_take_back(entry) == TT_ERROR_SYSTEM && errno == error && is_there(entry) &&
           !is_there(in_base("disk/c"));
}

/* Nothing comes back from where others could have put it. After check_back_on_other(). */
static void check_bad_trash(void)
{
    char entry[2 * ROOM];

    snprintf(entry, sizeof entry, "%s/disk/.Trash/7/info/c.trashinfo", base);
    write_file(in_base("disk/.Trash/7/files/c"), "c");
    write_file(entry, "[Trash Info]\nPath=c\n");
    CHECK(chmod(in_base("disk/.Trash"), 0777) == 0);
    CHECK(is_refused(entry, EACCES));
    CHECK(chmod(in_base("disk/.Trash"), 01777) == 0);

    CHECK(rename(in_base("disk/.Trash"), in_base("disk/real")) == 0);
    CHECK(symlink("real", in_base("disk/.Trash")) == 0);
    CHECK(is_refused(entry, ENOTDIR));
    CHECK(unlink(in_base("disk/.Trash")) == 0);
    CHECK(rename(in_base("disk/real"), in_base("disk/.Trash")) == 0);

    CHECK(rename(in_base("disk/.Trash/7"), in_base("disk/.Trash/8")) == 0);
    CHECK(symlink("8", in_base("disk/.Trash/7")) == 0);
    CHECK(is_refused(entry, ENOTDIR));
    CHECK(unlink(in_base("disk/.Trash/7")) == 0);
    CHECK(rename(in_base("disk/.Trash/8"), in_base("disk/.Trash/7")) == 0);

    CHECK(rename(in_base("disk/.Trash/7/files"), in_base("disk/.Trash/7/real")) == 0);
    CHECK(symlink("real", in_base("disk/.Trash/7/files")) == 0);
    CHECK(is_refused(entry, ENOTDIR));
    CHECK(unlink(in_base("disk/.Trash/7/files")) == 0);
    CHECK(rename(in_base("disk/.Trash/7/real"), in_base("disk/.Trash/7/files")) == 0);
    CHECK(tt_take_back(entry) == 0 && has_text(in_base("disk/c"), "c"));
}

/* With a real one, that nobody else uses: the trash there would be the user's. */
static void check_other_disk(const char *disk)
{
    char folder[200];
    char trash[200];
    char path[300];
    char entry[ROOM];
    struct stat here;
    struct stat there;

    snprintf(folder, sizeof folder, "%s/folder", disk);
    snprintf(trash, sizeof trash, "%s/.Trash-%lu/", disk, (unsigned long)geteuid());
    CHECK(stat(base, &here) == 0 && stat(disk, &there) == 0 && here.st_dev != there.st_dev);
    CHECK(mkdir(folder, 0755) == 0);
    snprintf(path, sizeof path, "%s/a b", folder);
    write_file(path, "ab");
    CHECK(tt_trash(path, entry, sizeof entry) == 0 && !is_there(path));
    CHECK(strncmp(entry, trash, strlen(trash)) == 0);
    CHECK(strstr(read_file(entry), "\nPath=folder/a%20b\n") != NULL);
    CHECK(tt_take_back(entry) == 0 && has_text(path, "ab"));
}

/* With the folder of an empty other disk, only that is tested. */
int main(int count, char **words)
{
    char made[] = "/tmp/twotone-trash-XXXXXX";
    char *real = mkdtemp(made) == NULL ? NULL : realpath(made, NULL);

    if (real == NULL) {
        perror("No folder for the test");
        return 1;
    }
    snprintf(base, sizeof base, "%s", real);
    free(real);
    setenv("HOME", in_base("home"), 1); /* it does not exist yet */
    setenv("XDG_DATA_HOME", in_base("data"), 1);
    CHECK(mkdir(in_base("files"), 0755) == 0);
    has_second_names = 1;
    if (count > 1) {
        check_other_disk(words[1]);
        CHECK(nftw(base, remove_one, 20, FTW_DEPTH | FTW_PHYS) == 0);
        return CHECK_RESULT();
    }
    check_there_and_back();
    check_same_name();
    check_leftovers();
    check_names();
    check_folders_and_links();
    check_place_is_taken();
    check_refused();
    check_descriptions();
    check_somebody_comes_first();
    check_answer_is_lost();
    check_full_disk();
    check_long_description();
    check_home();
    check_choice();
    check_back_on_other();
    check_bad_trash();
    CHECK(nftw(base, remove_one, 20, FTW_DEPTH | FTW_PHYS) == 0);
    return CHECK_RESULT();
}
