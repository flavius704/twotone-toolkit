#include "event.h"
#include "area.h"
#include "ask.h"
#include "one_copy.h"
#include "window.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

enum { WATCHED_MOST = 64, OURS_MOST = 64, SERVER = 0, WAKE = 1, FIRST_WATCHED = 2 };
enum { WOKEN, RUNG }; /* the bytes that wake us */

/* The oldest event is queue[0]. The queue is short: tt_wait() reads new events
 * only when it is empty. */
static tt_event *queue;
static int queue_length;
static int queue_room;
static int queue_failed;

/* Our clock when what is being handled now happened, as far as we know. */
static int happened_known;
static uint32_t happened;

/* Those of the program, and our own ones, which it never sees. */
static struct {
    int fd, is_ours, is_silent;
} watched[WATCHED_MOST + OURS_MOST];
static int watched_count;
static int ours_count;

/* What the program got with the last TT_EVENT_WANTED, or -1. */
static int handed_over = -1;

/* tt_wake() writes a byte to this pair of sockets. That is allowed in a signal handler
 * and from other threads, and it makes poll() return. Unlike a pipe, it cannot end the
 * program when a thread of ours is still there after tt_quit(). */
static int wake_pipe[2] = {-1, -1};

static int open_wake_pipe(void)
{
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, wake_pipe) != 0) {
        wake_pipe[0] = wake_pipe[1] = -1;
        return TT_ERROR_SYSTEM;
    }
    for (int i = 0; i < 2; i++) {
        /* If the pipe is full, a wake-up is on its way already: never block. */
        if (fcntl(wake_pipe[i], F_SETFL, O_NONBLOCK) == -1 ||
            fcntl(wake_pipe[i], F_SETFD, FD_CLOEXEC) == -1)
            return TT_ERROR_SYSTEM;
    }
    return 0;
}

int tti_events_start(void)
{
    int error = open_wake_pipe();

    if (error != 0)
        tti_events_stop();
    return error;
}

static void close_handed_over(void)
{
    if (handed_over >= 0)
        close(handed_over);
    handed_over = -1;
}

void tti_events_stop(void)
{
    close_handed_over();
    for (int i = 0; i < queue_length; i++)
        if (queue[i].type == TT_EVENT_WANTED)
            close(queue[i].fd);
    for (int i = 0; i < 2; i++) {
        if (wake_pipe[i] >= 0)
            close(wake_pipe[i]);
        wake_pipe[i] = -1;
    }
    free(queue);
    queue = NULL;
    queue_length = queue_room = queue_failed = 0;
    watched_count = ours_count = 0;
}

