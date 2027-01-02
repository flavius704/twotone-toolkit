/* tt_wait() and what belongs to it, handles of windows, and being idle.
 * Usage: test_wait [SECONDS TO BE IDLE] */
#include "check.h"
#include "event.h"
#include "twotone.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>

static long now_ms(void)
{
    struct timespec now;

    clock_gettime(CLOCK_MONOTONIC, &now);
    return (long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static void on_alarm(int number)
{
    (void)number;
    errno = 12345;
    tt_wake();
    if (errno != 12345)
        abort();
}

/* Everything returns TT_ERROR_NOT_STARTED, and nothing crashes. */
static void check_not_started(void)
{
    tt_event event;

    CHECK(tt_window("x", 2) == TT_ERROR_NOT_STARTED);
    CHECK(tt_show(1) == TT_ERROR_NOT_STARTED);
    CHECK(tt_copy_text("x") == TT_ERROR_NOT_STARTED);
    CHECK(tt_offer_picture() == TT_ERROR_NOT_STARTED);
    CHECK(tt_copy_picture(TT_PICTURE_BITS, 8, 1, 1, "x") == TT_ERROR_NOT_STARTED);
    CHECK(tt_close(1) == TT_ERROR_NOT_STARTED);
    CHECK(tt_wait(&event, 0) == TT_ERROR_NOT_STARTED);
    CHECK(tt_wake() == TT_ERROR_NOT_STARTED);
    CHECK(tt_watch(0) == TT_ERROR_NOT_STARTED);
    CHECK(tt_unwatch(0) == TT_ERROR_NOT_STARTED);
}

static void check_windows(void)
{
    static const int wrong[] = {0, -1, 1, 2, 65535, 65536, 65537, INT_MAX, INT_MIN};
    char long_title[1100];
    int handles[70];
    int count = 0;
    int first;

    for (size_t i = 0; i < sizeof wrong / sizeof *wrong; i++) {
        CHECK(tt_show(wrong[i]) == TT_ERROR_HANDLE);
        CHECK(tt_close(wrong[i]) == TT_ERROR_HANDLE);
    }
    CHECK(tt_window(NULL, 2) == TT_ERROR_VALUE);
    CHECK(tt_window("x", 16) == TT_ERROR_NOT_SUPPORTED);
    CHECK(tt_window("x", 256) == TT_ERROR_NOT_SUPPORTED);
    CHECK(tt_window("x", TT_COLOURS_256) == TT_ERROR_NOT_SUPPORTED);
    CHECK(tt_window("x", 3) == TT_ERROR_VALUE);
    memset(long_title, 'x', sizeof long_title);
    long_title[sizeof long_title - 1] = '\0';
    CHECK(tt_window(long_title, 2) == TT_ERROR_VALUE);

    first = tt_window("First", 2);
    CHECK(first > 0);
    CHECK(tt_close(first) == 0);
    CHECK(tt_close(first) == TT_ERROR_HANDLE);
    CHECK(tt_show(first) == TT_ERROR_HANDLE);
    CHECK(tt_window("Same place", 2) != first);

    while (count < 70 && (handles[count] = tt_window("Many", 2)) > 0)
        count++;
    CHECK(count == 63 && handles[count] == TT_ERROR_FULL);
    CHECK(tt_show(first) == TT_ERROR_HANDLE);
    for (int i = 0; i < count; i++)
        CHECK(tt_close(handles[i]) == 0);
}

/* Both have data at the same time. After the first is reported, neither is
 * wanted any more, and the numbers may belong to other files soon. */
static void check_two_descriptors(void)
{
    tt_event event;
    int one[2];
    int two[2];

    CHECK(pipe(one) == 0 && pipe(two) == 0);
    CHECK(tt_watch(one[0]) == 0 && tt_watch(two[0]) == 0);
    CHECK(write(one[1], "x", 1) == 1 && write(two[1], "x", 1) == 1);
    CHECK(tt_wait(&event, -1) == 1 && event.type == TT_EVENT_DESCRIPTOR);
    CHECK(tt_unwatch(one[0]) == 0 && tt_unwatch(two[0]) == 0);
    CHECK(tt_wait(&event, 0) == 0);
    for (int i = 0; i < 2; i++) {
        close(one[i]);
        close(two[i]);
    }
}

static void check_waiting(void)
{
    tt_event event;
    int ends[2];
    long start;
    int count;

    CHECK(sizeof event == 64);
    CHECK(tt_wait(NULL, 0) == TT_ERROR_VALUE);
    CHECK(tt_wait(&event, -2) == TT_ERROR_VALUE);

    while (tt_wait(&event, 300) > 0)
        ;
    start = now_ms();
    CHECK(tt_wait(&event, 200) == 0);
    CHECK(now_ms() - start >= 199);

    signal(SIGALRM, on_alarm);
    alarm(1);
    start = now_ms();
    CHECK(tt_wait(&event, -1) == 1 && event.type == TT_EVENT_WAKE);
    CHECK(event.window == 0 && event.item == 0 && event.age == -1 &&
          event.reserved[5] == 0);

    /* More wake-ups than fit in the pipe: never blocks, never lost. */
    for (int i = 0; i < 100000; i++)
        CHECK(tt_wake() == 0);
    for (count = 0; tt_wait(&event, 0) > 0; count++)
        CHECK(event.type == TT_EVENT_WAKE);
    CHECK(count >= 1);

    CHECK(tt_watch(-1) == TT_ERROR_VALUE);
    CHECK(tt_watch(9999) == TT_ERROR_VALUE);
    CHECK(pipe(ends) == 0);
    CHECK(tt_unwatch(ends[0]) == TT_ERROR_VALUE);
    CHECK(tt_watch(ends[0]) == 0);
    CHECK(tt_watch(ends[0]) == 0);
    CHECK(tt_wait(&event, 0) == 0);
    CHECK(write(ends[1], "x", 1) == 1);
    CHECK(tt_wait(&event, -1) == 1);
    CHECK(event.type == TT_EVENT_DESCRIPTOR && event.fd == ends[0]);
    CHECK(tt_unwatch(ends[0]) == 0);
    close(ends[0]);
    close(ends[1]);
    check_two_descriptors();
}

/* Other programs want a picture, and nobody looks. They cannot take all descriptors, and who is
 * turned away hears it at once. */
static void check_wanted(void)
{
    enum { ASKED = 20, TAKEN = 16 };
    int ends[ASKED][2];
    tt_event event;
    char byte;
    int count = 0;

    for (int i = 0; i < ASKED; i++) {
        CHECK(pipe(ends[i]) == 0);
        CHECK(fcntl(ends[i][1], F_SETFL, O_WRONLY | O_NONBLOCK) == 0);
        CHECK((tti_event_wanted(ends[i][1]) == 0) == (i < TAKEN));
    }
    CHECK(read(ends[TAKEN][0], &byte, 1) == 0);
    while (tt_wait(&event, 0) == 1) {
        if (event.type != TT_EVENT_WANTED)
            continue;
        /* A helper expects an output that waits. */
        CHECK(event.fd == ends[count][1] && (fcntl(event.fd, F_GETFL) & O_NONBLOCK) == 0);
        /* One helper must not hold the output of another one open. */
        CHECK((fcntl(event.fd, F_GETFD) & FD_CLOEXEC) != 0);
        count++;
    }
    CHECK(count == TAKEN);
    for (int i = 0; i < ASKED; i++) {
        CHECK(read(ends[i][0], &byte, 1) == 0); /* None is open any more. */
        close(ends[i][0]);
    }
}

int main(int count, char **arguments)
{
    int idle = count > 1 ? atoi(arguments[1]) : 2;
    struct rusage before;
    struct rusage after;
    tt_event event;
    int old;

    check_not_started();
    if (tt_init(TT_API_1) != 0)
        return 1;
    CHECK(tt_init(TT_API_1) == TT_ERROR_STARTED);
    check_windows();
    old = tt_window("Wait", 2);
    CHECK(tt_show(old) == 0);
    CHECK(tt_show(old) == 0);
    check_waiting();
    check_wanted();

    getrusage(RUSAGE_SELF, &before);
    CHECK(tt_wait(&event, idle * 1000) == 0);
    getrusage(RUSAGE_SELF, &after);
    printf("tt_wait: %d seconds idle, slept %ld times\n", idle, after.ru_nvcsw - before.ru_nvcsw);
    CHECK(after.ru_nvcsw - before.ru_nvcsw <= 1);

    tt_quit();
    check_not_started();
    /* Starting again works, and old handles stay wrong. */
    CHECK(tt_init(TT_API_1) == 0);
    CHECK(tt_show(old) == TT_ERROR_HANDLE);
    CHECK(tt_show(tt_window("Again", 2)) == 0);
    CHECK(tt_wait(&event, 100) == 0);
    tt_quit();
    return CHECK_RESULT();
}
