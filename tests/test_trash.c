/* The trash, in a folder of its own: HOME and XDG_DATA_HOME lead there, never to the user's. */
#define _XOPEN_SOURCE 700 /* for S_ISVTX */
#include "check.h"
#include "trash.h"
#include "twotone.h"

#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

enum { ROOM = 4096 };

static char base[ROOM]; /* all is in here */

/* The path of something in the base folder. Good until the fourth call after it. */
static const char *in_base(const char *name)
{
    static char paths[4][2 * ROOM];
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
        {"[Trash Info]\nDeletionDate=never\nPath=..one", "data/..one"},
    };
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
    CHECK(tt_take_back(NULL) == TT_ERROR_VALUE && tt_take_back("") == TT_ERROR_VALUE);
    CHECK(tt_take_back("info/a.trashinfo") == TT_ERROR_VALUE);
    CHECK(tt_take_back("/info/a.trashinfo") == TT_ERROR_VALUE);
    CHECK(tt_take_back("/a.trashinfo") == TT_ERROR_VALUE);
    CHECK(tt_take_back("/x/info/.trashinfo") == TT_ERROR_VALUE);
    CHECK(tt_take_back("/x/files/a.trashinfo") == TT_ERROR_VALUE);
    CHECK(tt_take_back("/x/info/a") == TT_ERROR_VALUE);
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

/* With a real one, if this system has one where everybody may write. */
static void check_other_disk(void)
{
    char folder[] = "/dev/shm/twotone-trash-XXXXXX";
    char trash[100];
    char path[200];
    char entry[ROOM];
    struct stat here;
    struct stat there;
    int had_trash;

    snprintf(trash, sizeof trash, "/dev/shm/.Trash-%lu", (unsigned long)geteuid());
    if (stat(base, &here) != 0 || stat("/dev/shm", &there) != 0 || here.st_dev == there.st_dev ||
        is_there("/dev/shm/.Trash") || mkdtemp(folder) == NULL) {
        printf("No other disk here: not tested\n");
        return;
    }
    had_trash = is_there(trash);
    snprintf(path, sizeof path, "%s/a b", folder);
    write_file(path, "ab");
    CHECK(tt_trash(path, entry, sizeof entry) == 0 && !is_there(path));
    CHECK(strncmp(entry, trash, strlen(trash)) == 0);
    CHECK(strstr(read_file(entry), "\nPath=twotone-trash-") != NULL);
    CHECK(strstr(read_file(entry), "/a%20b\n") != NULL);
    CHECK(tt_take_back(entry) == 0 && has_text(path, "ab"));
    CHECK(nftw(folder, remove_one, 20, FTW_DEPTH | FTW_PHYS) == 0);
    if (!had_trash) { /* only empty ones go */
        snprintf(path, sizeof path, "%s/files", trash);
        CHECK(rmdir(path) == 0);
        snprintf(path, sizeof path, "%s/info", trash);
        CHECK(rmdir(path) == 0 && rmdir(trash) == 0);
    }
}

int main(void)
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
    check_there_and_back();
    check_same_name();
    check_leftovers();
    check_names();
    check_folders_and_links();
    check_place_is_taken();
    check_refused();
    check_descriptions();
    check_home();
    check_choice();
    check_back_on_other();
    check_other_disk();
    CHECK(nftw(base, remove_one, 20, FTW_DEPTH | FTW_PHYS) == 0);
    return CHECK_RESULT();
}
