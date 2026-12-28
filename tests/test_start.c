/* Starting and stopping without a server, and the error texts. */
#include "check.h"
#include "twotone.h"

#include <stdlib.h>
#include <string.h>

int main(void)
{
    unsetenv("DISPLAY");
    unsetenv("WAYLAND_SOCKET");
    setenv("WAYLAND_DISPLAY", "twotone-no-such-server", 1);
    unsetenv("TT_BACKEND");

    CHECK(tt_init(0) == TT_ERROR_VERSION);
    CHECK(tt_init(99) == TT_ERROR_VERSION);
    CHECK(tt_init(TT_API_1) == TT_ERROR_NO_SERVER);
    setenv("TT_BACKEND", "nonsense", 1);
    CHECK(tt_init(TT_API_1) == TT_ERROR_NOT_SUPPORTED);
    tt_quit();
    tt_quit();

    for (int error = -10; error <= 0; error++) {
        CHECK(tt_error_text(error) != NULL);
        CHECK(strcmp(tt_error_text(error), "Unknown error") != 0);
    }
    CHECK(strcmp(tt_error_text(-9999), "Unknown error") == 0);
    return CHECK_RESULT();
}