int64_t tti_clock_ms(void)
{
    struct timespec now;

    clock_gettime(CLOCK_MONOTONIC, &now);
    return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

/* X and Wayland give a number of milliseconds, but do not say when they started to
 * count. All known servers on the same computer take the monotonic clock, which is
 * ours, too. If the number is not within the last ten minutes of our clock, it is
 * another one, and then the age is unknown. We cannot find out by comparing: after
 * the program was stuck, old events would look new. */
int tti_event_age(uint32_t now, uint32_t server_time)
{
    enum { TEN_MINUTES = 600000 };
    /* Without a sign, so it stays right when the clocks start again at 0. */
    uint32_t age = now - server_time;

    if (server_time == 0)
        return -1;
    if (age > UINT32_MAX - 5) /* the clocks are read one after the other */
        return 0;
    return age > TEN_MINUTES ? -1 : (int)age;
}

void tti_event_time(uint32_t server_time)
{
    uint32_t now = server_time == 0 ? 0 : (uint32_t)tti_clock_ms();
    int age = tti_event_age(now, server_time);

    happened_known = age >= 0;
    happened = now - (uint32_t)(age > 0 ? age : 0);
}

/* A slider that is dragged changes many times, and so does the size of a window. The
 * program reads the value anyway, so the last one is enough. */
static int is_repeated(const tt_event *event)
{
    const tt_event *last;

    if (queue_length == 0)
        return 0;
    last = &queue[queue_length - 1];
    if (last->type != event->type || last->item != event->item)
        return 0;
    switch (event->type) {
    case TT_EVENT_CHANGE:
    case TT_EVENT_SIZE:
    case TT_EVENT_CURSOR: return 1;
    case TT_EVENT_POINTER:
        return last->value == event->value &&
               (event->value == TT_POINTER_MOVE || event->value == TT_POINTER_DRAG);
    case TT_EVENT_WHEEL: return last->modifiers == event->modifiers;
    default: return 0;
    }
}

/* Far more than anybody turns, and it cannot overflow. */
static int added_up(int turned, int more)
{
    enum { MOST = 1000000 };
    int64_t sum = (int64_t)turned + more;

    return sum > MOST ? MOST : sum < -MOST ? -MOST : (int)sum;
}

void tti_event_add(const tt_event *event)
{
    int turned = 0;

    if (is_repeated(event)) {
        queue_length--;
        if (event->type == TT_EVENT_WHEEL)
            turned = queue[queue_length].value;
    }
    if (queue_length == queue_room) {
        int room = queue_room == 0 ? 16 : queue_room * 2;
        tt_event *larger = NULL;
        if (room <= 65536)
            larger = realloc(queue, (size_t)room * sizeof *larger);
        if (larger == NULL) {
            queue_failed = 1;
            return;
        }
        queue = larger;
        queue_room = room;
    }
    queue[queue_length] = *event;
    if (event->type == TT_EVENT_WHEEL)
        queue[queue_length].value = added_up(turned, event->value);
    /* Until tt_wait() returns it, this holds the time instead of the age. */
    queue[queue_length].age = happened_known ? (int32_t)(happened & INT32_MAX) : -1;
    queue_length++;
}

static int take_event(tt_event *event)
{
    if (queue_length == 0)
        return 0;
    *event = queue[0];
    if (event->age >= 0)
        event->age = (int32_t)(((uint32_t)tti_clock_ms() - (uint32_t)event->age) & INT32_MAX);
    queue_length--;
    memmove(queue, queue + 1, (size_t)queue_length * sizeof *queue);
    return 1;
}

void tti_events_forget(int window_handle)
{
    int kept = 0;

    for (int i = 0; i < queue_length; i++)
        if (queue[i].window != window_handle)
            queue[kept++] = queue[i];
    queue_length = kept;
}

void tti_event_forget(int type, int item_handle)
{
    int kept = 0;

    for (int i = 0; i < queue_length; i++)
        /* What another start has handed over has a number of its own, not that of an item. */
        if ((type != 0 && queue[i].type != type) || queue[i].item != item_handle ||
            queue[i].type == TT_EVENT_HANDED)
            queue[kept++] = queue[i];
    queue_length = kept;
}

/* The number may soon belong to another file. */
static void forget_descriptor(int fd)
{
    int kept = 0;

    for (int i = 0; i < queue_length; i++)
        if (queue[i].type != TT_EVENT_DESCRIPTOR || queue[i].fd != fd)
            queue[kept++] = queue[i];
    queue_length = kept;
}

static void add_simple(int type, int fd)
{
    tt_event event = {0};

    event.type = type;
    event.fd = fd;
    tti_event_add(&event);
}

int tti_event_wanted(int fd)
{
    enum { WAITING_MOST = 16 }; /* or a program that asks for ever would take all descriptors */
    int flags = fcntl(fd, F_GETFL);
    int before = queue_length;
    int waiting = 0;

    for (int i = 0; i < queue_length; i++)
        waiting += queue[i].type == TT_EVENT_WANTED;
    /* The other program may have made it one that never waits, and a helper expects the usual. */
    if (waiting < WAITING_MOST && flags != -1 && fcntl(fd, F_SETFL, flags & ~O_NONBLOCK) != -1 &&
        fcntl(fd, F_SETFD, FD_CLOEXEC) != -1)
        add_simple(TT_EVENT_WANTED, fd);
    if (queue_length > before)
        return 0;
    close(fd);
    return TT_ERROR_SYSTEM;
}

static void empty_wake_pipe(void)
{
    char bytes[64];
    ssize_t count;
    int woken = 0;

    while ((count = read(wake_pipe[0], bytes, sizeof bytes)) > 0)
        woken |= memchr(bytes, WOKEN, (size_t)count) != NULL;
    if (woken)
        add_simple(TT_EVENT_WAKE, 0);
}

/* Milliseconds left of timeout_ms, never less than 0. */
static int time_left(const struct timespec *start, int timeout_ms)
{
    struct timespec now;
    int64_t passed;

    clock_gettime(CLOCK_MONOTONIC, &now);
    if (now.tv_sec - start->tv_sec > timeout_ms / 1000 + 1)
        return 0;
    passed = (int64_t)(now.tv_sec - start->tv_sec) * 1000 +
             (now.tv_nsec - start->tv_nsec) / 1000000;
    return passed >= timeout_ms ? 0 : (int)(timeout_ms - passed);
}

int tti_make_ours(int fd)
{
    int flags = fcntl(fd, F_GETFL);

    return flags != -1 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) != -1 &&
           fcntl(fd, F_SETFD, FD_CLOEXEC) != -1;
}

int tti_can_read_soon(int fd, int timeout_ms)
{
    struct pollfd waiting = {fd, POLLIN, 0};
    struct timespec start;
    int ready;

    clock_gettime(CLOCK_MONOTONIC, &start);
    do
        ready = poll(&waiting, 1, time_left(&start, timeout_ms));
    while (ready < 0 && errno == EINTR); /* a signal does not end the time */
    return ready > 0;
}

