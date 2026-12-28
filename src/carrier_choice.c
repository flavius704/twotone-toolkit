/* Which server to use: HANDOFF section 4, "Choosing at start". */
#include "carrier.h"
#include "twotone.h"

#include <stdlib.h>
#include <string.h>

const tti_carrier *tti_choose_carrier(int *error)
{
    const tti_carrier *carriers[2];
    int count = 0;
    const char *forced = getenv("TT_BACKEND");
    const char *wayland_display = getenv("WAYLAND_DISPLAY");

#ifdef TWOTONE_X
    carriers[count++] = &tti_carrier_x;
#endif
#ifdef TWOTONE_WAYLAND
    carriers[count++] = &tti_carrier_wayland;
#endif

    if (forced != NULL && forced[0] != '\0') {
        for (int i = 0; i < count; i++) {
            if (strcmp(carriers[i]->name, forced) == 0) {
                *error = carriers[i]->connect();
                return *error == 0 ? carriers[i] : NULL;
            }
        }
        *error = TT_ERROR_NOT_SUPPORTED;
        return NULL;
    }

    if (count == 2 && wayland_display != NULL && wayland_display[0] != '\0') {
        const tti_carrier *first = carriers[0];
        carriers[0] = carriers[1];
        carriers[1] = first;
    }
    *error = TT_ERROR_NO_SERVER;
    for (int i = 0; i < count; i++) {
        *error = carriers[i]->connect();
        if (*error == 0)
            return carriers[i];
    }
    return NULL;
}
