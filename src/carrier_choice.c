/* Which server to use: TT_BACKEND, or Wayland before X. And what both
 * carriers share. */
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

int tti_forced_scale(void)
{
    const char *text = getenv("TT_SCALE");

    if (text == NULL || text[0] < '1' || text[0] > '3' || text[1] != '\0')
        return 0;
    return text[0] - '0';
}

/* The numbers are from the X protocol, appendix A, "Keysym Encoding". */
int tti_key_from_keysym(uint32_t keysym)
{
    static const struct {
        uint32_t keysym;
        int key;
    } keys[] = {
        {0xFF08, TT_KEY_BACKSPACE}, {0xFF09, TT_KEY_TAB}, {0xFE20, TT_KEY_TAB},
        {0xFF0D, TT_KEY_ENTER}, {0xFF8D, TT_KEY_ENTER}, {0xFF1B, TT_KEY_ESCAPE},
        {0xFFFF, TT_KEY_DELETE}, {0xFF9F, TT_KEY_DELETE},
        {0xFF51, TT_KEY_LEFT}, {0xFF96, TT_KEY_LEFT},
        {0xFF52, TT_KEY_UP}, {0xFF97, TT_KEY_UP},
        {0xFF53, TT_KEY_RIGHT}, {0xFF98, TT_KEY_RIGHT},
        {0xFF54, TT_KEY_DOWN}, {0xFF99, TT_KEY_DOWN},
        {0xFF50, TT_KEY_HOME}, {0xFF95, TT_KEY_HOME},
        {0xFF57, TT_KEY_END}, {0xFF9C, TT_KEY_END},
        {0xFF55, TT_KEY_PAGE_UP}, {0xFF9A, TT_KEY_PAGE_UP},
        {0xFF56, TT_KEY_PAGE_DOWN}, {0xFF9B, TT_KEY_PAGE_DOWN},
        {0xFF63, TT_KEY_INSERT}, {0xFF9E, TT_KEY_INSERT}, {0xFF67, TT_KEY_MENU},
        {0x1008FF65, TT_KEY_MENU}, /* the same key on some systems */
        {0xFFBD, '='},
        /* Letters that had a number before Unicode keep it. These are the
         * Lithuanian ones. */
        {0x01A1, 0x104}, {0x01B1, 0x105}, {0x01C8, 0x10C}, {0x01E8, 0x10D},
        {0x01CA, 0x118}, {0x01EA, 0x119}, {0x03CC, 0x116}, {0x03EC, 0x117},
        {0x03C7, 0x12E}, {0x03E7, 0x12F}, {0x01A9, 0x160}, {0x01B9, 0x161},
        {0x03D9, 0x172}, {0x03F9, 0x173}, {0x03DE, 0x16A}, {0x03FE, 0x16B},
        {0x01AE, 0x17D}, {0x01BE, 0x17E},
    };

    if ((keysym >= 0x20 && keysym <= 0x7E) || (keysym >= 0xA0 && keysym <= 0xFF))
        return (int)keysym;
    if (keysym >= 0x01000100 && keysym <= 0x0110FFFF)
        return (int)(keysym - 0x01000000);
    if (keysym >= 0xFFAA && keysym <= 0xFFB9) /* number pad: * + , - . / 0 to 9 */
        return (int)(keysym - 0xFFAA) + '*';
    if (keysym >= 0xFFBE && keysym <= 0xFFC9)
        return TT_KEY_F1 + (int)(keysym - 0xFFBE);
    for (size_t i = 0; i < sizeof keys / sizeof *keys; i++)
        if (keys[i].keysym == keysym)
            return keys[i].key;
    return 0;
}
