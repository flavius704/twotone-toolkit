/* Several starts of a program. This one starts itself. */
#include "check.h"
#include "one_copy.h"
#include "twotone.h"

#include <dirent.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

enum { FIRST = 10, HANDED = 11, NO_SERVER = 12, WRONG = 13 }; /* how a start ends */

static const char *self;
static char name[40];
static tt_event event;

static int64_t clock_ms(void)
{
    struct timespec now;

    clock_gettime(CLOCK_MONOTONIC, &now);
    return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

/* As another start of the program. With "stay" it goes on for a moment if it is the first, and
 * its answer is how many others have come. */
static int be_started(int count, char **arguments)
{
    int wait = strcmp(arguments[2], "wait") == 0;
    int stays = strcmp(arguments[2], "stay") == 0;
    int64_t end = clock_ms() + 4000;
    int others = 0;
    int result;

    if (tt_init(TT_API_1) != 0)
        return NO_SERVER;
    result = tt_hand_over(arguments[1], (const char *const *)arguments + 3, count - 3, wait);
    while (result == 0 && stays && clock_ms() < end)
        if (tt_wait(&event, 100) == 1 && event.type == TT_EVENT_HANDED) {
            others++;
            tt_handed_done(event.item);
        }
    tt_quit();
    if (stays && result == 0)
        return 100 + others;
    return result == 0 ? FIRST : result == 1 ? HANDED : WRONG;
}

static pid_t start(const char *how, const char *file, const char *second)
{
    pid_t child = fork();

    if (child == 0) {
        execl(self, self, name, how, file, second, (char *)NULL);
        _exit(1);
    }
    return child;
}

static int end_of(pid_t child)
{
    int status = 0;

    waitpid(child, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

/* The item of the next hand-over, or 0. */
static int next_handed(int timeout)
{
    int64_t end = clock_ms() + timeout;

    while (clock_ms() < end)
        if (tt_wait(&event, 50) == 1 && event.type == TT_EVENT_HANDED)
            return event.item;
    return 0;
}

static void check_calls(void)
{
    const char *file = "file";
    const char *empty = "";
    char buffer[10];

    CHECK(tt_hand_over(name, NULL, 0, 0) == TT_ERROR_NOT_STARTED);
    CHECK(tt_handed(1, 0, NULL, 0) == TT_ERROR_NOT_STARTED);
    CHECK(tt_handed_done(1) == TT_ERROR_NOT_STARTED && tt_present(1) == TT_ERROR_NOT_STARTED);
    CHECK(tt_init(TT_API_1) == 0);
    CHECK(tt_hand_over(NULL, NULL, 0, 0) == TT_ERROR_VALUE);
    CHECK(tt_hand_over("", NULL, 0, 0) == TT_ERROR_VALUE);
    CHECK(tt_hand_over("../a", NULL, 0, 0) == TT_ERROR_VALUE);
    CHECK(tt_hand_over("..", NULL, 0, 0) == TT_ERROR_VALUE);
    CHECK(tt_hand_over(name, NULL, 1, 0) == TT_ERROR_VALUE);
    CHECK(tt_hand_over(name, &file, -1, 0) == TT_ERROR_VALUE);
    CHECK(tt_hand_over(name, &empty, 1, 0) == TT_ERROR_VALUE);
    CHECK(tt_descriptors(NULL, 0) == 2);
    CHECK(tt_hand_over(name, &file, 1, 0) == 0);
    CHECK(tt_descriptors(NULL, 0) == 3);
    CHECK(tt_hand_over(name, &file, 1, 0) == TT_ERROR_VALUE); /* once is enough */
    CHECK(tt_handed(1, 0, buffer, 10) == TT_ERROR_HANDLE && tt_handed_done(0) == TT_ERROR_HANDLE);
}

static void check_files(void)
{
    char path[1000];
    char folder[500];
    char expected[600];
    int64_t before;
    pid_t child = start("go", "a file.txt", "/tmp/other\n\xFF");
    int item = next_handed(10000);
    int length;

    CHECK(item > 0 && event.value == 2 && event.window == 0);
    CHECK(end_of(child) == HANDED); /* it does not wait */
    CHECK(getcwd(folder, sizeof folder) != NULL);
    snprintf(expected, sizeof expected, "%s/a file.txt", folder);
    length = (int)strlen(expected);
    CHECK(tt_handed(item, 0, NULL, 0) == length);
    CHECK(tt_handed(item, 0, path, sizeof path) == length && strcmp(path, expected) == 0);
    CHECK(tt_handed(item, 0, path, length) == length && path[0] == 0); /* no half of a path */
    CHECK(tt_handed(item, 0, path, length + 1) == length && strcmp(path, expected) == 0);
    CHECK(tt_handed(item, 1, path, sizeof path) == 12 && strcmp(path, "/tmp/other\n\xFF") == 0);
    CHECK(tt_handed(item, 2, path, sizeof path) == TT_ERROR_VALUE);
    CHECK(tt_handed(item, -1, path, sizeof path) == TT_ERROR_VALUE);
    CHECK(tt_handed_done(item) == 0 && tt_handed_done(item) == TT_ERROR_HANDLE);
    /* Without files it is only a wish to see the window. */
    child = start("go", NULL, NULL);
    item = next_handed(10000);
    CHECK(item > 0 && event.value == 0 && end_of(child) == HANDED);
    CHECK(tt_handed(item, 0, path, sizeof path) == TT_ERROR_VALUE && tt_handed_done(item) == 0);
    /* It waits as long as it takes. */
    child = start("wait", "file", NULL);
    item = next_handed(10000);
    CHECK(item > 0);
    before = clock_ms();
    CHECK(tt_wait(&event, 1500) == 0 && clock_ms() - before >= 1500);
    CHECK(waitpid(child, NULL, WNOHANG) == 0);
    CHECK(tt_handed_done(item) == 0 && end_of(child) == HANDED);
    /* If somebody has lost patience, nothing happens. */
    child = start("wait", "file", NULL);
    item = next_handed(10000);
    kill(child, SIGKILL);
    end_of(child);
    CHECK(tt_wait(&event, 100) == 0 && tt_handed_done(item) == 0);
}

/* A program that forgets tt_handed_done() still gets what comes. */
static void check_forgetful(void)
{
    int first = 0;
    int last = 0;

    for (int i = 0; i < 40; i++) {
        pid_t child = start("go", "file", NULL);
        last = next_handed(10000);
        CHECK(last > 0 && end_of(child) == HANDED);
        first = i == 0 ? last : first;
    }
    CHECK(tt_handed_done(first) == TT_ERROR_HANDLE && tt_handed_done(last) == 0);
}

/* This copy hangs. The other start does not wait for it, and later the file is not opened here
 * as well. */
static void check_hanging(void)
{
    int64_t before = clock_ms();
    pid_t child = start("go", "file", NULL);

    CHECK(end_of(child) == FIRST);
    CHECK(clock_ms() - before >= 1000);
    CHECK(next_handed(300) == 0);
}

/* Whatever knocks, this copy goes on. */
static void check_strangers(const char *path)
{
    static const char *const sent[] = {"", "x", "\1", "\1\0\377\377\377\377", "\1\0\0\0\0\0",
                                       "\1\0\3\0\0\0abc", "\1\0\3\0\0\0ab"};
    static const int lengths[] = {0, 1, 1, 6, 6, 9, 8};
    struct sockaddr_un address = {.sun_family = AF_UNIX};
    pid_t child;
    int item;

    CHECK(strlen(path) < sizeof address.sun_path);
    if (strlen(path) >= sizeof address.sun_path)
        return;
    strcpy(address.sun_path, path);
    for (int closes = 0; closes < 2; closes++)
        for (size_t i = 0; i < sizeof lengths / sizeof *lengths; i++) {
            int fd = socket(AF_UNIX, SOCK_STREAM, 0);
            int64_t before = clock_ms();
            CHECK(connect(fd, (struct sockaddr *)&address, sizeof address) == 0);
            CHECK(write(fd, sent[i], (size_t)lengths[i]) == lengths[i]);
            if (closes)
                close(fd);
            CHECK(tt_wait(&event, 0) == 0);
            CHECK(clock_ms() - before < 1500);
            if (!closes)
                close(fd);
        }
    child = start("go", "file", NULL);
    item = next_handed(10000);
    CHECK(item > 0 && end_of(child) == HANDED && tt_handed_done(item) == 0);
}

/* The program waits by itself, as with GLib. */
static void check_own_loop(void)
{
    int descriptors[3];
    struct pollfd waiting[3];
    pid_t child;
    int item = 0;

    while (tt_wait(&event, 0) > 0)
        ;
    CHECK(tt_descriptors(descriptors, 3) == 3);
    for (int i = 0; i < 3; i++)
        waiting[i] = (struct pollfd){descriptors[i], POLLIN, 0};
    child = start("go", "file", NULL);
    while (item == 0 && poll(waiting, 3, 10000) > 0)
        while (tt_wait(&event, 0) > 0)
            if (event.type == TT_EVENT_HANDED)
                item = event.item;
    CHECK(item > 0 && end_of(child) == HANDED && tt_handed_done(item) == 0);
}

/* 1 if this copy can become the first one. */
static int is_first(void)
{
    int result;

    CHECK(tt_init(TT_API_1) == 0);
    result = tt_hand_over(name, NULL, 0, 0);
    tt_quit();
    return result == 0;
}

/* All at the same moment: one is the first, and has got the files of all others. */
static void check_together(void)
{
    enum { STARTS = 8 };
    pid_t children[STARTS];
    int first = 0;
    int others = 0;

    for (int i = 0; i < STARTS; i++)
        children[i] = start("stay", "file", NULL);
    for (int i = 0; i < STARTS; i++) {
        int end = end_of(children[i]);
        if (end >= 100) {
            first++;
            CHECK(end == 100 + STARTS - 1);
        }
        others += end == HANDED;
    }
    CHECK(first == 1 && others == STARTS - 1);
}

static void check_crash(void)
{
    pid_t child = start("stay", "file", NULL);

    CHECK(tt_init(TT_API_1) == 0);
    poll(NULL, 0, 1000);
    CHECK(tt_hand_over(name, NULL, 0, 0) == 1);
    tt_quit();
    kill(child, SIGKILL);
    end_of(child);
    CHECK(is_first()); /* although the socket is still there */
}

int main(int count, char **arguments)
{
    char folder[] = "/tmp/twotone-test-XXXXXX";
    char path[600];
    char command[700];
    DIR *found;
    int64_t before;

    if (count > 2)
        return be_started(count, arguments);
    self = arguments[0];
    snprintf(name, sizeof name, "test-%ld", (long)getpid());
    /* Not where the programs of this user are. The Wayland server is found there, too, so that
     * gets its whole path. */
    if (getenv("WAYLAND_DISPLAY") != NULL && getenv("XDG_RUNTIME_DIR") != NULL &&
        getenv("WAYLAND_DISPLAY")[0] != '/') {
        snprintf(path, sizeof path, "%s/%s", getenv("XDG_RUNTIME_DIR"), getenv("WAYLAND_DISPLAY"));
        setenv("WAYLAND_DISPLAY", path, 1);
    }
    CHECK(mkdtemp(folder) != NULL);
    setenv("XDG_RUNTIME_DIR", folder, 1);
    check_calls();
    /* The socket is the only file that is no lock. */
    snprintf(path, sizeof path, "%s/twotone", folder);
    found = opendir(path);
    CHECK(found != NULL);
    for (struct dirent *entry; found != NULL && (entry = readdir(found)) != NULL;)
        if (strncmp(entry->d_name, name, strlen(name)) == 0 &&
            strstr(entry->d_name, ".lock") == NULL)
            snprintf(path, sizeof path, "%s/twotone/%s", folder, entry->d_name);
    closedir(found);
    check_files();
    check_strangers(path);
    check_own_loop();
    check_forgetful();
    check_hanging();
    tt_quit();
    CHECK(access(path, F_OK) != 0);
    CHECK(is_first());
    check_crash();
    check_together();
    /* In a folder that is too deep for a socket, or that nobody can write, it only cannot work.
     * That takes no time. */
    before = clock_ms();
    snprintf(path, sizeof path, "%s/%0100d", folder, 0);
    CHECK(mkdir(path, 0700) == 0 && setenv("XDG_RUNTIME_DIR", path, 1) == 0);
    CHECK(tt_init(TT_API_1) == 0 && tt_hand_over(name, NULL, 0, 0) == 0);
    CHECK(tt_descriptors(NULL, 0) == 2 && clock_ms() - before < 900);
    tt_quit();
    setenv("XDG_RUNTIME_DIR", folder, 1);
    /* A folder that others can open is not used. */
    snprintf(path, sizeof path, "%s/twotone", folder);
    CHECK(chmod(path, 0755) == 0 && is_first());
    snprintf(command, sizeof command, "rm -rf '%s'", folder);
    CHECK(system(command) == 0);
    /* The one in /tmp was used instead. Nothing of this test stays there. */
    snprintf(command, sizeof command, "rm -f /tmp/twotone-%ld/%s-*", (long)geteuid(), name);
    CHECK(system(command) == 0);
    return CHECK_RESULT();
}
