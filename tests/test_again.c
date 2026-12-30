/* A program may lose its server and connect again for days. No open file and no memory may
 * stay behind each time. */
#include "check.h"
#include "twotone.h"

#include <fcntl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <time.h>

enum { ROUNDS = 200 };

static int open_files(void)
{
    int count = 0;

    for (int i = 0; i < 1024; i++)
        count += fcntl(i, F_GETFD) != -1;
    return count;
}

/* The most that was ever in use, in KB. FreeBSD looks only now and then, at a program that is
 * just working, so there has to be some work first: or it can still be the number of the start. */
static long memory(void)
{
    struct rusage usage;
    clock_t start = clock();

    while (clock() - start < CLOCKS_PER_SEC / 10)
        ;
    getrusage(RUSAGE_SELF, &usage);
    return usage.ru_maxrss;
}

int main(void)
{
    int files = 0;
    long before = 0;
    tt_event event;

    for (int i = 0; i < ROUNDS; i++) {
        int descriptors[4];
        int result;
        CHECK(tt_init(TT_API_1) == 0);
        CHECK(tt_show(tt_window("Again", 2)) == 0);
        while (tt_wait(&event, 5) > 0)
            ;
        CHECK(tt_descriptors(descriptors, 4) >= 1);
        shutdown(descriptors[0], SHUT_RDWR); /* as if the server had gone */
        while ((result = tt_wait(&event, 5000)) > 0)
            ;
        CHECK(result == TT_ERROR_SERVER_LOST);
        tt_quit();
        if (i == 20) {
            files = open_files();
            before = memory();
        }
    }
    CHECK(open_files() == files);
    /* 10 KB each time would be 1800. AddressSanitizer keeps freed memory for a while. */
#ifndef __SANITIZE_ADDRESS__
    CHECK(memory() - before < 1000);
#endif
    printf("%d times: %d open files, %ld KB more\n", ROUNDS, open_files(), memory() - before);
    return CHECK_RESULT();
}
