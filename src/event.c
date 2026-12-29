#include "event.h"
#include "ask.h"
#include "window.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

enum { WATCHED_MOST = 64, SERVER = 0, WAKE = 1, FIRST_WATCHED = 2 };

/* The oldest event is queue[0]. The queue is short: tt_wait() reads new events
 * only when it is empty. */
static tt_event *queue;
static int queue_length;
static int queue_room;
static int queue_failed;

/* Our clock when what is being handled now happened, as far as we know. */
static int happened_known;
static uint32_t happened;

static int watched[WATCHED_MOST];
static int watched_count;

/* tt_wake() writes a byte to this pipe. That is allowed in a signal handler
 * and from other threads, and it makes poll() return. */
static int wake_pipe[2] = {-1, -1};

static int open_wake_pipe(void)
{
    if (pipe(wake_pipe) != 0) {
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

void tti_events_stop(void)
{
    for (int i = 0; i < 2; i++) {
        if (wake_pipe[i] >= 0)
            close(wake_pipe[i]);
        wake_pipe[i] = -1;
    }
    free(queue);
    queue = NULL;
    queue_length = queue_room = queue_failed = 0;
    watched_count = 0;
}

static uint32_t milliseconds(void)
{
    struct timespec now;

    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint32_t)now.tv_sec * 1000u + (uint32_t)(now.tv_nsec / 1000000);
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
    uint32_t now = server_time == 0 ? 0 : milliseconds();
    int age = tti_event_age(now, server_time);

    happened_known = age >= 0;
    happened = now - (uint32_t)(age > 0 ? age : 0);
}

/* A slider that is dragged changes many times, and so does the size of a window. The
 * program reads the value anyway, so the last one is enough. */
static int is_repeated(const tt_event *event)
{
    const tt_event *last;

    if (queue_length == 0 || (event->type != TT_EVENT_CHANGE && event->type != TT_EVENT_SIZE))
        return 0;
    last = &queue[queue_length - 1];
    return last->type == event->type && last->item == event->item;
}

void tti_event_add(const tt_event *event)
{
    if (is_repeated(event))
        queue_length--;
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
        event->age = (int32_t)((milliseconds() - (uint32_t)event->age) & INT32_MAX);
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

static void empty_wake_pipe(void)
{
    char bytes[64];
    int woken = 0;

    while (read(wake_pipe[0], bytes, sizeof bytes) > 0)
        woken = 1;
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
    passed = (int64_t)(now.tv_sec - start->tv_sec) * 1000 + (now.tv_nsec - start->tv_nsec) / 1000000;
    return passed >= timeout_ms ? 0 : (int)(timeout_ms - passed);
}

/* Sleeps until something can be read. 1, or 0 when the time is over. */
static int sleep_until_readable(int timeout_ms)
{
    int patience = tti_server->patience == NULL ? -1 : tti_server->patience();
    int is_shorter = patience >= 0 && (timeout_ms < 0 || patience < timeout_ms);
    struct pollfd waiting[FIRST_WATCHED + WATCHED_MOST];
    int count = FIRST_WATCHED + watched_count;
    int ready;

    for (int i = 0; i < count; i++) {
        waiting[i].events = POLLIN;
        waiting[i].revents = 0;
        waiting[i].fd = i == SERVER ? tti_server->descriptor()
                        : i == WAKE ? wake_pipe[0]
                                    : watched[i - FIRST_WATCHED];
    }
    ready = poll(waiting, (nfds_t)count, is_shorter ? patience : timeout_ms);
    if (ready < 0)
        return errno == EINTR ? 1 : TT_ERROR_SYSTEM;
    if (waiting[WAKE].revents != 0)
        empty_wake_pipe();
    for (int i = FIRST_WATCHED; i < count; i++) {
        if (waiting[i].revents == 0)
            continue;
        /* A closed descriptor would be reported for ever. */
        if (waiting[i].revents & POLLNVAL)
            tt_unwatch(waiting[i].fd);
        add_simple(TT_EVENT_DESCRIPTOR, waiting[i].fd);
    }
    return ready > 0 || is_shorter;
}

int tt_wait(tt_event *event, int timeout_ms)
{
    struct timespec start = {0, 0};

    if (tti_server == NULL)
        return TT_ERROR_NOT_STARTED;
    if (event == NULL || timeout_ms < -1)
        return TT_ERROR_VALUE;
    if (timeout_ms > 0)
        clock_gettime(CLOCK_MONOTONIC, &start);
    tti_ask_tidy();
    for (;;) {
        int result;

        while (take_event(event)) {
            if (tti_ask_event(event))
                return 1;
            /* If it was an answer, it was for the file chooser, which knows it now. */
            tti_ask_tidy();
        }
        if (queue_failed) {
            queue_failed = 0;
            return TT_ERROR_MEMORY;
        }
        result = tti_windows_update();
        if (result == 0)
            result = tti_server->receive();
        if (result < 0)
            return result;
        /* Before sleeping, nothing may be left to do. */
        if (queue_length > 0 || queue_failed || tti_windows_waiting())
            continue;
        result = sleep_until_readable(timeout_ms > 0 ? time_left(&start, timeout_ms)
                                                     : timeout_ms);
        if (result <= 0)
            return result;
    }
}

int tt_wake(void)
{
    int before = errno; /* a signal handler must not change it */
    int result = 0;

    if (wake_pipe[1] < 0)
        return TT_ERROR_NOT_STARTED;
    while (write(wake_pipe[1], "", 1) < 0) {
        if (errno == EAGAIN)
            break;
        if (errno != EINTR) {
            result = TT_ERROR_SYSTEM;
            break;
        }
    }
    errno = before;
    return result;
}

int tt_watch(int fd)
{
    if (tti_server == NULL)
        return TT_ERROR_NOT_STARTED;
    if (fd < 0 || fcntl(fd, F_GETFD) == -1)
        return TT_ERROR_VALUE;
    for (int i = 0; i < watched_count; i++)
        if (watched[i] == fd)
            return 0;
    if (watched_count == WATCHED_MOST)
        return TT_ERROR_FULL;
    watched[watched_count++] = fd;
    return 0;
}

int tt_unwatch(int fd)
{
    if (tti_server == NULL)
        return TT_ERROR_NOT_STARTED;
    for (int i = 0; i < watched_count; i++) {
        if (watched[i] == fd) {
            watched[i] = watched[--watched_count];
            forget_descriptor(fd);
            return 0;
        }
    }
    return TT_ERROR_VALUE;
}

int tt_descriptors(int *descriptors, int most)
{
    int count = FIRST_WATCHED + watched_count;

    if (tti_server == NULL)
        return TT_ERROR_NOT_STARTED;
    if (most < 0 || (descriptors == NULL && most > 0))
        return TT_ERROR_VALUE;
    for (int i = 0; i < count && i < most; i++)
        descriptors[i] = i == SERVER ? tti_server->descriptor()
                         : i == WAKE ? wake_pipe[0]
                                     : watched[i - FIRST_WATCHED];
    return count;
}
