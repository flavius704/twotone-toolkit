#include "reading.h"
#include "event.h"
#include "twotone.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

/* The first block is small, so that the first lines are there at once. */
enum { FIRST = 64 * 1024, LARGEST = 4 * 1024 * 1024, AT_ONCE = 256 * 1024 };
/* What comes slowly is shown nevertheless: after so many milliseconds. */
enum { PATIENCE = 200 };

struct tti_reading {
    int fd, bell;         /* only the thread uses them */
    pthread_mutex_t lock; /* for the rest */
    tti_block *first, *last;
    int state;
    int is_unwanted;
    int is_over; /* the thread touches nothing any more */
};

static void clean_up(tti_reading *reading)
{
    while (reading->first != NULL) {
        tti_block *block = reading->first;
        reading->first = block->next;
        tti_block_leave(block);
    }
    pthread_mutex_destroy(&reading->lock);
    free(reading);
}

/* ---- In the thread ---- */

/* 1 as long as somebody wants the file. */
static int hand_over(tti_reading *reading, tti_block *block)
{
    int is_wanted;

    pthread_mutex_lock(&reading->lock);
    is_wanted = !reading->is_unwanted;
    if (block != NULL && reading->last != NULL)
        reading->last->next = block;
    else if (block != NULL)
        reading->first = block;
    reading->last = block != NULL ? block : reading->last;
    pthread_mutex_unlock(&reading->lock);
    if (block != NULL)
        tti_ring(reading->bell);
    return is_wanted;
}

/* Is there something in it that should not wait for the rest? */
static int is_late(const tti_reading *reading, const tti_block *block, int64_t end)
{
    struct pollfd file = {reading->fd, POLLIN, 0};
    int64_t left = end - tti_clock_ms();

    return block->used > 0 && (left <= 0 || poll(&file, 1, (int)left) == 0);
}

/* Until the block is full, the file ends, or it takes too long. 1 if there is more, 0 at the
 * end, or an error. */
static int fill(tti_reading *reading, tti_block *block)
{
    int64_t end = tti_clock_ms() + PATIENCE;

    while (block->used < block->size && !is_late(reading, block, end)) {
        int64_t room = block->size - block->used;
        ssize_t count = read(reading->fd, block->bytes + block->used,
                             (size_t)(room < AT_ONCE ? room : AT_ONCE));
        if (count == 0)
            return 0;
        if (count > 0)
            block->used += count;
        else if (errno == EAGAIN || errno == EWOULDBLOCK)
            poll(&(struct pollfd){reading->fd, POLLIN, 0}, 1, -1);
        else if (errno != EINTR)
            return TT_ERROR_SYSTEM;
        if (!hand_over(reading, NULL))
            return 0;
    }
    return 1;
}

static int read_all(tti_reading *reading)
{
    struct stat about;
    int state = 1;

    /* NetBSD would give us the bytes of a folder as if they were a text. */
    if (fstat(reading->fd, &about) == 0 && S_ISDIR(about.st_mode))
        return TT_ERROR_SYSTEM;
    for (int64_t size = FIRST; state == 1; size = size * 4 > LARGEST ? LARGEST : size * 4) {
        tti_block *block = tti_block_new(size);
        if (block == NULL)
            return TT_ERROR_MEMORY;
        state = fill(reading, block);
        if (block->used < block->size) { /* the last one, or a slow one */
            tti_block *smaller = realloc(block, sizeof *block + (size_t)block->used);
            block = smaller == NULL ? block : smaller;
            block->size = block->used;
        }
        if (!hand_over(reading, block))
            return 0;
    }
    return state;
}

static void *work(void *given)
{
    tti_reading *reading = given;
    int state = read_all(reading);
    int bell = reading->bell;
    int is_unwanted;

    close(reading->fd);
    pthread_mutex_lock(&reading->lock);
    reading->state = state;
    reading->is_over = 1;
    is_unwanted = reading->is_unwanted;
    pthread_mutex_unlock(&reading->lock);
    if (is_unwanted)
        clean_up(reading);
    tti_ring(bell);
    close(bell);
    return NULL;
}

/* ---- Outside of it ---- */

int tti_reading_start(tti_reading **made, int fd)
{
    tti_reading *reading = calloc(1, sizeof *reading);
    int error = TT_ERROR_SYSTEM;

    if (reading == NULL)
        return TT_ERROR_MEMORY;
    if (pthread_mutex_init(&reading->lock, NULL) != 0) {
        free(reading);
        return TT_ERROR_MEMORY;
    }
    reading->state = 1;
    reading->fd = fcntl(fd, F_DUPFD_CLOEXEC, 0);
    reading->bell = tti_bell();
    if (reading->fd >= 0 && reading->bell >= 0)
        error = tti_thread(work, reading);
    if (error == 0) {
        *made = reading;
        return 0;
    }
    if (reading->fd >= 0)
        close(reading->fd);
    if (reading->bell >= 0)
        close(reading->bell);
    clean_up(reading);
    return error;
}

tti_block *tti_reading_take(tti_reading *reading, int *state)
{
    tti_block *block;

    pthread_mutex_lock(&reading->lock);
    block = reading->first;
    if (block != NULL) {
        reading->first = block->next;
        reading->last = reading->first == NULL ? NULL : reading->last;
        block->next = NULL;
    }
    *state = reading->state;
    pthread_mutex_unlock(&reading->lock);
    return block;
}

void tti_reading_stop(tti_reading *reading)
{
    int is_over;

    if (reading == NULL)
        return;
    pthread_mutex_lock(&reading->lock);
    reading->is_unwanted = 1;
    is_over = reading->is_over;
    pthread_mutex_unlock(&reading->lock);
    if (is_over) /* otherwise the thread does it */
        clean_up(reading);
}
