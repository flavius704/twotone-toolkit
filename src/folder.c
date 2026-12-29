/* Files larger than 2 GB on 32-bit systems. */
#define _FILE_OFFSET_BITS 64

#define _XOPEN_SOURCE 700 /* for realpath() */
#include "event.h"
#include "folder.h"
#include "places.h"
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

enum { LIST, LOOK, MAKE, PLACES, WATCH_MOUNTS };
enum { BUFFER = 16384 };

typedef struct {
    int what;
    int out;    /* our end */
    int bell;   /* the program may wait for that, and not for the other end */
    int mounts; /* the open list of mounts, or -1 */
    int used;
    char buffer[BUFFER];
    char text[]; /* a path, or what tti_places() needs; as long as it has to be */
} job;

/* ---- In the thread ---- */

/* 0 if nobody wants it any more. The system may hold less than we have: 8 KB on some BSDs.
 * So the program is told after each piece, and only then we wait for it. */
static int send_bytes(const job *job, const char *bytes, size_t length)
{
    size_t sent = 0;

    while (sent < length) {
        ssize_t count = send(job->out, bytes + sent, length - sent, MSG_NOSIGNAL);
        if (count > 0) {
            sent += (size_t)count;
            tti_ring(job->bell);
        } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
            poll(&(struct pollfd){job->out, POLLOUT, 0}, 1, -1);
        } else if (errno != EINTR) {
            return 0;
        }
    }
    return 1;
}

static int send_all(job *job)
{
    int used = job->used;

    job->used = 0;
    return send_bytes(job, job->buffer, (size_t)used);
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
    tti_found found = {TTI_IS_UNREADABLE, error, 0, 0, -1, TTI_NO_DATE};

    add(job, &found, "");
}

