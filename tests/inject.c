/* Plays the user: sends real pointer and keyboard events into Sway, through
 * two Wayland protocols made for this. Reads commands from standard input:
 *
 *   move X Y          the pointer, in pixels of the 1280 x 800 screen
 *   down | up         the left button
 *   middle            the middle button, pressed and let go
 *   right             the same with the right one
 *   key NAME [ctrl] [alt] [shift]    press and release, xkb name of the key
 *   keydown NAME | keyup NAME
 *
 * Answers each line with "ok" once Sway has seen it. */
#include "virtual-keyboard-client.h"
#include "virtual-pointer-client.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>

static struct wl_display *display;
static struct wl_seat *seat;
static struct zwlr_virtual_pointer_manager_v1 *pointers;
static struct zwp_virtual_keyboard_manager_v1 *keyboards;
static struct zwlr_virtual_pointer_v1 *pointer;
static struct zwp_virtual_keyboard_v1 *keyboard;
static struct xkb_keymap *keymap;
static struct xkb_state *state;
/* The clock that servers use, too. */
static uint32_t milliseconds(void)
{
    struct timespec now;

    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint32_t)now.tv_sec * 1000u + (uint32_t)(now.tv_nsec / 1000000);
}

static void fail(const char *why)
{
    fprintf(stderr, "inject: %s\n", why);
    exit(1);
}

static void on_global(void *data, struct wl_registry *registry, uint32_t name,
                      const char *interface, uint32_t version)
{
    (void)data;
    (void)version;
    if (strcmp(interface, wl_seat_interface.name) == 0)
        seat = wl_registry_bind(registry, name, &wl_seat_interface, 1);
    else if (strcmp(interface, zwlr_virtual_pointer_manager_v1_interface.name) == 0)
        pointers =
            wl_registry_bind(registry, name, &zwlr_virtual_pointer_manager_v1_interface, 1);
    else if (strcmp(interface, zwp_virtual_keyboard_manager_v1_interface.name) == 0)
        keyboards =
            wl_registry_bind(registry, name, &zwp_virtual_keyboard_manager_v1_interface, 1);
}

static void on_remove(void *data, struct wl_registry *registry, uint32_t name)
{
    (void)data;
    (void)registry;
    (void)name;
}

static const struct wl_registry_listener listener = {on_global, on_remove};

static void send_keymap(void)
{
    struct xkb_context *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    /* Another layout comes from the variables that xkbcommon knows. */
    struct xkb_rule_names usual = {.layout = "us", .variant = "altgr-intl"};
    const struct xkb_rule_names *names = getenv("XKB_DEFAULT_LAYOUT") == NULL ? &usual : NULL;
    char name[] = "/tmp/twotone-keymap-XXXXXX";
    char *text;
    size_t size;
    int fd;

    keymap = xkb_keymap_new_from_names(context, names, XKB_KEYMAP_COMPILE_NO_FLAGS);
    if (keymap == NULL)
        fail("no keymap");
    state = xkb_state_new(keymap);
    text = xkb_keymap_get_as_string(keymap, XKB_KEYMAP_FORMAT_TEXT_V1);
    size = strlen(text) + 1;
    fd = mkstemp(name);
    if (fd < 0 || write(fd, text, size) != (ssize_t)size)
        fail("cannot write the keymap");
    unlink(name);
    zwp_virtual_keyboard_v1_keymap(keyboard, WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1, fd,
                                   (uint32_t)size);
    close(fd);
    free(text);
}

/* The key that gives this symbol. Its level is 1 with Shift, 2 with AltGr, 3 with
 * both. */
static uint32_t find_key(const char *name, int *found_level)
{
    xkb_keysym_t wanted = xkb_keysym_from_name(name, XKB_KEYSYM_NO_FLAGS);

    for (int level = 0; level < 4; level++) {
        for (xkb_keycode_t code = xkb_keymap_min_keycode(keymap);
             code <= xkb_keymap_max_keycode(keymap); code++) {
            const xkb_keysym_t *symbols;
            if (xkb_keymap_key_get_syms_by_level(keymap, code, 0, (xkb_level_index_t)level,
                                                 &symbols) == 1 &&
                symbols[0] == wanted) {
                *found_level = level;
                return code - 8;
            }
        }
    }
    fail(name);
    return 0;
}

static void press(uint32_t code, int down)
{
    zwp_virtual_keyboard_v1_key(keyboard, milliseconds(), code, down ? 1 : 0);
    xkb_state_update_key(state, code + 8, down ? XKB_KEY_DOWN : XKB_KEY_UP);
    zwp_virtual_keyboard_v1_modifiers(keyboard,
                                      xkb_state_serialize_mods(state, XKB_STATE_MODS_DEPRESSED),
                                      xkb_state_serialize_mods(state, XKB_STATE_MODS_LATCHED),
                                      xkb_state_serialize_mods(state, XKB_STATE_MODS_LOCKED), 0);
}

