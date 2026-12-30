/* Several starts of a program. This one starts itself. */
#include "check.h"
#include "one_copy.h"
#include "twotone.h"

#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

enum { FIRST = 10, HANDED = 11, NO_SERVER = 12, WRONG = 13 }; /* how a start ends */

static const char *self;
static char name[40];
static char socket_path[600];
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

/* Until another start has become the first copy, however slow the computer is. */
static void wait_for_first(void)
{
    for (int i = 0; i < 1000 && access(socket_path, F_OK) != 0; i++)
        poll(NULL, 0, 10);
}

/* Until another start knocks. */
static void wait_for_knock(void)
{
    struct pollfd waiting = {tti_one_copy_door(), POLLIN, 0};

    CHECK(poll(&waiting, 1, 10000) == 1);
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

/* A start that the test itself plays: it only sends this. */
static int knock(const char *path, const void *bytes, size_t length)
{
    struct sockaddr_un address = {.sun_family = AF_UNIX};
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);

    strcpy(address.sun_path, path);
    CHECK(connect(fd, (struct sockaddr *)&address, sizeof address) == 0);
    CHECK(send(fd, bytes, length, 0) == (ssize_t)length);
    return fd;
}

/* The other start hears that its files are open when the program has got the event, not before:
 * the library has read them earlier, and until then all kinds of things can happen. */
static void check_moment(const char *path)
{
    static const char message[] = "\1\0\11\0\0\0\0/a file"; /* no token, and one file */
    struct pollfd answer;
    char byte = 0;
    int pages = tt_pages(tt_window("Pages", 2));
    int page = tt_page(pages, "Page");
    int number = 0;

    /* The next one gets the same number as the page, which must not matter. */
    while (number < page - 1 || number == 0) {
        int fd = knock(path, message, sizeof message);
        number = next_handed(1000);
        CHECK(number > 0 && tt_handed_done(number) == 0);
        close(fd);
        while (number >= page)
            page = tt_page(pages, "Page");
    }
    /* tt_wake() comes from the same look at all descriptors, and is before it in the queue. */
    answer = (struct pollfd){knock(path, message, sizeof message), POLLIN, 0};
    tt_wake();
    CHECK(tt_wait(&event, 1000) == 1 && event.type == TT_EVENT_WAKE);
    CHECK(poll(&answer, 1, 0) == 0);
    CHECK(tt_remove_page(page) == 0);
    CHECK(next_handed(1000) == page && event.value == 1);
    CHECK(poll(&answer, 1, 0) == 1 && read(answer.fd, &byte, 1) == 1 && byte == 'O');
    CHECK(tt_handed_done(event.item) == 0);
    close(answer.fd);
    /* Whoever has lost patience has opened them itself. */
    answer.fd = knock(path, message, sizeof message);
    tt_wake();
    CHECK(tt_wait(&event, 1000) == 1 && event.type == TT_EVENT_WAKE);
    close(answer.fd);
    CHECK(next_handed(300) == 0);
}

/* A token goes on to the display server, which ends the connection if it is too long. */
static void check_token(const char *path)
{
    enum { MOST = 255 };
    char message[6 + MOST + 2] = {1, 0, 0, 1};

    memset(message + 6, 'a', MOST);
    close(knock(path, message, 6 + MOST + 1));
    CHECK(next_handed(100) == 0); /* closed already */
    for (int more = 0; more < 2; more++) {
        int fd;
        message[2] = (char)more; /* 256 or 257 bytes with the 0 */
        message[6 + MOST + more - 1] = 'a';
        message[6 + MOST + more] = 0;
        fd = knock(path, message, (size_t)(6 + MOST + 1 + more));
        CHECK((next_handed(300) > 0) == (more == 0));
        close(fd);
    }
}

/* Then nobody can come in, but the program goes on, and does not turn in circles. */
static void check_no_descriptors(const char *path)
{
    static int taken[4096];
    struct rlimit before;
    struct rlimit few;
    int count = 0;
    int fd = knock(path, "", 0);
    char byte;

    CHECK(getrlimit(RLIMIT_NOFILE, &before) == 0);
    few = before;
    few.rlim_cur = 100;
    CHECK(setrlimit(RLIMIT_NOFILE, &few) == 0);
    while (count < 4096 && (taken[count] = dup(0)) >= 0)
        count++;
    CHECK(tt_wait(&event, 200) == 0 && read(fd, &byte, 1) == 0); /* it was sent away */
    while (count > 0)
        close(taken[--count]);
    CHECK(setrlimit(RLIMIT_NOFILE, &before) == 0);
    close(fd);
}