static int place_of(int fd)
{
    for (int i = 0; i < watched_count; i++)
        if (watched[i].fd == fd)
            return i;
    return -1;
}

/* The places can change while we go through them. */
static int is_silent(int fd)
{
    int place = place_of(fd);

    return place >= 0 && watched[place].is_silent;
}

/* Sleeps until something can be read. 1, or 0 when the time is over. */
static int sleep_until_readable(int timeout_ms)
{
    int patience = tti_server->patience == NULL ? -1 : tti_server->patience();
    int is_shorter = patience >= 0 && (timeout_ms < 0 || patience < timeout_ms);
    struct pollfd waiting[FIRST_WATCHED + WATCHED_MOST + OURS_MOST];
    int count = FIRST_WATCHED + watched_count;
    int ready;

    for (int i = 0; i < count; i++) {
        waiting[i].events = POLLIN;
        waiting[i].revents = 0;
        waiting[i].fd = i == SERVER ? tti_server->descriptor()
                        : i == WAKE ? wake_pipe[0]
                                    : watched[i - FIRST_WATCHED].fd;
    }
    ready = poll(waiting, (nfds_t)count, is_shorter ? patience : timeout_ms);
    if (ready < 0)
        return errno == EINTR ? 1 : TT_ERROR_SYSTEM;
    if (waiting[WAKE].revents != 0)
        empty_wake_pipe();
    for (int i = FIRST_WATCHED; i < count; i++) {
        if (waiting[i].revents == 0 || is_silent(waiting[i].fd))
            continue;
        /* A closed descriptor would be reported for ever. */
        if (waiting[i].revents & POLLNVAL)
            tti_unwatch(waiting[i].fd);
        else if (waiting[i].fd == tti_one_copy_door()) {
            tti_one_copy_open_door();
            continue;
        }
        add_simple(TT_EVENT_DESCRIPTOR, waiting[i].fd);
    }
    return ready > 0 || is_shorter;
}

/* The time is over, but not the work: a program with its own loop has to call again. */
static int come_back(void)
{
    tti_ring(wake_pipe[1]);
    return 0;
}

int tt_wait(tt_event *event, int timeout_ms)
{
    /* A file can bring something all the time, and a program that does not want to wait gets
     * its turn nevertheless. With one step it would come back for ever: only the second one
     * sees that nothing is left. */
    enum { STEPS_LEAST = 2 };
    /* One change can need a few rounds until all is drawn, but never so many. A server can also
     * name another size after every picture, for ever: then the work goes on between two of
     * them, and the time counts as if a file brought something all the time. */
    enum { ROUNDS_LEAST = 8 };
    struct timespec start = {0, 0};
    int steps = 0;
    int rounds = 0;
    int is_over = 0;

    if (tti_server == NULL)
        return TT_ERROR_NOT_STARTED;
    if (event == NULL || timeout_ms < -1)
        return TT_ERROR_VALUE;
    if (timeout_ms > 0)
        clock_gettime(CLOCK_MONOTONIC, &start);
    close_handed_over();
    tti_ask_tidy();
    for (;;) {
        int result;
        int has_more;
        int is_restless;
        int is_new;
        int is_busy;
        int has_time;
        int left;

        while (take_event(event)) {
            if (event->type == TT_EVENT_HANDED && !tti_one_copy_give(event->item))
                continue;
            if (event->type == TT_EVENT_WANTED)
                handed_over = event->fd;
            if (tti_ask_event(event))
                return 1;
            /* If it was an answer, it was for the file chooser, which knows it now. */
            tti_ask_tidy();
        }
        if (queue_failed) {
            queue_failed = 0;
            return TT_ERROR_MEMORY;
        }
        if (is_over)
            return come_back();
        result = tti_windows_update();
        if (result == 0)
            result = tti_server->receive();
        if (result < 0)
            return result;
        has_more = result > 0;
        tti_areas_tell();
        /* Before sleeping, nothing may be left to do. */
        is_restless = queue_length > 0 || tti_windows_waiting();
        if (!is_restless)
            rounds = 0;
        if (queue_failed)
            continue;
        if (is_restless && rounds < ROUNDS_LEAST) {
            rounds++;
            continue;
        }
        /* Only now, so that the user can stop a print between two pages. */
        if (tti_ask_go_on())
            continue;
        left = timeout_ms > 0 ? time_left(&start, timeout_ms) : timeout_ms;
        has_time = left != 0 || steps++ < STEPS_LEAST;
        is_busy = has_time ? tti_areas_work() : 1;
        tti_areas_tell(); /* the end of the work can be news, too, and here nothing else sees it */
        is_new = !is_restless && (queue_length > 0 || queue_failed || tti_windows_waiting());
        is_busy |= is_restless | is_new | has_more;
        left = timeout_ms > 0 ? time_left(&start, timeout_ms) : timeout_ms; /* it took some */
        /* While there is more of it, this only looks whether something else has happened. */
        result = sleep_until_readable(is_busy ? 0 : left);
        if (result < 0)
            return result;
        /* Every part of a file can change what is seen. That is drawn before the time is over. */
        if (is_new)
            continue;
        /* What has happened comes first, also if it is only for us. */
        is_over = is_busy && left == 0 && (result == 0 || !has_time);
        if (result == 0 && !is_busy)
            return 0;
    }
}

