/* How two starts of a program talk, over a socket in a folder that only this user can open:
 *
 *   the second start                        the first copy
 *   version, wait, length, texts     ->
 *                                    <-     OPENED
 *                                    <-     DONE, if the second start wants to wait
 *
 * OPENED is sent when tt_wait() gives the event to the program, not before: until then the first
 * copy can still end, and nobody would open the files. The second start gives up after a second
 * and closes its end. Then OPENED cannot be sent, and the program does not get the event: the
 * files are open in the second one. */
#include "one_copy.h"
#include "event.h"
#include "twotone.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

enum {
    VERSION = 1,
    OPENED = 'O',
    DONE = 'D',
    HEAD = 6,             /* version, wait, and the length in 4 bytes */
    LENGTH_MOST = 1 << 20,
    HANDED_MOST = 32,
    NAME_MOST = 64,
    TOKEN_MOST = 255,
    SENDER_PATIENCE = 1000, /* milliseconds */
    READER_PATIENCE = 500   /* the first copy stands still that long at worst */
};

/* What another start has brought. */
typedef struct {
    int handle; /* 0: this place is free */
    int fd;     /* where the other start waits, or -1 */
    int waits;  /* for DONE, not only for OPENED */
    char *texts; /* the token, then the files, each with a 0 at its end */
    int count;  /* of files */
    int near;   /* The number of a file, and where it is: they are read one after the other, */
    const char *near_text; /* and looking from the first one each time would take too long. */
} handed;

static handed all_handed[HANDED_MOST];
static int last_handle;
static int door = -1;
static int spare = -1; /* to open the door once more when there are no descriptors left */
static int lock = -1; /* as long as we hold it, we are the first copy */
static char *door_path;
static char *token; /* of the last start */

/* ---- The folder and the names in it ---- */

static char *joined(const char *first, const char *middle, const char *last)
{
    size_t size = strlen(first) + strlen(middle) + strlen(last) + 1;
    char *text = malloc(size);

    if (text != NULL)
        snprintf(text, size, "%s%s%s", first, middle, last);
    return text;
}

/* Only this user may be able to open it, or others could give us files, or take ours. The name
 * has no '/' at its end, or a link of somebody else would be followed. */
static int is_private(const char *folder)
{
    struct stat found;

    if (mkdir(folder, 0700) != 0 && errno != EEXIST)
        return 0;
    return lstat(folder, &found) == 0 && S_ISDIR(found.st_mode) && found.st_uid == geteuid() &&
           (found.st_mode & 077) == 0;
}

/* Of this name, or NULL. */
static char *private_folder_at(const char *first, const char *second)
{
    char *folder = joined(first, second, "");

    if (folder != NULL && !is_private(folder)) {
        free(folder);
        folder = NULL;
    }
    return folder;
}

static char *private_folder(void)
{
    const char *runtime = getenv("XDG_RUNTIME_DIR");
    char *folder = NULL;
    char user[32];

    if (runtime != NULL && runtime[0] == '/')
        folder = private_folder_at(runtime, "/twotone");
    snprintf(user, sizeof user, "%lu", (unsigned long)geteuid());
    return folder != NULL ? folder : private_folder_at("/tmp/twotone-", user);
}

/* One name for each program and each display. The name of a display can be a path, and too
 * long for a socket, so a number stands for it. */
static char *path_of(const char *program)
{
    const char *display = tti_server->display_name();
    char *folder = private_folder();
    char ending[NAME_MOST + 16];
    uint32_t number = 2166136261u;
    char *path;

    if (folder == NULL)
        return NULL;
    for (; *display != 0; display++)
        number = (number ^ (unsigned char)*display) * 16777619u;
    snprintf(ending, sizeof ending, "%s-%08lx", program, (unsigned long)number);
    path = joined(folder, "/", ending);
    free(folder);
    return path;
}

static int fill_address(struct sockaddr_un *address, const char *path)
{
    memset(address, 0, sizeof *address);
    address->sun_family = AF_UNIX;
    if (strlen(path) >= sizeof address->sun_path)
        return 0;
    memcpy(address->sun_path, path, strlen(path)); /* zeros follow */
    return 1;
}

static int new_socket(void)
{
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);

    if (fd >= 0 && (fcntl(fd, F_SETFL, O_NONBLOCK) == -1 || fcntl(fd, F_SETFD, FD_CLOEXEC) == -1)) {
        close(fd);
        return -1;
    }
    return fd;
}