/* The time for all of them may not grow with the square of their number. */
static void check_many(const char *path)
{
    enum { FILES = 100000, LENGTH = 1 + 2 * FILES };
    char *message = calloc(1, 6 + LENGTH);
    int64_t before;
    char name_of[4];
    int fd;
    int right = 0;

    if (message == NULL)
        return;
    message[0] = 1;
    for (int i = 0; i < 4; i++)
        message[2 + i] = (char)(LENGTH >> 8 * i & 0xFF);
    for (int i = 0; i < FILES; i++)
        message[7 + 2 * i] = (char)('a' + i % 26);
    if (fork() == 0) {
        fd = knock(path, message, 6 + LENGTH);
        _exit(read(fd, name_of, 1) == 1 ? 0 : 1);
    }
    CHECK(next_handed(2000) > 0 && event.value == FILES);
    CHECK(wait(&fd) > 0 && WIFEXITED(fd) && WEXITSTATUS(fd) == 0);
    before = clock_ms();
    for (int i = 0; i < FILES; i++)
        right += tt_handed(event.item, i, name_of, 4) == 1 && name_of[0] == 'a' + i % 26;
    CHECK(right == FILES && clock_ms() - before < 1000);
    CHECK(tt_handed(event.item, 5, name_of, 4) == 1 && name_of[0] == 'f'); /* and back */
    CHECK(tt_handed_done(event.item) == 0);
    free(message);
}

/* The first copy ends while another start waits for its answer: that one takes its place, and
 * can be reached. */
static void check_ending(void)
{
    pid_t next;

    CHECK(tt_init(TT_API_1) == 0 && tt_hand_over(name, NULL, 0, 0) == 0);
    next = start("stay", "file", NULL);
    wait_for_knock();
    tt_quit();
    wait_for_first(); /* or the third one could be faster, and take the place */
    CHECK(end_of(start("go", "file", NULL)) == HANDED);
    CHECK(end_of(next) == 101);
    /* The same if the program ends at another event that was before it. */
    CHECK(tt_init(TT_API_1) == 0 && tt_hand_over(name, NULL, 0, 0) == 0);
    next = start("go", "file", NULL);
    wait_for_knock();
    tt_wake();
    CHECK(tt_wait(&event, 1000) == 1 && event.type == TT_EVENT_WAKE);
    tt_quit();
    CHECK(end_of(next) == FIRST);
}

/* Files that cannot be handed over do not matter if nobody is there. */
static void check_no_message(void)
{
    enum { FILES = 1100, LENGTH = 1000 };
    static char file[LENGTH + 1];
    static const char *files[FILES];
    pid_t child;

    memset(file, '/', LENGTH);
    for (int i = 0; i < FILES; i++)
        files[i] = file;
    CHECK(tt_init(TT_API_1) == 0 && tt_hand_over(name, files, FILES, 0) == 0);
    CHECK(tt_descriptors(NULL, 0) == 3);
    child = start("go", "file", NULL);
    CHECK(next_handed(10000) > 0 && end_of(child) == HANDED);
    tt_quit();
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
    wait_for_first();
    CHECK(tt_hand_over(name, NULL, 0, 0) == 1);
    tt_quit();
    kill(child, SIGKILL);
    end_of(child);
    CHECK(is_first()); /* although the socket is still there */
}

/* How many sockets are in this folder. */
static int files_of(const char *folder)
{
    DIR *found = opendir(folder);
    int count = 0;

    CHECK(found != NULL);
    for (struct dirent *entry; found != NULL && (entry = readdir(found)) != NULL;)
        count += strncmp(entry->d_name, name, strlen(name)) == 0 &&
                 strstr(entry->d_name, ".lock") == NULL;
    if (found != NULL)
        closedir(found);
    return count;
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
    snprintf(socket_path, sizeof socket_path, "%s", path);
    check_files();
    check_strangers(path);
    check_moment(path);
    check_token(path);
    check_no_descriptors(path);
    check_many(path);
    check_own_loop();
    check_forgetful();
    check_hanging();
    tt_quit();
    CHECK(access(path, F_OK) != 0);
    CHECK(is_first());
    check_crash();
    check_together();
    check_ending();
    check_no_message();
    /* In a folder that is too deep for a socket, or that nobody can write, it only cannot work.
     * That takes no time. */
    before = clock_ms();
    snprintf(path, sizeof path, "%s/%0100d", folder, 0);
    CHECK(mkdir(path, 0700) == 0 && setenv("XDG_RUNTIME_DIR", path, 1) == 0);
    CHECK(tt_init(TT_API_1) == 0 && tt_hand_over(name, NULL, 0, 0) == 0);
    CHECK(tt_descriptors(NULL, 0) == 2 && clock_ms() - before < 900);
    tt_quit();
    setenv("XDG_RUNTIME_DIR", folder, 1);
    /* Nor is a link to one, which somebody else could have put there. */
    snprintf(path, sizeof path, "%s/twotone", folder);
    snprintf(command, sizeof command, "%s/other", folder);
    CHECK(rename(path, command) == 0 && symlinkat(command, AT_FDCWD, path) == 0 && is_first());
    CHECK(tt_init(TT_API_1) == 0 && tt_hand_over(name, NULL, 0, 0) == 0);
    CHECK(files_of(command) == 0);
    tt_quit();
    CHECK(unlink(path) == 0 && rename(command, path) == 0);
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