/* A link counts as what it leads to. If that is gone, it is still a file. */
static tti_found describe(int folder, const char *name)
{
    tti_found found = {TTI_IS_FILE, 0, 0, 0, -1, TTI_NO_DATE};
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

/* The same for an entry of a folder that is only shown. It can be a disk in a network, or a
 * link to one, and asking that could take for ever. So then it is not asked. */
static tti_found describe_entry(int folder, const char *path, const char *name,
                                const char *distant)
{
    tti_found found = {TTI_IS_ELSEWHERE, 0, 0, 0, -1, TTI_NO_DATE};
    char *whole;
    struct stat about;

    if (tti_next_path(distant, NULL) == NULL)
        return describe(folder, name);
    whole = malloc(strlen(path) + strlen(name) + 2);
    if (whole == NULL)
        return found;
    tti_append(tti_append(tti_append(whole, path), strcmp(path, "/") == 0 ? "" : "/"), name);
    if (tti_has_path(distant, whole))
        found.kind = TTI_IS_FOLDER; /* hardly ever, something is mounted on a file */
    else if (fstatat(folder, name, &about, AT_SYMLINK_NOFOLLOW) != 0 ||
             !S_ISLNK(about.st_mode) || tti_is_near(whole, path, distant))
        found = describe(folder, name);
    free(whole);
    return found;
}

/* If there is nothing at this path: could there be? Only in a folder that exists. */
static tti_found look(char *path)
{
    tti_found found = describe(AT_FDCWD, path);
    char *slash = strrchr(path, '/');

    if (found.kind != TTI_IS_NOTHING || slash == NULL)
        return found;
    slash[slash == path] = '\0';
    if (describe(AT_FDCWD, path).kind != TTI_IS_FOLDER)
        found.kind = TTI_IS_NOWHERE;
    return found;
}

static tti_found make(const char *path)
{
    /* What others may do there is up to the umask of the user, as always. */
    if (mkdir(path, 0777) == 0)
        return (tti_found){TTI_IS_FOLDER, 0, 0, 0, -1, TTI_NO_DATE};
    return (tti_found){TTI_IS_UNREADABLE, errno, 0, 0, -1, TTI_NO_DATE};
}

static void list(job *job)
{
    const char *path = job->text;
    DIR *folder = opendir(path);
    const struct dirent *entry;
    char *real;
    char *distant;

    if (folder == NULL) {
        send_error(job, errno);
        return;
    }
    real = realpath(path, NULL);
    distant = tti_distant_in(path + strlen(path) + 1);
    while (errno = 0, (entry = readdir(folder)) != NULL) {
        tti_found found;
        if (strcmp(entry->d_name, ".") == 0 || strcmp(entry->d_name, "..") == 0)
            continue;
        found = describe_entry(dirfd(folder), real == NULL ? path : real, entry->d_name, distant);
        if (found.kind != TTI_IS_FOLDER && found.kind != TTI_IS_ELSEWHERE)
            found.kind = TTI_IS_FILE;
        found.length = (int32_t)strlen(entry->d_name);
        if (!add(job, &found, entry->d_name))
            break;
    }
    if (entry == NULL && errno != 0)
        send_error(job, errno);
    closedir(folder);
    free(real);
    free(distant);
}

static void send_places(const job *job)
{
    const char *home = job->text;
    const char *file = home + strlen(home) + 1;
    char *places = tti_places(home, file, file + strlen(file) + 1);
    size_t length = 0;

    for (const char *at = NULL; (at = tti_next_path(places, at)) != NULL;)
        length += strlen(at) + 1;
    if (places != NULL)
        send_bytes(job, places, length + 1);
    free(places);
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
    } else if (job->what == LOOK || job->what == MAKE) {
        tti_found found = job->what == LOOK ? look(job->text) : make(job->text);
        add(job, &found, "");
    } else if (job->what == PLACES) {
        send_places(job);
    } else {
        watch_mounts(job);
    }
    send_all(job);
    /* Closing alone would not end it if the program has called fork(): then another
     * process has this end as well. */
    shutdown(job->out, SHUT_RDWR);
    tti_ring(job->bell);
    close(job->bell);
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

static int start(int what, const char *text, size_t length, int mounts)
{
    job *job = malloc(sizeof *job + length);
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
    fcntl(ends[1], F_SETFL, O_NONBLOCK);
    job->what = what;
    job->out = ends[1];
    job->bell = tti_bell();
    job->mounts = mounts;
    job->used = 0;
    memcpy(job->text, text, length);
    if (job->bell < 0 || start_thread(job) != 0) {
        tti_folder_stop(ends[0]);
        close(ends[1]);
        if (job->bell >= 0)
            close(job->bell);
        free(job);
        return TT_ERROR_SYSTEM;
    }
    return ends[0];
}

/* With these texts, one after the other. */
static int start_with(int what, const char *const *texts, int count)
{
    size_t length = 0;
    char *all;
    int result;

    for (int i = 0; i < count; i++)
        length += strlen(texts[i]) + 1;
    all = malloc(length);
    if (all == NULL)
        return TT_ERROR_MEMORY;
    length = 0;
    for (int i = 0; i < count; i++) {
        tti_append(all + length, texts[i]);
        length += strlen(texts[i]) + 1;
    }
    result = start(what, all, length, -1);
    free(all);
    return result;
}

int tti_folder_list(const char *path)
{
    /* Not in the thread: on BSD, there is only one such list for the whole program. */
    char *mounts = tti_mounts_text();
    int result = start_with(LIST, (const char *const[]){path, mounts == NULL ? "" : mounts}, 2);

    free(mounts);
    return result;
}

int tti_folder_look(const char *path) { return start_with(LOOK, &path, 1); }

int tti_folder_make(const char *path) { return start_with(MAKE, &path, 1); }

int tti_folder_places(const char *home, const char *file, const char *mounts)
{
    return start_with(PLACES, (const char *const[]){home, file, mounts}, 3);
}

int tti_folder_watch_mounts(void)
{
    int mounts = open("/proc/self/mounts", O_RDONLY | O_CLOEXEC);
    int result;

    if (mounts < 0)
        return TT_ERROR_NOT_SUPPORTED;
    result = start(WATCH_MOUNTS, "", 1, mounts);
    if (result < 0)
        close(mounts);
    return result;
}

void tti_folder_stop(int descriptor)
{
    shutdown(descriptor, SHUT_RDWR); /* for the thread, see work() */
    close(descriptor);
}
