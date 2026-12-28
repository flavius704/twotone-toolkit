/* The server disappears. The program must get an error, and stay alive. */
#include "check.h"
#include "twotone.h"

#include <signal.h>
#include <stdlib.h>

int main(void)
{
    const char *server = getenv("TEST_SERVER");
    tt_event event;
    int result;
    int window;

    if (server == NULL || tt_init(TT_API_1) != 0)
        return 1;
    window = tt_window("Lost", 2);
    CHECK(tt_show(window) == 0);
    while (tt_wait(&event, 300) > 0)
        ;
    kill((pid_t)atol(server), SIGKILL);
    while ((result = tt_wait(&event, 5000)) > 0)
        ;
    CHECK(result == TT_ERROR_SERVER_LOST);
    CHECK(tt_wait(&event, 0) == TT_ERROR_SERVER_LOST);
    /* Further calls may fail, but must not crash. */
    tt_show(tt_window("Too late", 2));
    CHECK(tt_close(window) == 0);
    tt_quit();
    CHECK(tt_init(TT_API_1) == TT_ERROR_NO_SERVER);
    return CHECK_RESULT();
}
