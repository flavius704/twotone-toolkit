/* Files larger than 2 GB on 32-bit systems. */
#define _FILE_OFFSET_BITS 64
#define _XOPEN_SOURCE 700 /* for realpath() */

#include "saving.h"
#include "event.h"
#include "item.h"
#include "twotone.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

struct tti_saving {
    int from, bell; /* only the thread uses these */
    char *path;
    pthread_mutex_t lock; /* for the rest */
    int state;            /* 1: it goes on */
    int system_error;
    int is_last_step;
    int is_unwanted;
};

/* How many threads there are. */
static pthread_mutex_t count_lock = PTHREAD_MUTEX_INITIALIZER;
static int running;

static int count_running(int change)
{
    int count;

    pthread_mutex_lock(&count_lock);
    running += change;
    count = running;
    pthread_mutex_unlock(&count_lock);
    return count;
}

static void clean_up(tti_saving *saving)
{
    pthread_mutex_destroy(&saving->lock);
    free(saving->path);
    free(saving);
}

/* ---- In the thread ---- */

static int is_unwanted(tti_saving *saving)
{
    int answer;

    pthread_mutex_lock(&saving->lock);
    answer = saving->is_unwanted;
    pthread_mutex_unlock(&saving->lock);
    return answer;
}

/* If somebody at the other end of a pipe has gone, there is a signal, too. All of them are held
 * back in this thread, and this one must not be there any more when it ends. */
static void forget_broken_pipe(void)
{
    sigset_t pipe_only, waiting;
    int taken;

    sigemptyset(&pipe_only);
    sigaddset(&pipe_only, SIGPIPE);
    if (sigpending(&waiting) == 0 && sigismember(&waiting, SIGPIPE) == 1)
        sigwait(&pipe_only, &taken);
}

/* 0, or errno. */
static int write_all(int fd, const char *bytes, size_t length)
{
    while (length > 0) {
        ssize_t count = write(fd, bytes, length);
        if (count < 0 && errno != EINTR) {
            int error = errno;
            if (error == EPIPE)
                forget_broken_pipe();
            return error;
        }
        if (count > 0) {
            bytes += count;
            length -= (size_t)count;
        }
    }
    return 0;
}

static int copy_all(tti_saving *saving, int to)
{
    char bytes[64 * 1024];
    off_t at = 0;

    while (!is_unwanted(saving)) {
        ssize_t count = pread(saving->from, bytes, sizeof bytes, at);
        int error;
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0)
            return count < 0 ? errno : 0;
        error = write_all(to, bytes, (size_t)count);
        if (error != 0)
            return error;
        at += count;
    }
    return ECANCELED;
}

/* Only when the disk has said that it has everything, the old file may go. Some things that
 * can be written to know nothing of that. */
static int finish(int fd)
{
    int error = fsync(fd) != 0 && errno != EINVAL && errno != ENOTSUP ? errno : 0;

    if (close(fd) != 0 && error == 0)
        error = errno;
    return error;
}

/* A new file in the same folder. Its name is short, because that of the other can already be as
 * long as a name may be. Nobody may read it who could not read the old one. */
static int open_beside(const char *path, mode_t mode, char *name, size_t size)
{
    enum { TRIES = 100 };
    const char *slash = strrchr(path, '/');
    int folder = slash == NULL ? 0 : (int)(slash - path) + 1;

    for (int i = 0; i < TRIES; i++) {
        int fd;
        snprintf(name, size, "%.*sprint.part%d", folder, path, i);
        fd = open(name, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, mode);
        if (fd >= 0 || errno != EEXIST)
            return fd;
    }
    return -1;
}

static int may_replace(tti_saving *saving)
{
    pthread_mutex_lock(&saving->lock);
    saving->is_last_step = !saving->is_unwanted;
    pthread_mutex_unlock(&saving->lock);
    return saving->is_last_step;
}