int tt_wake(void)
{
    int before = errno; /* a signal handler must not change it */
    int result = 0;

    if (wake_pipe[1] < 0)
        return TT_ERROR_NOT_STARTED;
    while (send(wake_pipe[1], &(char){WOKEN}, 1, MSG_NOSIGNAL) < 0) {
        char old[64];
        if (errno != EAGAIN && errno != EINTR) {
            result = TT_ERROR_SYSTEM;
            break;
        }
        /* Full, perhaps only of rings. This byte will do instead of some of the old ones:
         * after either kind, tt_wait() looks everywhere. */
        if (errno == EAGAIN)
            recv(wake_pipe[0], old, sizeof old, 0); /* or somebody else empties it */
    }
    errno = before;
    return result;
}

int tti_bell(void) { return fcntl(wake_pipe[1], F_DUPFD_CLOEXEC, 0); }

void tti_ring(int bell)
{
    /* If there is no room, enough is waiting there already. */
    while (send(bell, &(char){RUNG}, 1, MSG_NOSIGNAL) < 0 && errno == EINTR)
        ;
}

/* The signals of the program are not for a thread of ours. */
int tti_thread(void *(*work)(void *), void *given)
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
    error = pthread_create(&thread, &attributes, work, given);
    pthread_sigmask(SIG_SETMASK, &before, NULL);
    pthread_attr_destroy(&attributes);
    if (error == 0)
        return 0;
    errno = error;
    return TT_ERROR_SYSTEM;
}

static int watch_ours(int fd, int is_silent)
{
    if (ours_count == OURS_MOST)
        return TT_ERROR_FULL;
    /* The program may have closed this one, and never said so. */
    tti_unwatch(fd);
    watched[watched_count].fd = fd;
    watched[watched_count].is_silent = is_silent;
    watched[watched_count++].is_ours = 1;
    ours_count++;
    return 0;
}

int tti_watch(int fd) { return watch_ours(fd, 0); }

int tti_watch_silently(int fd) { return watch_ours(fd, 1); }

void tti_unwatch(int fd)
{
    int place = place_of(fd);

    if (place < 0)
        return;
    ours_count -= watched[place].is_ours;
    watched[place] = watched[--watched_count];
    forget_descriptor(fd);
}

int tt_watch(int fd)
{
    int place;

    if (tti_server == NULL)
        return TT_ERROR_NOT_STARTED;
    if (fd < 0 || fcntl(fd, F_GETFD) == -1)
        return TT_ERROR_VALUE;
    place = place_of(fd);
    if (place >= 0)
        return watched[place].is_ours ? TT_ERROR_VALUE : 0;
    if (watched_count - ours_count == WATCHED_MOST)
        return TT_ERROR_FULL;
    watched[watched_count].fd = fd;
    watched[watched_count].is_silent = 0;
    watched[watched_count++].is_ours = 0;
    return 0;
}

int tt_unwatch(int fd)
{
    int place;

    if (tti_server == NULL)
        return TT_ERROR_NOT_STARTED;
    place = place_of(fd);
    if (place < 0 || watched[place].is_ours)
        return TT_ERROR_VALUE;
    tti_unwatch(fd);
    return 0;
}

/* Ours are left out. Whoever writes to them rings, too, so the list does not change behind
 * the back of a program with a loop of its own. Two cannot ring: another start of the program,
 * and a helper that writes a picture for another program. */
int tt_descriptors(int *descriptors, int most)
{
    int count = FIRST_WATCHED;

    if (tti_server == NULL)
        return TT_ERROR_NOT_STARTED;
    if (most < 0 || (descriptors == NULL && most > 0))
        return TT_ERROR_VALUE;
    if (most > SERVER)
        descriptors[SERVER] = tti_server->descriptor();
    if (most > WAKE)
        descriptors[WAKE] = wake_pipe[0];
    for (int i = 0; i < watched_count; i++) {
        if (watched[i].is_ours && !watched[i].is_silent && watched[i].fd != tti_one_copy_door())
            continue;
        if (count < most)
            descriptors[count] = watched[i].fd;
        count++;
    }
    return count;
}
