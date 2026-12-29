/* A program closes a descriptor that it watches, and forgets tt_unwatch(). It is told once,
 * and nothing else gets lost. On the Hurd, poll() does not say that before glibc has the
 * repair of December 2026, see "Known limits" in README.md: there, this has to fail. */
#include "check.h"
#include "twotone.h"

#include <unistd.h>

int main(void)
{
    tt_event event;
    int ends[2];

    CHECK(tt_init(TT_API_1) == 0);
    CHECK(pipe(ends) == 0 && tt_watch(ends[0]) == 0);
    CHECK(tt_wait(&event, 0) == 0);
    close(ends[0]);
    close(ends[1]);
    CHECK(tt_wait(&event, 2000) == 1 && event.type == TT_EVENT_DESCRIPTOR);
    CHECK(tt_wait(&event, 0) == 0);
    tt_quit();
    return CHECK_RESULT();
}
