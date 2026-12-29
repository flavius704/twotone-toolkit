/* Files larger than 2 GB on 32-bit systems. */
#define _FILE_OFFSET_BITS 64

#include "folder.h"
#include "twotone.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

enum { LIST, LOOK, WATCH_MOUNTS };
enum { BUFFER = 16384 };

typedef struct {
    int what;
    int out;    /* our end */
    int mounts; /* the open list of mounts, or -1 */
    int used;
    char buffer[BUFFER];
    char path[]; /* as long as it has to be */
} job;

/* ---- In the thread ---- */

/* 0 if nobody wants it any more. */
static int send_all(job *job)
{
    int sent = 0;

    while (sent < job->used) {
        ssize_t count = send(job->out, job->buffer + sent, (size_t)(job->used - sent),
                             MSG_NOSIGNAL);
        if (count < 0 && errno != EINTR)
            return 0;
        sent += count > 0 ? (int)count : 0;
    }
    job->used = 0;
    return 1;
}

static int add(job *job, const tti_found *found, const char *name)
{
    size_t needed = sizeof *found + (size_t)found->length;

    if (needed > BUFFER)
        return 1; /* no system allows such a name */
    if ((size_t)job->used + needed > BUFFER && !send_all(job))
        return 0;
    memcpy(job->buffer + job->used, found, sizeof *found);
    memcpy(job->buffer + job->used + sizeof *found, name, (size_t)found->length);
    job->used += (int)needed;
    return 1;
}

static void send_error(job *job, int error)
{
    tti_found found = {TTI_IS_UNREADABLE, error, 0, 0, -1, 0};

    add(job, &found, "");
}

/* A link counts as what it leads to. If that is gone, it is still a file. */
static tti_found describe(int folder, const char *name)
{
    tti_found found = {TTI_IS_FILE, 0, 0, 0, -1, 0};
    struct stat about;

    if (fstatat(folder, name, &about, 0) != 0) {
        found.error = errno;
        found.kind = errno == ENOENT || errno == ENOTDIR ? TTI_IS_NOTHING : TTI_IS_UNREADABLE;
        return found;
    }
    if (S_ISDIR(about.st_mode))
        found.kind = TTI_IS_FOLDER;
    else if (S_ISREG(about.st_mode))
        found.size = (int64_t)about.st_size;
    found.changed = (int64_t)about.st_mtime;
    return found;
}

static void list(job *job)
{
    DIR *folder = opendir(job->path);
    const struct dirent *entry;

    if (folder == NULL) {
        send_error(job, errno);
        return;
    }
    while (errno = 0, (entry = readdir(folder)) != NULL) {
        tti_found found;
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;
        found = describe(dirfd(folder), entry->d_name);
        if (found.kind != TTI_IS_FOLDER)
            found.kind = TTI_IS_FILE;
        found.length = (int32_t)strlen(entry->d_name);
        if (!add(job, &found, entry->d_name))
            break;
    }
    if (entry == NULL && errno != 0)
        send_error(job, errno);
    closedir(folder);
}

/* The system calls it an error when the list has changed since it was read. The other end
 * is closed when the chooser is. So this sleeps until one of both happens. */
static void watch_mounts(job *job)
{
    for (;;) {
        struct pollfd waiting[2] = {{job->mounts, POLLPRI, 0}, {job->out, 0, 0}};
        if (poll(waiting, 2, -1) < 0 && errno != EINTR)
            return;
        if (waiting[1].revents != 0 || (waiting[0].revents & POLLNVAL))
            return;
        if (waiting[0].revents == 0)
            continue;
        job->buffer[0] = 1;
        job->used = 1;
        if (!send_all(job))
            return;
    }
}

static void *work(void *given)
{
    job *job = given;

    if (job->what == LIST) {
        list(job);
    } else if (job->what == LOOK) {
        tti_found found = describe(AT_FDCWD, job->path);
        add(job, &found, "");
    } else {
        watch_mounts(job);
    }
    send_all(job);
    close(job->out);
    if (job->mounts >= 0)
        close(job->mounts);
    free(job);
    return NULL;
}

/* ---- Outside of it ---- */

/* The signals of the program are not for this thread. */
static int start_thread(job *job)
{
    pthread_attr_t attributes;
    pthread_t thread;
    sigset_t all;
    sigset_t before;
    int error;

    if (pthread_attr_init(&attributes) != 0)
        return TT_ERROR_MEMORY;
    pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
    sigfillset(&all);
    pthread_sigmask(SIG_SETMASK, &all, &before);
    error = pthread_create(&thread, &attributes, work, job);
    pthread_sigmask(SIG_SETMASK, &before, NULL);
    pthread_attr_destroy(&attributes);
    return error == 0 ? 0 : TT_ERROR_SYSTEM;
}

static int start(int what, const char *path, int mounts)
{
    job *job = malloc(sizeof *job + strlen(path) + 1);
    int ends[2];

    if (job == NULL)
        return TT_ERROR_MEMORY;
    /* Not a pipe: writing to one that nobody reads any more would end the program. */
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, ends) != 0) {
        free(job);
        return TT_ERROR_SYSTEM;
    }
    fcntl(ends[0], F_SETFD, FD_CLOEXEC);
    fcntl(ends[1], F_SETFD, FD_CLOEXEC);
    fcntl(ends[0], F_SETFL, O_NONBLOCK);
    job->what = what;
    job->out = ends[1];
    job->mounts = mounts;
    job->used = 0;
    strcpy(job->path, path);
    if (start_thread(job) != 0) {
        close(ends[0]);
        close(ends[1]);
        free(job);
        return TT_ERROR_SYSTEM;
    }
    return ends[0];
}

int tti_folder_list(const char *path) { return start(LIST, path, -1); }
int tti_folder_look(const char *path) { return start(LOOK, path, -1); }

int tti_folder_watch_mounts(void)
{
    int mounts = open("/proc/self/mounts", O_RDONLY | O_CLOEXEC);
    int result;

    if (mounts < 0)
        return TT_ERROR_NOT_SUPPORTED;
    result = start(WATCH_MOUNTS, "", mounts);
    if (result < 0)
        close(mounts);
    return result;
}