/* ---- Both sides ---- */

static int time_until(int64_t end)
{
    int64_t left = end - tti_clock_ms();

    return left < 0 ? 0 : (int)left;
}

/* All of it, or 0. */
static int read_all(int fd, void *to, size_t size, int64_t end)
{
    char *place = to;

    while (size > 0) {
        ssize_t count = read(fd, place, size);
        if (count > 0) {
            place += count;
            size -= (size_t)count;
        } else if (count == 0 || (errno != EAGAIN && errno != EINTR)) {
            return 0;
        } else if (!tti_can_read_soon(fd, time_until(end))) {
            return 0;
        }
    }
    return 1;
}

static int write_all(int fd, const void *from, size_t size, int64_t end)
{
    const char *place = from;

    while (size > 0) {
        ssize_t count = send(fd, place, size, MSG_NOSIGNAL);
        if (count > 0) {
            place += count;
            size -= (size_t)count;
        } else if (errno == EAGAIN) {
            struct pollfd waiting = {fd, POLLOUT, 0};
            if (poll(&waiting, 1, time_until(end)) == 0)
                return 0;
        } else if (errno != EINTR) {
            return 0;
        }
    }
    return 1;
}

static int is_byte(int fd, char expected, int64_t end)
{
    char found;

    return read_all(fd, &found, 1, end) && found == expected;
}

/* ---- The first copy ---- */

int tti_one_copy_door(void) { return door; }

static void forget(handed *one)
{
    if (one->fd >= 0)
        close(one->fd);
    free(one->texts);
    *one = (handed){.fd = -1};
}

static handed *find_handed(int handle)
{
    for (int i = 0; handle > 0 && i < HANDED_MOST; i++)
        if (all_handed[i].handle == handle)
            return &all_handed[i];
    return NULL;
}

/* A free place. A program that never says that it is done does not stop this: where nobody
 * waits any more, the files are forgotten, the oldest first. */
static handed *place_for_one(void)
{
    handed *oldest = NULL;

    for (int i = 0; i < HANDED_MOST; i++) {
        handed *one = &all_handed[i];
        if (one->handle == 0)
            return one;
        if (one->fd < 0 && (oldest == NULL || one->handle < oldest->handle))
            oldest = one;
    }
    if (oldest != NULL)
        forget(oldest);
    return oldest;
}

/* Reads what the start at the other end has sent all at once, so this does not take long. */
static int receive(int fd, handed *one)
{
    int64_t end = tti_clock_ms() + READER_PATIENCE;
    unsigned char head[HEAD];
    size_t length;

    if (tti_same_user(fd) == 0 || !read_all(fd, head, HEAD, end) || head[0] != VERSION)
        return 0;
    one->waits = head[1];
    length = head[2] | (size_t)head[3] << 8 | (size_t)head[4] << 16 | (size_t)head[5] << 24;
    if (length == 0 || length > LENGTH_MOST || (one->texts = malloc(length)) == NULL)
        return 0;
    if (!read_all(fd, one->texts, length, end) || one->texts[length - 1] != 0 ||
        strlen(one->texts) > TOKEN_MOST)
        return 0;
    one->near_text = one->texts;
    one->near = one->count = -1; /* the first one is the token */
    for (size_t i = 0; i < length; i++)
        one->count += one->texts[i] == 0;
    return 1;
}

/* If the program has no descriptor left, the one who knocks would stay at the door, and tt_wait()
 * would never sleep. So that one is let in with the spare one, and sent away. */
static int let_in(void)
{
    int fd;

    if (spare < 0) /* there was no room for it either */
        spare = fcntl(door, F_DUPFD_CLOEXEC, 0);
    fd = accept(door, NULL, NULL);
    if (fd < 0 && (errno == EMFILE || errno == ENFILE) && spare >= 0) {
        close(spare);
        fd = accept(door, NULL, NULL);
        if (fd >= 0)
            close(fd);
        spare = fcntl(door, F_DUPFD_CLOEXEC, 0);
        return -1;
    }
    if (fd >= 0 && (fcntl(fd, F_SETFL, O_NONBLOCK) == -1 || fcntl(fd, F_SETFD, FD_CLOEXEC) == -1)) {
        close(fd);
        return -1;
    }
    return fd;
}