static int save_beside(tti_saving *saving, const char *path, const struct stat *old)
{
    size_t size = strlen(path) + 30;
    char *name = malloc(size);
    int error;
    int fd;

    if (name == NULL)
        return ENOMEM;
    fd = open_beside(path, old != NULL ? old->st_mode & 0777 : 0666, name, size);
    if (fd < 0) {
        error = errno;
        free(name);
        return error;
    }
    if (old != NULL) /* the rest of the old mode. If that fails, it is no fault */
        fchmod(fd, old->st_mode & 0777);
    error = copy_all(saving, fd);
    if (error == 0)
        error = finish(fd);
    else
        close(fd);
    if (error == 0 && !may_replace(saving))
        error = ECANCELED;
    if (error == 0 && rename(name, path) != 0)
        error = errno;
    if (error != 0)
        unlink(name);
    free(name);
    return error;
}

/* 0, or errno. */
static int save(tti_saving *saving)
{
    struct stat old;
    int is_there = stat(saving->path, &old) == 0;
    char *real;
    int error;
    int fd;

    if (is_there && S_ISDIR(old.st_mode))
        return EISDIR;
    if (is_there && !S_ISREG(old.st_mode)) { /* a device, or a pipe to another program */
        fd = open(saving->path, O_WRONLY | O_CLOEXEC);
        if (fd < 0)
            return errno;
        error = copy_all(saving, fd);
        if (error == 0)
            return finish(fd);
        close(fd);
        return error;
    }
    if (!is_there && lstat(saving->path, &old) == 0) /* a link that leads nowhere */
        return ENOENT;
    /* If it is a link, the file that it leads to is the one to replace. */
    real = is_there ? realpath(saving->path, NULL) : NULL;
    error = save_beside(saving, real != NULL ? real : saving->path, is_there ? &old : NULL);
    free(real);
    return error;
}

static void *work(void *given)
{
    tti_saving *saving = given;
    int bell = saving->bell;
    int error = save(saving);
    int is_forgotten;

    close(saving->from);
    pthread_mutex_lock(&saving->lock);
    saving->state = error == 0 ? 0 : error == ENOMEM ? TT_ERROR_MEMORY : TT_ERROR_SYSTEM;
    saving->system_error = error;
    is_forgotten = saving->is_unwanted;
    pthread_mutex_unlock(&saving->lock);
    if (is_forgotten)
        clean_up(saving);
    count_running(-1);
    tti_ring(bell);
    close(bell);
    return NULL;
}

/* ---- Outside of it ---- */

tti_saving *tti_saving_start(int fd, const char *path)
{
    tti_saving *saving = calloc(1, sizeof *saving);

    if (saving == NULL)
        return NULL;
    if (pthread_mutex_init(&saving->lock, NULL) != 0) {
        free(saving);
        return NULL;
    }
    saving->state = 1;
    saving->path = tti_text_copy(path);
    saving->from = fcntl(fd, F_DUPFD_CLOEXEC, 0);
    saving->bell = tti_bell();
    count_running(1);
    if (saving->path != NULL && saving->from >= 0 && saving->bell >= 0 &&
        tti_thread(work, saving) == 0)
        return saving;
    count_running(-1);
    if (saving->from >= 0)
        close(saving->from);
    if (saving->bell >= 0)
        close(saving->bell);
    clean_up(saving);
    return NULL;
}

int tti_saving_state(tti_saving *saving, int *system_error)
{
    int state;

    pthread_mutex_lock(&saving->lock);
    state = saving->state;
    *system_error = saving->system_error;
    pthread_mutex_unlock(&saving->lock);
    return state;
}

int tti_saving_cancel(tti_saving *saving)
{
    int is_too_late;

    pthread_mutex_lock(&saving->lock);
    is_too_late = saving->is_last_step || saving->state != 1;
    if (!is_too_late)
        saving->is_unwanted = 1;
    pthread_mutex_unlock(&saving->lock);
    return !is_too_late;
}

void tti_saving_stop(tti_saving *saving)
{
    int is_over;

    pthread_mutex_lock(&saving->lock);
    is_over = saving->state != 1;
    saving->is_unwanted = 1;
    pthread_mutex_unlock(&saving->lock);
    if (is_over) /* otherwise the thread does it */
        clean_up(saving);
}

void tti_saving_wait(void)
{
    enum { TRIES = 100 };

    for (int i = 0; i < TRIES && count_running(0) > 0; i++)
        nanosleep(&(struct timespec){0, 10 * 1000000L}, NULL);
}
