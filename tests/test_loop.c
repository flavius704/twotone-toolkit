/* A program with its own event loop, as docs/event-loops.md describes it.
 *
 * It uses only poll() to sleep. The test checks that nothing is missed, and
 * that nothing wakes the loop while nothing happens.
 * Usage: test_loop [SECONDS TO BE IDLE] */
#include "check.h"
#include "twotone.h"

#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/resource.h>
#include <sys/time.h>
#include <unistd.h>

static int events[6]; /* how many of each type */
static int program_pipe[2];

static void on_alarm(int number)
{
    (void)number;
    tt_wake();
}

static void alarm_in(int milliseconds)
{
    struct itimerval timer = {{0, 0}, {0, 0}};

    timer.it_value.tv_sec = milliseconds / 1000;
    timer.it_value.tv_usec = milliseconds % 1000 * 1000;
    setitimer(ITIMER_REAL, &timer, NULL);
}

/* Everything that must be done before sleeping. */
static void handle_events(void)
{
    tt_event event;
    int result;
    char byte;

    while ((result = tt_wait(&event, 0)) > 0) {
        CHECK(event.type >= 1 && event.type <= 5);
        events[event.type]++;
        if (event.type == TT_EVENT_DESCRIPTOR) {
            CHECK(event.fd == program_pipe[0]);
            CHECK(read(program_pipe[0], &byte, 1) == 1);
        }
    }
    if (result < 0) {
        fprintf(stderr, "tt_wait: %s\n", tt_error_text(result));
        exit(1);
    }
}

/* Sleeps once. Returns how many descriptors have data. */
static int sleep_once(int timeout_ms)
{
    int descriptors[8];
    struct pollfd waiting[8];
    int count = tt_descriptors(descriptors, 8);

    CHECK(count >= 2 && count <= 8);
    for (int i = 0; i < count; i++) {
        waiting[i].fd = descriptors[i];
        waiting[i].events = POLLIN;
        waiting[i].revents = 0;
    }
    return poll(waiting, (nfds_t)count, timeout_ms);
}

/* Goes round the loop until the server has been silent for a while. */
static void settle(void)
{
    int rounds = 0;

    handle_events();
    while (sleep_once(300) != 0) {
        handle_events();
        CHECK(++rounds < 1000);
        if (rounds >= 1000)
            exit(1);
    }
}

static void check_calls(void)
{
    int descriptors[3] = {-1, -1, -1};
    int all;

    all = tt_descriptors(NULL, 0);
    CHECK(all == 2);
    CHECK(tt_descriptors(NULL, 1) == TT_ERROR_VALUE);
    CHECK(tt_descriptors(descriptors, -1) == TT_ERROR_VALUE);
    CHECK(tt_descriptors(descriptors, 1) == all); /* says how many it needs */
    CHECK(descriptors[0] >= 0 && descriptors[1] == -1);
    CHECK(tt_descriptors(descriptors, 3) == all);
    CHECK(descriptors[1] >= 0 && descriptors[2] == -1);
}

int main(int count, char **arguments)
{
    int idle = count > 1 ? atoi(arguments[1]) : 2;
    int descriptors[3];
    struct rusage before;
    struct rusage after;
    long woken;
    int window;

    CHECK(tt_descriptors(descriptors, 3) == TT_ERROR_NOT_STARTED);
    CHECK(tt_wake() == TT_ERROR_NOT_STARTED);
    if (tt_init(TT_API_1) != 0)
        return 1;
    check_calls();
    window = tt_window("Loop", TT_COLOURS_2);
    CHECK(window > 0);
    CHECK(tt_show(window) == 0);
    settle();

    /* A signal handler wakes the loop. Three calls may be one event. */
    signal(SIGALRM, on_alarm);
    alarm_in(100);
    while (sleep_once(5000) < 0) /* the signal itself interrupts poll() */
        ;
    handle_events();
    CHECK(events[TT_EVENT_WAKE] == 1);
    tt_wake();
    tt_wake();
    tt_wake();
    CHECK(sleep_once(5000) == 1);
    handle_events();
    CHECK(events[TT_EVENT_WAKE] >= 2 && events[TT_EVENT_WAKE] <= 4);

    /* A descriptor of the program. */
    CHECK(pipe(program_pipe) == 0);
    CHECK(tt_watch(program_pipe[0]) == 0);
    CHECK(tt_descriptors(descriptors, 3) == 3 && descriptors[2] == program_pipe[0]);
    CHECK(write(program_pipe[1], "ab", 2) == 2);
    CHECK(sleep_once(5000) == 1);
    handle_events();
    CHECK(events[TT_EVENT_DESCRIPTOR] == 2); /* it reads one byte each time */
    CHECK(tt_unwatch(program_pipe[0]) == 0);
    CHECK(tt_descriptors(descriptors, 3) == 2);

    /* A second window: its events come while the program is doing other things. */
    CHECK(tt_show(tt_window("Second", TT_COLOURS_2)) == 0);
    settle();

    /* Nothing happens, so nothing may wake us. The one switch that is allowed
     * is falling asleep itself. */
    getrusage(RUSAGE_SELF, &before);
    CHECK(sleep_once(idle * 1000) == 0);
    getrusage(RUSAGE_SELF, &after);
    woken = after.ru_nvcsw - before.ru_nvcsw;
    printf("own loop: %d seconds idle, slept %ld times\n", idle, woken);
    CHECK(woken <= 1);

    CHECK(tt_close(window) == 0);
    settle();
    tt_quit();
    CHECK(tt_descriptors(descriptors, 3) == TT_ERROR_NOT_STARTED);
    return CHECK_RESULT();
}