void tti_one_copy_open_door(void)
{
    tt_event event = {0};
    handed new = {.fd = let_in()};
    handed *one = NULL;

    if (new.fd < 0)
        return;
    if (receive(new.fd, &new))
        one = place_for_one();
    if (one == NULL) {
        forget(&new);
        return;
    }
    *one = new;
    one->handle = last_handle = last_handle == INT32_MAX ? 1 : last_handle + 1;
    event.type = TT_EVENT_HANDED;
    event.item = one->handle;
    event.value = one->count;
    tti_event_add(&event);
}

int tti_one_copy_give(int handle)
{
    handed *one = find_handed(handle);

    if (one == NULL)
        return 0;
    if (!write_all(one->fd, &(char){OPENED}, 1, tti_clock_ms())) {
        forget(one); /* it has opened them itself */
        return 0;
    }
    if (!one->waits) {
        close(one->fd);
        one->fd = -1;
    }
    free(token);
    token = joined(one->texts, "", "");
    return 1;
}

const char *tti_one_copy_token(void) { return token; }

void tti_one_copy_token_used(void)
{
    free(token);
    token = NULL;
}

void tti_one_copy_stop(void)
{
    if (door >= 0) {
        unlink(door_path); /* before the lock is gone, or it could be that of the next one */
        tti_unwatch(door);
        close(door);
    }
    if (lock >= 0)
        close(lock);
    if (spare >= 0)
        close(spare);
    door = lock = spare = -1;
    free(door_path);
    door_path = NULL;
    tti_one_copy_token_used();
    for (int i = 0; i < HANDED_MOST; i++)
        if (all_handed[i].handle != 0)
            forget(&all_handed[i]);
}

/* 1 if we are the first copy now, 0 if somebody else is, -1 if there can be none here, for
 * instance because the folder cannot be written. The system takes the lock away when a program
 * ends, in whatever way. So a socket that is still there is of no use to anybody. */
