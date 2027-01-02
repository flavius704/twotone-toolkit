/* A window that offers a picture, and makes it only when another program wants it. F2 offers it,
 * F3 copies a name, F4 offers it twice. A line says what comes when somebody asks:
 * "quick N", "slow N" or "late N" bytes from a helper, "own N" from this program itself,
 * or "ignore". It says what has happened, and how each helper ended. */
#include "twotone.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static void rest(int milliseconds)
{
    struct timespec time = {milliseconds / 1000, (long)(milliseconds % 1000) * 1000000};

    nanosleep(&time, NULL);
}

/* Byte number i is i % 251, so that one that is lost or comes twice is found. 1, or 0 if nobody
 * takes it. */
static int put_bytes(int fd, long count, int most, int pause)
{
    static unsigned char block[251 * 256];
    long done = 0;

    for (size_t i = 0; i < sizeof block; i++)
        block[i] = (unsigned char)(i % 251);
    while (done < count) {
        size_t from = (size_t)(done % 251);
        size_t length = sizeof block - from;
        ssize_t written;
        if (length > (size_t)most)
            length = (size_t)most;
        if ((long)length > count - done)
            length = (size_t)(count - done);
        written = write(fd, block + from, length);
        if (written <= 0)
            return 0;
        done += written;
        rest(pause);
    }
    return 1;
}

static int be_helper(const char *way, long count)
{
    signal(SIGPIPE, SIG_IGN);
    if (way[0] == 'l')
        rest(11000); /* more than the time after which a program that takes nothing is given up */
    return !put_bytes(STDOUT_FILENO, count, way[0] == 's' ? 7 : 1 << 20, way[0] == 's' ? 50 : 0);
}

/* The helper is a program of its own, so that it has nothing open that belongs to the window. */
static void start_helper(const char *program, const char *way, long count, int fd)
{
    char number[24];

    if (fork() != 0)
        return;
    snprintf(number, sizeof number, "%ld", count);
    if (dup2(fd, STDOUT_FILENO) >= 0)
        execl(program, program, way, number, (char *)NULL);
    _exit(2);
}

static void answer(const char *program, const char *way, long count, int fd)
{
    printf("wanted\n");
    fflush(stdout);
    if (way[0] == 'o')
        put_bytes(fd, count, 1000, 0);
    else if (way[0] != 'i')
        start_helper(program, way, count, fd);
}

static void look_for_helpers(void)
{
    int status;

    while (waitpid(-1, &status, WNOHANG) > 0)
        printf("helper %d\n", WIFEXITED(status) ? WEXITSTATUS(status) : -1);
}

int main(int words, char **word)
{
    char line[64];
    char way[16] = "quick";
    long count = 1000;
    tt_event event;
    int window;
    int result;

    if (words == 3)
        return be_helper(word[1], atol(word[2]));
    if (tt_init(TT_API_1) != 0)
        return 1;
    window = tt_window("Offer test", TT_COLOURS_2);
    tt_label(window, "F2, F3 and F4 copy.");
    tt_watch(STDIN_FILENO);
    result = tt_show(window);
    while (result >= 0) {
        look_for_helpers();
        fflush(stdout);
        result = tt_wait(&event, 50);
        if (result <= 0)
            continue;
        if (event.type == TT_EVENT_KEY && event.key == TT_KEY_F1 + 1)
            printf("offered %d\n", tt_offer_picture());
        if (event.type == TT_EVENT_KEY && event.key == TT_KEY_F1 + 2)
            printf("copied %d\n", tt_copy_text("a name"));
        if (event.type == TT_EVENT_KEY && event.key == TT_KEY_F1 + 3)
            printf("twice %d\n", tt_offer_picture() + tt_offer_picture());
        if (event.type == TT_EVENT_WANTED)
            answer(word[0], way, count, event.fd);
        if (event.type == TT_EVENT_OFFER_OVER)
            printf("over\n");
        if (event.type == TT_EVENT_CLOSE)
            break;
        if (event.type != TT_EVENT_DESCRIPTOR)
            continue;
        memset(line, 0, sizeof line);
        if (read(STDIN_FILENO, line, sizeof line - 1) <= 0 ||
            sscanf(line, "%15s %ld", way, &count) != 2)
            break;
        printf("ready\n");
    }
    tt_quit();
    return result < 0;
}
