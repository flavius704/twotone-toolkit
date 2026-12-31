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
    tti_saving *next; /* list_lock is for this one */
    char *path;
    pthread_mutex_t lock; /* for the rest */
    int state;            /* 1: it goes on */
    int system_error;
    int is_last_step;
    int is_unwanted;
    /* The new file, until it is complete, or NULL. Whoever takes the name out removes the file
     * or gives it its place. Nobody else may: the next one can have the same name. */
    char *unfinished;
};

/* All that go on. When this lock and that of one of them are needed, this one comes first. */
static pthread_mutex_t list_lock = PTHREAD_MUTEX_INITIALIZER;
static tti_saving *first;
static int running;  /* threads that save */
static int removing; /* and those that remove files at the end */

static int count_threads(int *kind, int change)
{
    int count;

    pthread_mutex_lock(&list_lock);
    *kind += change;
    count = *kind;
    pthread_mutex_unlock(&list_lock);
    return count;
}

static void put_in_list(tti_saving *saving)
{
    pthread_mutex_lock(&list_lock);
    saving->next = first;
    first = saving;
    pthread_mutex_unlock(&list_lock);
}

static void take_out_of_list(tti_saving *saving)
{
    tti_saving **at = &first;

    pthread_mutex_lock(&list_lock);
    while (*at != saving)
        at = &(*at)->next;
    *at = saving->next;
    pthread_mutex_unlock(&list_lock);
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
 * long as a name may be. */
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

/* Nobody may read it who could not read the old one. So it belongs to the same group, or else
 * the group gets nothing, and all others only what the old group had, because they may be it. */
static void protect_as(int fd, const struct stat *old)
{
    mode_t mode = old->st_mode & 0777;

    if (fchown(fd, (uid_t)-1, old->st_gid) != 0)
        mode &= 0700 | (mode >> 3 & 07);
    fchmod(fd, mode); /* if that fails, only the user can read it */
}

static void set_unfinished(tti_saving *saving, char *name)
{
    pthread_mutex_lock(&saving->lock);
    saving->unfinished = name;
    pthread_mutex_unlock(&saving->lock);
}

static char *take_unfinished(tti_saving *saving)
{
    char *name;

    pthread_mutex_lock(&saving->lock);
    name = saving->unfinished;
    saving->unfinished = NULL;
    pthread_mutex_unlock(&saving->lock);
    return name;
}

static int save_beside(tti_saving *saving, const char *path, const struct stat *old)
{
    size_t size = strlen(path) + 30;
    char *name = malloc(size);
    int error;
    int fd;

    if (name == NULL)
        return ENOMEM;
    fd = open_beside(path, old != NULL ? old->st_mode & 0700 : 0666, name, size);
    if (fd < 0) {
        error = errno;
        free(name);
        return error;
    }
    /* From here on it can be removed, however long the disk takes for the rest. */
    set_unfinished(saving, name);
    if (old != NULL)
        protect_as(fd, old);
    error = copy_all(saving, fd);
    if (error == 0)
        error = finish(fd);
    else
        close(fd);
    if (error == 0 && !may_replace(saving))
        error = ECANCELED;
    name = take_unfinished(saving);
    if (name == NULL) /* cancelled, and at the end of the program it was removed already */
        return ECANCELED;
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
    if (is_there && real == NULL)
        return errno;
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
    take_out_of_list(saving);
    pthread_mutex_lock(&saving->lock);
    saving->state = error == 0 ? 0 : error == ENOMEM ? TT_ERROR_MEMORY : TT_ERROR_SYSTEM;
    saving->system_error = error;
    is_forgotten = saving->is_unwanted;
    pthread_mutex_unlock(&saving->lock);
    if (is_forgotten)
        clean_up(saving);
    count_threads(&running, -1);
    tti_ring(bell);
    close(bell);
    return NULL;
}

/* ---- Outside of it ---- */

int tti_saving_start(tti_saving **made, int fd, const char *path, int *system_error)
{
    tti_saving *saving = calloc(1, sizeof *saving);
    int error;

    *system_error = 0;
    if (saving == NULL)
        return TT_ERROR_MEMORY;
    if (pthread_mutex_init(&saving->lock, NULL) != 0) {
        free(saving);
        return TT_ERROR_MEMORY;
    }
    saving->state = 1;
    saving->path = tti_text_copy(path);
    saving->from = fcntl(fd, F_DUPFD_CLOEXEC, 0);
    saving->bell = saving->from < 0 ? -1 : tti_bell();
    error = saving->bell < 0 ? TT_ERROR_SYSTEM : saving->path == NULL ? TT_ERROR_MEMORY : 0;
    count_threads(&running, 1);
    put_in_list(saving);
    if (error == 0)
        error = tti_thread(work, saving);
    if (error == 0) {
        *made = saving;
        return 0;
    }
    if (error == TT_ERROR_SYSTEM)
        *system_error = errno; /* such as too many open files, or threads */
    take_out_of_list(saving);
    count_threads(&running, -1);
    if (saving->from >= 0)
        close(saving->from);
    if (saving->bell >= 0)
        close(saving->bell);
    clean_up(saving);
    return error;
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

/* The unfinished file of one that was cancelled, or NULL. */
static char *next_to_remove(void)
{
    char *name = NULL;

    pthread_mutex_lock(&list_lock);
    for (tti_saving *each = first; each != NULL && name == NULL; each = each->next) {
        pthread_mutex_lock(&each->lock);
        if (each->is_unwanted && !each->is_last_step) {
            name = each->unfinished;
            each->unfinished = NULL;
        }
        pthread_mutex_unlock(&each->lock);
    }
    pthread_mutex_unlock(&list_lock);
    return name;
}

static void *remove_unfinished(void *unused)
{
    char *name;

    (void)unused;
    while ((name = next_to_remove()) != NULL) {
        unlink(name);
        free(name);
    }
    count_threads(&removing, -1);
    return NULL;
}

/* A second at most. 1 when none is left. */
static int wait_for_threads(int *kind)
{
    enum { TRIES = 100 };

    for (int i = 0; i < TRIES && count_threads(kind, 0) > 0; i++)
        nanosleep(&(struct timespec){0, 10 * 1000000L}, NULL);
    return count_threads(kind, 0) == 0;
}

void tti_saving_wait(void)
{
    if (wait_for_threads(&running))
        return;
    /* They wait for a slow disk, and the program will not. Removing can take long there, too, or
     * for ever if a network is gone. So that is done in a thread. */
    count_threads(&removing, 1);
    if (tti_thread(remove_unfinished, NULL) != 0)
        count_threads(&removing, -1);
    wait_for_threads(&removing);
}