static int become_first(const char *path)
{
    struct flock whole = {.l_type = F_WRLCK, .l_whence = SEEK_SET};
    struct sockaddr_un address;
    char *lock_path = joined(path, ".lock", "");
    int is_first = 0;
    int is_taken = 0;

    if (lock_path == NULL || !fill_address(&address, path)) {
        free(lock_path);
        return -1;
    }
    lock = open(lock_path, O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
    free(lock_path);
    if (lock >= 0 && fcntl(lock, F_SETLK, &whole) != 0) {
        is_taken = errno == EAGAIN || errno == EACCES;
    } else if (lock >= 0) {
        unlink(path);
        door = new_socket();
        is_first = door >= 0 &&
                   bind(door, (struct sockaddr *)&address, sizeof address) == 0 &&
                   listen(door, 16) == 0 && (door_path = joined(path, "", "")) != NULL &&
                   tti_watch(door) == 0;
    }
    if (!is_first) {
        if (door >= 0)
            close(door);
        if (lock >= 0)
            close(lock);
        door = lock = -1;
        free(door_path);
        door_path = NULL;
    }
    if (is_first)
        spare = fcntl(door, F_DUPFD_CLOEXEC, 0);
    return is_first ? 1 : is_taken ? 0 : -1;
}

/* ---- The second start ---- */

/* With the 0 at its end. Returns the place behind it. */
static char *add_text(char *place, const char *text)
{
    size_t size = strlen(text) + 1;

    memcpy(place, text, size);
    return place + size;
}

/* The head and all texts, or NULL. */
static unsigned char *message_of(const char *const *files, int count, int wait, size_t *size)
{
    char start[TOKEN_MOST + 1] = "";
    char *folder = NULL;
    size_t folder_length;
    size_t length;
    unsigned char *message;
    char *place;

    tti_server->start_token(start, sizeof start);
    for (size_t room = 256; folder == NULL && room <= LENGTH_MOST; room *= 2) {
        folder = malloc(room);
        if (folder != NULL && getcwd(folder, room) == NULL) {
            free(folder);
            folder = NULL;
            if (errno != ERANGE)
                break;
        }
    }
    folder_length = folder == NULL ? 0 : strlen(folder);
    length = strlen(start) + 1;
    for (int i = 0; i < count && length <= LENGTH_MOST; i++) {
        if (files[i][0] != '/' && folder == NULL)
            length = LENGTH_MOST + 1; /* nobody would find it */
        length += strlen(files[i]) + 1 + (files[i][0] == '/' ? 0 : folder_length + 1);
    }
    message = length <= LENGTH_MOST ? malloc(HEAD + length) : NULL;
    if (message == NULL) {
        free(folder);
        return NULL;
    }
    *size = HEAD + length;
    message[0] = VERSION;
    message[1] = wait != 0;
    for (int i = 0; i < 4; i++)
        message[2 + i] = (unsigned char)(length >> 8 * i);
    place = (char *)message + HEAD;
    place = add_text(place, start);
    for (int i = 0; i < count; i++) {
        if (files[i][0] != '/') {
            place = add_text(place, folder);
            place[-1] = '/'; /* and the file goes on there */
        }
        place = add_text(place, files[i]);
    }
    free(folder);
    return message;
}

/* 1 if the first copy has them. */
static int give(const char *path, const unsigned char *message, size_t size, int64_t end)
{
    struct sockaddr_un address;
    int fd = new_socket();
    int is_given = 0;

    if (fd >= 0 && fill_address(&address, path) &&
        connect(fd, (struct sockaddr *)&address, sizeof address) == 0)
        is_given = tti_same_user(fd) != 0 && write_all(fd, message, size, end) &&
                   is_byte(fd, OPENED, end);
    if (is_given && message[1]) {
        /* For as long as it takes. If the first copy ends, that is the end of it, too. */
        struct pollfd waiting = {fd, POLLIN, 0};
        while (poll(&waiting, 1, -1) < 0 && errno == EINTR)
            ;
    }
    if (fd >= 0)
        close(fd);
    return is_given;
}

static int is_program_name(const char *name)
{
    size_t length = name == NULL ? 0 : strlen(name);

    return length > 0 && length <= NAME_MOST && name[0] != '.' &&
           strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.") ==
               length;
}

int tt_hand_over(const char *program, const char *const *files, int count, int wait)
{
    int64_t end = tti_clock_ms() + SENDER_PATIENCE;
    unsigned char *message;
    size_t size = 0;
    char *path;
    int is_given = 0;

    if (tti_server == NULL)
        return TT_ERROR_NOT_STARTED;
    if (door >= 0 || !is_program_name(program) || count < 0 || (files == NULL && count > 0))
        return TT_ERROR_VALUE;
    for (int i = 0; i < count; i++)
        if (files[i] == NULL || files[i][0] == 0)
            return TT_ERROR_VALUE;
    path = path_of(program);
    message = path == NULL ? NULL : message_of(files, count, wait, &size);
    /* Whatever goes wrong from here on: the program opens a window of its own. */
    while (path != NULL && !is_given && become_first(path) == 0) {
        if (message == NULL || time_until(end) == 0)
            break;
        is_given = give(path, message, size, end);
        if (!is_given)
            poll(NULL, 0, 10); /* the other one is just starting, or just ending */
    }
    free(message);
    free(path);
    return is_given;
}

/* ---- What the program asks ---- */

int tt_handed(int handle, int number, char *buffer, int size)
{
    handed *one = find_handed(handle);
    int length;

    if (tti_server == NULL)
        return TT_ERROR_NOT_STARTED;
    if (one == NULL)
        return TT_ERROR_HANDLE;
    if (number < 0 || number >= one->count || size < 0 || (buffer == NULL && size > 0))
        return TT_ERROR_VALUE;
    if (number < one->near) {
        one->near = -1;
        one->near_text = one->texts;
    }
    for (; one->near < number; one->near++)
        one->near_text += strlen(one->near_text) + 1;
    length = (int)strlen(one->near_text);
    /* Half a path is another file. */
    if (size > 0)
        snprintf(buffer, (size_t)size, "%s", length < size ? one->near_text : "");
    return length;
}

int tt_handed_done(int handle)
{
    handed *one = find_handed(handle);

    if (tti_server == NULL)
        return TT_ERROR_NOT_STARTED;
    if (one == NULL)
        return TT_ERROR_HANDLE;
    if (one->fd >= 0)
        send(one->fd, &(char){DONE}, 1, MSG_NOSIGNAL); /* if it is gone, nobody waits */
    forget(one);
    return 0;
}
