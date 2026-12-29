/* Measures a program on X, seen from outside: how long until its window shows
 * something, its memory, and how often it wakes up while nothing happens. Reads
 * /proc, so it only runs on Linux.
 * Usage: measure SECONDS_IDLE PROGRAM */
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

enum { STARTS = 11 };

static Display *display;

static long long now_us(void)
{
    struct timespec now;

    clock_gettime(CLOCK_MONOTONIC, &now);
    return now.tv_sec * 1000000LL + now.tv_nsec / 1000;
}

/* Is there a black and a white pixel in the first rows? */
static int shows_something(Window window)
{
    XWindowAttributes size;
    XImage *image;
    int black = 0;
    int white = 0;

    if (!XGetWindowAttributes(display, window, &size) || size.map_state != IsViewable)
        return 0;
    image = XGetImage(display, window, 0, 0, (unsigned)size.width, 40, AllPlanes, ZPixmap);
    if (image == NULL)
        return 0;
    for (int y = 0; y < 40; y++) {
        for (int x = 0; x < size.width; x++) {
            black |= XGetPixel(image, x, y) == BlackPixel(display, 0);
            white |= XGetPixel(image, x, y) == WhitePixel(display, 0);
        }
    }
    XDestroyImage(image);
    return black && white;
}

static pid_t start(const char *program, long long *took)
{
    long long begin = now_us();
    Window window = 0;
    pid_t child = fork();

    if (child == 0) {
        close(ConnectionNumber(display));
        execl(program, program, (char *)NULL);
        _exit(127);
    }
    while (window == 0 || !shows_something(window)) {
        XEvent event;
        if (window != 0 && XPending(display) == 0) {
            nanosleep(&(struct timespec){0, 200000}, NULL);
            continue;
        }
        XNextEvent(display, &event);
        if (event.type == MapNotify)
            window = event.xmap.window;
    }
    *took = now_us() - begin;
    return child;
}

/* The sum of the numbers in the lines that start with this word. In smaps, only for what
 * comes from this file, if one is named. */
static long read_number(pid_t process, const char *file, const char *word, const char *mapped)
{
    char line[400];
    long sum = 0;
    int counts = mapped == NULL;
    FILE *opened;

    snprintf(line, sizeof line, "/proc/%ld/%s", (long)process, file);
    opened = fopen(line, "r");
    if (opened == NULL)
        exit(1);
    while (fgets(line, sizeof line, opened) != NULL) {
        const char *first = strchr(line, ' ');
        const char *colon = strchr(line, ':');
        if (mapped != NULL && first != NULL && (colon == NULL || first < colon))
            counts = strstr(line, mapped) != NULL; /* the addresses: something new begins */
        else if (counts && strncmp(line, word, strlen(word)) == 0)
            sum += atol(colon + 1);
    }
    fclose(opened);
    return sum;
}

/* With a second one running: what both use is there only once. */
static void print_memory(pid_t child)
{
    printf("own memory (Private_Dirty): %ld KB\n",
           read_number(child, "smaps_rollup", "Private_Dirty", NULL));
    printf("shared code: %ld KB, of which libtwotone.so %ld KB\n",
           read_number(child, "smaps_rollup", "Shared_", NULL),
           read_number(child, "smaps", "Shared_", "libtwotone.so"));
    printf("read from files and not shared: %ld KB\n",
           read_number(child, "smaps_rollup", "Private_Clean", NULL));
}

static int compare(const void *a, const void *b)
{
    long long difference = *(const long long *)a - *(const long long *)b;

    return difference < 0 ? -1 : difference > 0;
}

int main(int count, char **arguments)
{
    long long took[STARTS];
    long before;
    pid_t child = 0;
    pid_t second;
    long long ignored;

    if (count != 3)
        return 2;
    display = XOpenDisplay(NULL);
    if (display == NULL)
        return 1;
    XSelectInput(display, DefaultRootWindow(display), SubstructureNotifyMask);
    for (int i = 0; i < STARTS; i++) {
        if (child != 0) {
            kill(child, SIGTERM);
            waitpid(child, NULL, 0);
        }
        XSync(display, True);
        child = start(arguments[2], &took[i]);
    }
    qsort(took, STARTS, sizeof *took, compare);
    printf("start to visible window: %.1f ms (middle of %d), at most %.1f ms\n",
           (double)took[STARTS / 2] / 1000, STARTS, (double)took[STARTS - 1] / 1000);
    sleep(1);
    second = start(arguments[2], &ignored);
    sleep(1);
    print_memory(child);
    kill(second, SIGTERM);
    waitpid(second, NULL, 0);
    sleep(1); /* its window lay on the first one, which draws itself again */
    before = read_number(child, "status", "voluntary_ctxt_switches", NULL);
    sleep((unsigned)atoi(arguments[1]));
    printf("wake-ups in %s seconds: %ld\n", arguments[1],
           read_number(child, "status", "voluntary_ctxt_switches", NULL) - before);
    kill(child, SIGTERM);
    waitpid(child, NULL, 0);
    XCloseDisplay(display);
    return 0;
}
