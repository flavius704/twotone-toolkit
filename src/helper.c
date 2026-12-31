#include "helper.h"
#include "event.h"
#include "twotone.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

/* What it says is not trusted. More than this at once, and it is no helper of ours. A thousand
 * printers need a tenth of it, and the window stands still while the lines are read. */
enum { BYTES_MOST = 1024 * 1024 };
enum { IN = 0, OUT = 1, PDF = 3 }; /* its descriptors */
enum { ABOVE = 10 };               /* ours are higher, so that they are never in the way */
enum { ROOM = 65536 };             /* of the socket. Some systems have only 8192 */

static const char GREETING[] = "twotone-print 1\n";
static const char MISSING[] = "The program twotone-print is missing";
static const char BROKEN[] = "The program twotone-print has ended";

struct tti_helper {
    int own;    /* our end of the socket */
    int bell;   /* only the thread uses these two */
    pid_t child;
    pthread_mutex_t lock; /* for the rest */
    char *bytes;          /* what has been read and not taken yet */
    size_t start, length, room;
    const char *fault;
    int is_unwanted, is_over; /* by the caller, and the thread */
};

static void clean_up(tti_helper *helper)
{
    pthread_mutex_destroy(&helper->lock);
    if (helper->own >= 0)
        close(helper->own);
    free(helper->bytes);
    free(helper);
}

/* ---- In the thread ---- */

/* 0 if it is too much. What waits is only moved when there is no more room behind it, and then
 * there is much: while it moves, the caller cannot take a line. */
static int keep(tti_helper *helper, const char *bytes, size_t length)
{
    size_t left = helper->length - helper->start;
    char *more;

    if (left + length > BYTES_MOST)
        return 0;
    if (helper->length + length > helper->room) {
        if (helper->start > 0)
            memmove(helper->bytes, helper->bytes + helper->start, left);
        helper->start = 0;
        helper->length = left;
        if (helper->room < 2 * (left + length)) {
            more = realloc(helper->bytes, 2 * (left + length));
            if (more == NULL)
                return 0;
            helper->bytes = more;
            helper->room = 2 * (left + length);
        }
    }
    memcpy(helper->bytes + helper->length, bytes, length);
    helper->length += length;
    return 1;
}

/* From here on, the caller may see the lines. 0 when nobody wants them. */
static int hand_over(tti_helper *helper, const char *bytes, size_t length)
{
    int goes_on;

    pthread_mutex_lock(&helper->lock);
    goes_on = !helper->is_unwanted && keep(helper, bytes, length);
    pthread_mutex_unlock(&helper->lock);
    if (goes_on)
        tti_ring(helper->bell);
    return goes_on;
}

/* Our end never waits by itself, because a question must not. So this waits. */
static ssize_t read_some(int fd, char *bytes, size_t size)
{
    struct pollfd end = {.fd = fd, .events = POLLIN};
    ssize_t count;

    do {
        poll(&end, 1, -1);
        count = read(fd, bytes, size);
    } while (count < 0 && (errno == EINTR || errno == EAGAIN));
    return count;
}

/* It says at first who it is. */
static int is_helper(int fd)
{
    char bytes[sizeof GREETING - 1];
    size_t length = 0;

    while (length < sizeof bytes) {
        ssize_t count = read_some(fd, bytes + length, sizeof bytes - length);
        if (count <= 0)
            return 0;
        length += (size_t)count;
    }
    return memcmp(bytes, GREETING, sizeof bytes) == 0;
}

/* The helper leaves its first process at once, so that no child of ours stays which the program
 * that uses us could find by accident. */
static void wait_for(pid_t child)
{
    while (waitpid(child, NULL, 0) < 0 && errno == EINTR)
        ;
}

static void *work(void *given)
{
    tti_helper *helper = given;
    int bell = helper->bell;
    int fd = helper->own; /* it stays open as long as the thread runs */
    char bytes[8192];
    ssize_t count;
    int is_ours = is_helper(fd);
    int is_forgotten;

    if (!is_ours)
        kill(helper->child, SIGKILL); /* or it could be waited for in vain */
    wait_for(helper->child);
    while (is_ours && (count = read_some(fd, bytes, sizeof bytes)) > 0 &&
           hand_over(helper, bytes, (size_t)count))
        ;
    shutdown(fd, SHUT_RDWR);
    pthread_mutex_lock(&helper->lock);
    helper->fault = BROKEN;
    helper->is_over = 1;
    is_forgotten = helper->is_unwanted;
    pthread_mutex_unlock(&helper->lock);
    if (is_forgotten)
        clean_up(helper);
    tti_ring(bell);
    close(bell);
    return NULL;
}

/* ---- Outside of it ---- */

static const char *path_of_helper(void)
{
    const char *path = getenv("TT_PRINT_HELPER");

    return path != NULL && path[0] == '/' ? path : TWOTONE_PRINT_HELPER;
}

/* The program that uses us can have signals blocked, or ignored. The helper has none of that. */
static int set_signals(posix_spawnattr_t *attributes)
{
    sigset_t none, usual;

    sigemptyset(&none);
    sigemptyset(&usual);
    sigaddset(&usual, SIGPIPE);
    sigaddset(&usual, SIGCHLD);
    sigaddset(&usual, SIGTERM);
    return posix_spawnattr_setsigmask(attributes, &none) == 0 &&
           posix_spawnattr_setsigdefault(attributes, &usual) == 0 &&
           posix_spawnattr_setflags(attributes, POSIX_SPAWN_SETSIGMASK |
                                                    POSIX_SPAWN_SETSIGDEF) == 0;
}