static void press_with_modifiers(const char *name, char *modifiers)
{
    static const char *const words[] = {"ctrl", "alt", "shift", "level3"};
    static const char *const keys[] = {"Control_L", "Alt_L", "Shift_L", "ISO_Level3_Shift"};
    int held[4];
    int level = 0;
    uint32_t code = find_key(name, &level);
    int unused;
    /* The numbers of the number pad need Num Lock, not Shift. */
    int number = level == 1 && strncmp(name, "KP_", 3) == 0;

    if (number) {
        level = 0;
        press(find_key("Num_Lock", &unused), 1);
        press(find_key("Num_Lock", &unused), 0);
    }
    for (int i = 0; i < 4; i++) {
        held[i] = strstr(modifiers, words[i]) != NULL || (i == 2 && (level & 1)) ||
                  (i == 3 && (level & 2));
        if (held[i])
            press(find_key(keys[i], &unused), 1);
    }
    press(code, 1);
    press(code, 0);
    for (int i = 3; i >= 0; i--)
        if (held[i])
            press(find_key(keys[i], &unused), 0);
    if (number) {
        press(find_key("Num_Lock", &unused), 1);
        press(find_key("Num_Lock", &unused), 0);
    }
}

static void obey(char *line)
{
    char name[64] = "";
    int x;
    int y;
    int length = 0;
    int unused;

    if (sscanf(line, "move %d %d", &x, &y) == 2) {
        zwlr_virtual_pointer_v1_motion_absolute(pointer, milliseconds(), (uint32_t)x, (uint32_t)y,
                                                1280, 800);
        zwlr_virtual_pointer_v1_frame(pointer);
    } else if (strcmp(line, "down\n") == 0 || strcmp(line, "up\n") == 0) {
        zwlr_virtual_pointer_v1_button(pointer, milliseconds(), 0x110, line[0] == 'd' ? 1 : 0);
        zwlr_virtual_pointer_v1_frame(pointer);
    } else if (strcmp(line, "middle\n") == 0) {
        for (uint32_t down = 2; down-- > 0;) {
            zwlr_virtual_pointer_v1_button(pointer, milliseconds(), 0x112, down);
            zwlr_virtual_pointer_v1_frame(pointer);
        }
    } else if (strcmp(line, "right\n") == 0) {
        for (uint32_t down = 2; down-- > 0;) {
            zwlr_virtual_pointer_v1_button(pointer, milliseconds(), 0x111, down);
            zwlr_virtual_pointer_v1_frame(pointer);
        }
    } else if (sscanf(line, "wheel %d", &y) == 1) { /* steps, down is positive */
        zwlr_virtual_pointer_v1_axis_source(pointer, WL_POINTER_AXIS_SOURCE_WHEEL);
        zwlr_virtual_pointer_v1_axis_discrete(pointer, milliseconds(), 0,
                                              wl_fixed_from_int(15 * y), y);
        zwlr_virtual_pointer_v1_frame(pointer);
    } else if (sscanf(line, "keydown %63s", name) == 1) {
        press(find_key(name, &unused), 1);
    } else if (sscanf(line, "keyup %63s", name) == 1) {
        press(find_key(name, &unused), 0);
    } else if (sscanf(line, "key %63s%n", name, &length) == 1) {
        press_with_modifiers(name, line + length);
    } else {
        fail(line);
    }
}

int main(void)
{
    char line[200];
    const char *name = getenv("TEST_WAYLAND");

    display = wl_display_connect(name);
    if (display == NULL)
        fail("no server");
    wl_registry_add_listener(wl_display_get_registry(display), &listener, NULL);
    wl_display_roundtrip(display);
    if (seat == NULL || pointers == NULL || keyboards == NULL)
        fail("the server does not know the test protocols");
    pointer = zwlr_virtual_pointer_manager_v1_create_virtual_pointer(pointers, seat);
    keyboard = zwp_virtual_keyboard_manager_v1_create_virtual_keyboard(keyboards, seat);
    send_keymap();
    wl_display_roundtrip(display);
    puts("ok");
    fflush(stdout);
    while (fgets(line, sizeof line, stdin) != NULL) {
        obey(line);
        if (wl_display_roundtrip(display) < 0)
            fail("the server went away");
        puts("ok");
        fflush(stdout);
    }
    return 0;
}