/* Without a file for the pages, the printers can still be seen. But then the helper must not find
 * something else there that belongs to the program. */
static int give_pages(posix_spawn_file_actions_t *actions, int pdf)
{
    return pdf >= 0 ? posix_spawn_file_actions_adddup2(actions, pdf, PDF)
                    : posix_spawn_file_actions_addopen(actions, PDF, "/dev/null", O_RDONLY, 0);
}

/* The Hurd forgets to clean up after a program that cannot be started, so we do not try it with
 * what is certainly none. */
static int is_program(const char *path)
{
    struct stat about;

    return stat(path, &about) == 0 && S_ISREG(about.st_mode) && access(path, X_OK) == 0;
}

/* NULL, or why not. */
static const char *start_program(tti_helper *helper, int its, int pdf)
{
    const char *path = path_of_helper();
    char name[] = "twotone-print";
    char *arguments[] = {name, NULL};
    posix_spawn_file_actions_t actions;
    posix_spawnattr_t attributes;
    int is_started = 0;

    if (!is_program(path))
        return MISSING;
    if (posix_spawn_file_actions_init(&actions) != 0)
        return BROKEN;
    if (posix_spawnattr_init(&attributes) == 0) {
        is_started = set_signals(&attributes) &&
                     posix_spawn_file_actions_adddup2(&actions, its, IN) == 0 &&
                     posix_spawn_file_actions_adddup2(&actions, its, OUT) == 0 &&
                     give_pages(&actions, pdf) == 0 &&
                     posix_spawn(&helper->child, path, &actions, &attributes, arguments,
                                 environ) == 0;
        posix_spawnattr_destroy(&attributes);
    }
    posix_spawn_file_actions_destroy(&actions);
    return is_started ? NULL : BROKEN;
}

/* A question goes out at once, or not at all, so there has to be room for the longest. */
static void make_room(int fd)
{
    int room = ROOM;

    setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &room, sizeof room);
    setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &room, sizeof room);
}

/* NULL, or why it does not work. */
static const char *start(tti_helper *helper, int pdf)
{
    const char *fault = BROKEN;
    int has_pages = pdf >= 0;
    int ends[2];
    int its;

    if (socketpair(AF_UNIX, SOCK_STREAM, 0, ends) != 0)
        return BROKEN;
    helper->own = fcntl(ends[0], F_DUPFD_CLOEXEC, ABOVE);
    its = fcntl(ends[1], F_DUPFD_CLOEXEC, ABOVE);
    if (has_pages)
        pdf = fcntl(pdf, F_DUPFD_CLOEXEC, ABOVE);
    close(ends[0]);
    close(ends[1]);
    if (helper->own >= 0 && its >= 0 && (pdf >= 0) == has_pages &&
        fcntl(helper->own, F_SETFL, O_NONBLOCK) == 0) {
        make_room(helper->own);
        make_room(its);
        fault = start_program(helper, its, pdf);
    }
    if (its >= 0)
        close(its);
    if (pdf >= 0)
        close(pdf);
    return fault;
}

tti_helper *tti_helper_start(int pdf)
{
    tti_helper *helper = calloc(1, sizeof *helper);

    if (helper == NULL)
        return NULL;
    if (pthread_mutex_init(&helper->lock, NULL) != 0) {
        free(helper);
        return NULL;
    }
    helper->own = -1;
    helper->bell = tti_bell();
    helper->fault = helper->bell < 0 ? BROKEN : start(helper, pdf);
    if (helper->fault != NULL) {
        helper->is_over = 1; /* and the window says why */
        if (helper->bell >= 0)
            close(helper->bell);
        return helper;
    }
    if (tti_thread(work, helper) == 0)
        return helper;
    shutdown(helper->own, SHUT_RDWR);
    wait_for(helper->child);
    close(helper->bell);
    clean_up(helper);
    return NULL;
}

const char *tti_helper_fault(tti_helper *helper)
{
    const char *fault;

    pthread_mutex_lock(&helper->lock);
    fault = helper->fault;
    pthread_mutex_unlock(&helper->lock);
    return fault;
}

int tti_helper_ask(tti_helper *helper, const char *question)
{
    size_t length = strlen(question);
    ssize_t sent;

    if (tti_helper_fault(helper) != NULL)
        return TT_ERROR_SYSTEM;
    do
        sent = send(helper->own, question, length, MSG_NOSIGNAL);
    while (sent < 0 && errno == EINTR);
    if (sent == (ssize_t)length)
        return 0;
    shutdown(helper->own, SHUT_RDWR); /* half a question has no answer */
    return TT_ERROR_SYSTEM;
}

char *tti_helper_line(tti_helper *helper)
{
    char *line = NULL;
    const char *start, *end;

    pthread_mutex_lock(&helper->lock);
    start = helper->bytes == NULL ? NULL : helper->bytes + helper->start;
    end = start == NULL ? NULL : memchr(start, '\n', helper->length - helper->start);
    if (end != NULL)
        line = malloc((size_t)(end - start) + 1);
    if (line != NULL) {
        memcpy(line, start, (size_t)(end - start));
        line[end - start] = '\0';
        helper->start += (size_t)(end - start) + 1;
    }
    pthread_mutex_unlock(&helper->lock);
    return line;
}

void tti_helper_stop(tti_helper *helper)
{
    int is_over;

    if (helper == NULL)
        return;
    pthread_mutex_lock(&helper->lock);
    helper->is_unwanted = 1;
    is_over = helper->is_over;
    if (!is_over)
        shutdown(helper->own, SHUT_RDWR); /* wakes the thread, and the program ends */
    pthread_mutex_unlock(&helper->lock);
    if (is_over)
        clean_up(helper);
}
