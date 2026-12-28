/* The Wayland carrier. The only file that knows Wayland.
 *
 * Three kinds of numbers meet here. Logical units are those of the toolkit.
 * Surface units are those of Wayland. Pixels are those of our pictures. One
 * surface unit is `density` pixels, one logical unit is `scale` pixels. The two
 * are the same unless TT_SCALE says otherwise. */
#include "carrier.h"
#include "twotone.h"

#include "xdg-decoration-client.h"
#include "xdg-shell-client.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>

enum { OUTPUTS_MOST = 16, BUTTON_LEFT = 0x110 }; /* the number from the evdev protocol */

typedef struct {
    struct wl_buffer *buffer;
    uint32_t *pixels;
    size_t size;
    int width, height;
    int busy;       /* the server reads it */
    tti_rect stale; /* differs from our picture, pixels */
} wayland_buffer;

typedef struct {
    struct wl_surface *surface; /* NULL: not open */
    struct xdg_surface *xdg_surface;
    struct xdg_toplevel *toplevel;
    struct xdg_popup *popup;
    int popup_ended; /* the server closed it */
    struct zxdg_toplevel_decoration_v1 *decoration;
    int kind, one_size;
    int first_width, first_height; /* it opens with this size, if we may decide */
    int width, height;               /* surface units */
    int offered_width, offered_height; /* by the configure event that is under way */
    int free_width, free_height;     /* the last size that was not fixed, surface units */
    int least_width, least_height;   /* logical units */
    int sent_width, sent_height;     /* of the last picture sent, pixels */
    int fixed;                       /* maximised or tiled: the server decides the size */
    int configured;
    int density;
    unsigned outputs; /* a bit for each output that shows the window */
    wayland_buffer buffers[2];
} wayland_window;

static struct wl_display *display;
static struct wl_registry *registry;
static struct wl_compositor *compositor;
static struct wl_shm *shm;
static struct xdg_wm_base *shell;
static struct zxdg_decoration_manager_v1 *decorations;
static struct wl_seat *seat;
static uint32_t seat_name;
static struct wl_pointer *pointer;
static struct wl_keyboard *keyboard;
static struct wl_touch *touch;

static struct {
    struct wl_output *output;
    uint32_t name;
    int density;
} outputs[OUTPUTS_MOST];

static wayland_window windows[TTI_WINDOWS_MOST];

static int pointer_window = -1;
static int pointer_x, pointer_y; /* pixels */
static int keyboard_window = -1;
static int keyboard_lost; /* since the last press */
static struct wl_callback *keyboard_check;
static int menu_unsent; /* the server cannot know of any menu yet */
static int menu_replaced; /* since the last flush we closed one that was open there */
static int touch_window = -1;
static int32_t touch_id;
static uint32_t press_serial; /* of the last click or key: menus and drags need it */
static uint32_t enter_serial;

/* A click can open a menu in a window without the keyboard: then nothing was
 * lost. But a menu that only takes the place of another one has no press of its
 * own, and must not make us forget. */
static void note_press(uint32_t serial)
{
    press_serial = serial;
    keyboard_lost = 0;
}

static struct wl_surface *cursor;
static wayland_buffer cursor_buffer;

static struct xkb_context *xkb;
static struct xkb_keymap *keymap;
static struct xkb_state *key_state;

static int greater(int a, int b) { return a > b ? a : b; }
static int lesser(int a, int b) { return a < b ? a : b; }

static int find_window(struct wl_surface *surface)
{
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (surface != NULL && windows[i].surface == surface)
            return i;
    return -1;
}

static int scale_of(const wayland_window *w)
{
    int forced = tti_forced_scale();

    return forced != 0 ? forced : lesser(3, w->density);
}

/* Logical to surface units, rounded up. */
static int surface_units(const wayland_window *w, int units)
{
    return (units * scale_of(w) + w->density - 1) / w->density;
}

/* ---- Memory that is shared with the server ---- */

/* The server wants blue, green, red and alpha, in this order in memory,
 * whatever the byte order of the machine is. */
static uint32_t pixel(int colour, int alpha)
{
    unsigned char bytes[4];
    uint32_t value;

    memset(bytes, colour, 3);
    bytes[3] = (unsigned char)alpha;
    memcpy(&value, bytes, sizeof value);
    return value;
}

/* Fills the file with zeros. ftruncate() alone would only promise the memory:
 * if there is none left, the program would crash when it draws. */
static int reserve(int fd, size_t size)
{
    static const char zeros[16384];

    while (size > 0) {
        ssize_t written = write(fd, zeros, size < sizeof zeros ? size : sizeof zeros);
        if (written > 0)
            size -= (size_t)written;
        else if (written == 0 || errno != EINTR)
            return -1;
    }
    return 0;
}

/* shm_open() exists on Linux and on all the BSDs. The name is removed at once,
 * so nothing is left behind when the program crashes. */
static int shared_memory(size_t size)
{
    static unsigned number;
    char name[64];

    for (int i = 0; i < 100; i++) {
        struct timespec now;
        int fd;
        clock_gettime(CLOCK_REALTIME, &now);
        snprintf(name, sizeof name, "/twotone-%ld-%u-%ld", (long)getpid(), number++, now.tv_nsec);
        fd = shm_open(name, O_RDWR | O_CREAT | O_EXCL, 0600);
        if (fd < 0) {
            if (errno == EEXIST)
                continue;
            return -1;
        }
        shm_unlink(name);
        if (reserve(fd, size) != 0) {
            close(fd);
            return -1;
        }
        return fd;
    }
    return -1;
}

static void buffer_released(void *data, struct wl_buffer *released)
{
    wayland_buffer *buffer = data;

    (void)released;
    buffer->busy = 0;
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (buffer == &windows[i].buffers[0] || buffer == &windows[i].buffers[1])
            tti_window_ready(i);
}

static const struct wl_buffer_listener buffer_listener = {buffer_released};

static void buffer_free(wayland_buffer *buffer)
{
    if (buffer->buffer != NULL)
        wl_buffer_destroy(buffer->buffer);
    if (buffer->pixels != NULL)
        munmap(buffer->pixels, buffer->size);
    memset(buffer, 0, sizeof *buffer);
}

static int buffer_make(wayland_buffer *buffer, int width, int height, uint32_t format)
{
    struct wl_shm_pool *pool;
    void *memory;
    size_t size;
    int fd;

    /* The protocol counts bytes in 32 bits. */
    if (width > INT32_MAX / 4 / height)
        return TT_ERROR_MEMORY;
    size = (size_t)width * 4 * (size_t)height;
    fd = shared_memory(size);
    if (fd < 0)
        return TT_ERROR_MEMORY;
    memory = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (memory == MAP_FAILED) {
        close(fd);
        return TT_ERROR_MEMORY;
    }
    pool = wl_shm_create_pool(shm, fd, (int32_t)size);
    buffer->buffer = wl_shm_pool_create_buffer(pool, 0, width, height, width * 4, format);
    wl_shm_pool_destroy(pool);
    close(fd);
    buffer->pixels = memory;
    buffer->size = size;
    buffer->width = width;
    buffer->height = height;
    buffer->stale = (tti_rect){0, 0, width, height};
    wl_buffer_add_listener(buffer->buffer, &buffer_listener, buffer);
    return 0;
}

/* ---- The pointer's own picture ---- */

/* Wayland asks every program to draw the arrow. This one is ours. '#' is ink,
 * '.' is paper, the rest is transparent. */
static const char *const arrow[] = {
    "#           ", "##          ", "#.#         ", "#..#        ", "#...#       ",
    "#....#      ", "#.....#     ", "#......#    ", "#.......#   ", "#........#  ",
    "#.........# ", "#......#####", "#...#..#    ", "#..# #..#   ", "#.#  #..#   ",
    "##    #..#  ", "      #..#  ", "       ##   ",
};
enum { ARROW_WIDTH = 12, ARROW_HEIGHT = 18 };

static void show_arrow(const wayland_window *w)
{
    int scale = scale_of(w);
    /* The size has to be a multiple of the density. */
    int width = surface_units(w, ARROW_WIDTH) * w->density;
    int height = surface_units(w, ARROW_HEIGHT) * w->density;

    if (cursor == NULL)
        cursor = wl_compositor_create_surface(compositor);
    if (cursor_buffer.width != width || cursor_buffer.height != height) {
        buffer_free(&cursor_buffer);
        if (buffer_make(&cursor_buffer, width, height, WL_SHM_FORMAT_ARGB8888) != 0)
            return;
        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                int row = y / scale;
                int column = x / scale;
                char dot = row < ARROW_HEIGHT && column < ARROW_WIDTH ? arrow[row][column] : ' ';
                cursor_buffer.pixels[y * width + x] =
                    dot == '#' ? pixel(0, 255) : dot == '.' ? pixel(255, 255) : pixel(0, 0);
            }
        }
    }
    wl_surface_set_buffer_scale(cursor, w->density);
    wl_surface_attach(cursor, cursor_buffer.buffer, 0, 0);
    wl_surface_damage(cursor, 0, 0, width, height);
    wl_surface_commit(cursor);
    wl_pointer_set_cursor(pointer, enter_serial, cursor, 0, 0);
}

/* ---- Pointer and touch ---- */

static int to_pixels(int window, wl_fixed_t position)
{
    int units = greater(-TTI_PICTURE_SIDE_MOST,
                        lesser(TTI_PICTURE_SIDE_MOST, wl_fixed_to_int(position)));

    return units * windows[window].density;
}

static void pointer_enter(void *data, struct wl_pointer *which, uint32_t serial,
                          struct wl_surface *surface, wl_fixed_t x, wl_fixed_t y)
{
    (void)data;
    (void)which;
    enter_serial = serial;
    pointer_window = find_window(surface);
    if (pointer_window < 0)
        return;
    show_arrow(&windows[pointer_window]);
    pointer_x = to_pixels(pointer_window, x);
    pointer_y = to_pixels(pointer_window, y);
    tti_pointer(pointer_window, TTI_MOVE, pointer_x, pointer_y, 0);
}

static void pointer_leave(void *data, struct wl_pointer *which, uint32_t serial,
                          struct wl_surface *surface)
{
    int window = pointer_window;

    (void)data;
    (void)which;
    (void)serial;
    (void)surface;
    pointer_window = -1;
    if (window >= 0)
        tti_pointer(window, TTI_LEAVE, pointer_x, pointer_y, 0);
}

static void pointer_motion(void *data, struct wl_pointer *which, uint32_t time, wl_fixed_t x,
                           wl_fixed_t y)
{
    (void)data;
    (void)which;
    if (pointer_window < 0)
        return;
    pointer_x = to_pixels(pointer_window, x);
    pointer_y = to_pixels(pointer_window, y);
    tti_pointer(pointer_window, TTI_MOVE, pointer_x, pointer_y, time);
}

static void pointer_button(void *data, struct wl_pointer *which, uint32_t serial, uint32_t time,
                           uint32_t button, uint32_t state)
{
    int pressed = state == WL_POINTER_BUTTON_STATE_PRESSED;

    (void)data;
    (void)which;
    if (pointer_window < 0 || button != BUTTON_LEFT)
        return;
    if (pressed)
        note_press(serial);
    tti_pointer(pointer_window, pressed ? TTI_PRESS : TTI_RELEASE, pointer_x, pointer_y, time);
}

static void pointer_axis(void *data, struct wl_pointer *which, uint32_t time, uint32_t axis,
                         wl_fixed_t value)
{
    /* One step of a wheel is 15 on most servers, two fingers send less. What is
     * too little to scroll is kept for the next time. */
    static wl_fixed_t rest;
    wl_fixed_t most = wl_fixed_from_int(1000);
    int down;

    (void)data;
    (void)which;
    if (axis != WL_POINTER_AXIS_VERTICAL_SCROLL || pointer_window < 0)
        return;
    rest += greater(-most, lesser(most, value)) * (TTI_WHEEL_STEP / 15);
    down = wl_fixed_to_int(rest);
    rest -= wl_fixed_from_int(down);
    if (down != 0)
        tti_wheel(pointer_window, pointer_x, pointer_y, down, time);
}

static void pointer_frame(void *data, struct wl_pointer *which)
{
    (void)data;
    (void)which;
}

static void pointer_axis_source(void *data, struct wl_pointer *which, uint32_t source)
{
    (void)data;
    (void)which;
    (void)source;
}

static void pointer_axis_stop(void *data, struct wl_pointer *which, uint32_t time, uint32_t axis)
{
    (void)data;
    (void)which;
    (void)time;
    (void)axis;
}

static void pointer_axis_discrete(void *data, struct wl_pointer *which, uint32_t axis,
                                  int32_t steps)
{
    (void)data;
    (void)which;
    (void)axis;
    (void)steps;
}

static const struct wl_pointer_listener pointer_listener = {
    .enter = pointer_enter,
    .leave = pointer_leave,
    .motion = pointer_motion,
    .button = pointer_button,
    .axis = pointer_axis,
    .frame = pointer_frame,
    .axis_source = pointer_axis_source,
    .axis_stop = pointer_axis_stop,
    .axis_discrete = pointer_axis_discrete,
};

/* One finger works like the pointer. Others are ignored. */

static void touch_down(void *data, struct wl_touch *which, uint32_t serial, uint32_t time,
                       struct wl_surface *surface, int32_t id, wl_fixed_t x, wl_fixed_t y)
{
    (void)data;
    (void)which;
    if (touch_window >= 0)
        return;
    touch_window = find_window(surface);
    if (touch_window < 0)
        return;
    touch_id = id;
    note_press(serial);
    pointer_x = to_pixels(touch_window, x);
    pointer_y = to_pixels(touch_window, y);
    tti_pointer(touch_window, TTI_PRESS, pointer_x, pointer_y, time);
}

static void touch_up(void *data, struct wl_touch *which, uint32_t serial, uint32_t time,
                     int32_t id)
{
    int window = touch_window;

    (void)data;
    (void)which;
    (void)serial;
    if (window < 0 || id != touch_id)
        return;
    touch_window = -1;
    tti_pointer(window, TTI_RELEASE, pointer_x, pointer_y, time);
}

static void touch_motion(void *data, struct wl_touch *which, uint32_t time, int32_t id,
                         wl_fixed_t x, wl_fixed_t y)
{
    (void)data;
    (void)which;
    if (touch_window < 0 || id != touch_id)
        return;
    pointer_x = to_pixels(touch_window, x);
    pointer_y = to_pixels(touch_window, y);
    tti_pointer(touch_window, TTI_MOVE, pointer_x, pointer_y, time);
}

static void touch_frame(void *data, struct wl_touch *which)
{
    (void)data;
    (void)which;
}

static void touch_cancel(void *data, struct wl_touch *which)
{
    int window = touch_window;

    (void)data;
    (void)which;
    touch_window = -1;
    if (window >= 0)
        tti_pointer(window, TTI_LEAVE, pointer_x, pointer_y, 0);
}

static const struct wl_touch_listener touch_listener = {
    .down = touch_down,
    .up = touch_up,
    .motion = touch_motion,
    .frame = touch_frame,
    .cancel = touch_cancel,
};

/* ---- Keyboard ---- */

static void keyboard_keymap(void *data, struct wl_keyboard *which, uint32_t format, int32_t fd,
                            uint32_t size)
{
    struct xkb_keymap *new_map = NULL;
    struct xkb_state *new_state;
    struct stat file;
    char *text;

    (void)data;
    (void)which;
    /* Reading past the end of the file would crash. */
    if (format == WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1 && size > 0 && fstat(fd, &file) == 0 &&
        file.st_size >= 0 && (uint64_t)file.st_size >= size) {
        text = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
        if (text != MAP_FAILED) {
            new_map = xkb_keymap_new_from_buffer(xkb, text, strnlen(text, size),
                                                 XKB_KEYMAP_FORMAT_TEXT_V1,
                                                 XKB_KEYMAP_COMPILE_NO_FLAGS);
            munmap(text, size);
        }
    }
    close(fd);
    if (new_map == NULL)
        return;
    new_state = xkb_state_new(new_map);
    if (new_state == NULL) {
        xkb_keymap_unref(new_map);
        return;
    }
    xkb_state_unref(key_state);
    xkb_keymap_unref(keymap);
    key_state = new_state;
    keymap = new_map;
}

static void dismiss_menus(void)
{
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (windows[i].popup != NULL)
            tti_window_dismissed(i);
}

static void keyboard_checked(void *data, struct wl_callback *callback, uint32_t number)
{
    (void)data;
    (void)number;
    wl_callback_destroy(callback);
    keyboard_check = NULL;
    if (keyboard_lost)
        dismiss_menus();
}

static const struct wl_callback_listener keyboard_check_listener = {keyboard_checked};

/* A menu takes the keyboard. If our window had lost it before the server heard
 * of the menu, the server does not close the menu, and Sway never gives the
 * keyboard back, even when the user returns. So we close the menu ourselves.
 * But a server may also take the keyboard from the window in order to give it
 * to the menu, at the latest when the menu is seen. So we wait until the server
 * has handled the first picture of the menu, and look again. */
static void check_keyboard(void)
{
    if (!keyboard_lost || keyboard_check != NULL)
        return;
    for (int i = 0; i < TTI_WINDOWS_MOST; i++) {
        if (windows[i].popup == NULL || windows[i].sent_width == 0)
            continue;
        keyboard_check = wl_display_sync(display);
        if (keyboard_check != NULL)
            wl_callback_add_listener(keyboard_check, &keyboard_check_listener, NULL);
        return;
    }
}

static void keyboard_enter(void *data, struct wl_keyboard *which, uint32_t serial,
                           struct wl_surface *surface, struct wl_array *keys)
{
    (void)data;
    (void)which;
    (void)serial;
    (void)keys;
    keyboard_window = find_window(surface);
    keyboard_lost = 0;
}

static void keyboard_leave(void *data, struct wl_keyboard *which, uint32_t serial,
                           struct wl_surface *surface)
{
    int window = keyboard_window;

    (void)data;
    (void)which;
    (void)serial;
    (void)surface;
    keyboard_window = -1;
    keyboard_lost = 1;
    if (window >= 0)
        tti_keyboard_left(window);
    /* The server did not do this for a menu that it does not know. And it must not
     * wait: if the user returns while the menu is open, it is too late. But if the
     * menu took the place of one that was open there, the server may have moved the
     * keyboard into that one, and then nothing is lost. */
    if (menu_unsent)
        dismiss_menus();
    else
        check_keyboard();
}

static int modifier(const char *name, int value)
{
    return xkb_state_mod_name_is_active(key_state, name, XKB_STATE_MODS_EFFECTIVE) > 0 ? value : 0;
}

static void keyboard_key(void *data, struct wl_keyboard *which, uint32_t serial, uint32_t time,
                         uint32_t code, uint32_t state)
{
    xkb_keysym_t keysym;
    int modifiers;
    int key;

    (void)data;
    (void)which;
    if (keyboard_window < 0 || key_state == NULL)
        return;
    if (state == WL_KEYBOARD_KEY_STATE_PRESSED)
        note_press(serial);
    keysym = xkb_state_key_get_one_sym(key_state, code + 8); /* 8 is a rule of xkb */
    modifiers = modifier(XKB_MOD_NAME_SHIFT, TT_SHIFT) + modifier(XKB_MOD_NAME_CTRL, TT_CTRL) +
                modifier(XKB_MOD_NAME_ALT, TT_ALT);
    key = keysym == XKB_KEY_Alt_L ? TTI_KEY_ALT : tti_key_from_keysym(keysym);
    if (key == 0)
        key = (int)xkb_keysym_to_utf32(keysym);
    tti_key(keyboard_window, state == WL_KEYBOARD_KEY_STATE_PRESSED, (int)(code & 0xFFFF), key,
            modifiers, time);
}

static void keyboard_modifiers(void *data, struct wl_keyboard *which, uint32_t serial,
                               uint32_t depressed, uint32_t latched, uint32_t locked,
                               uint32_t group)
{
    (void)data;
    (void)which;
    (void)serial;
    if (key_state != NULL)
        xkb_state_update_mask(key_state, depressed, latched, locked, 0, 0, group);
}

static void keyboard_repeat_info(void *data, struct wl_keyboard *which, int32_t rate,
                                 int32_t delay)
{
    (void)data;
    (void)which;
    (void)rate;
    (void)delay;
}

static const struct wl_keyboard_listener keyboard_listener = {
    .keymap = keyboard_keymap,
    .enter = keyboard_enter,
    .leave = keyboard_leave,
    .key = keyboard_key,
    .modifiers = keyboard_modifiers,
    .repeat_info = keyboard_repeat_info,
};

/* ---- The seat: which of these devices there are ---- */

static void drop_devices(uint32_t kept)
{
    if (pointer != NULL && !(kept & WL_SEAT_CAPABILITY_POINTER)) {
        pointer_leave(NULL, pointer, 0, NULL);
        wl_pointer_release(pointer);
        pointer = NULL;
    }
    if (keyboard != NULL && !(kept & WL_SEAT_CAPABILITY_KEYBOARD)) {
        keyboard_leave(NULL, keyboard, 0, NULL);
        wl_keyboard_release(keyboard);
        keyboard = NULL;
    }
    if (touch != NULL && !(kept & WL_SEAT_CAPABILITY_TOUCH)) {
        touch_cancel(NULL, touch);
        wl_touch_release(touch);
        touch = NULL;
    }
}

static void seat_capabilities(void *data, struct wl_seat *which, uint32_t capabilities)
{
    (void)data;
    drop_devices(capabilities);
    if (pointer == NULL && (capabilities & WL_SEAT_CAPABILITY_POINTER)) {
        pointer = wl_seat_get_pointer(which);
        wl_pointer_add_listener(pointer, &pointer_listener, NULL);
    }
    if (keyboard == NULL && (capabilities & WL_SEAT_CAPABILITY_KEYBOARD)) {
        keyboard = wl_seat_get_keyboard(which);
        wl_keyboard_add_listener(keyboard, &keyboard_listener, NULL);
    }
    if (touch == NULL && (capabilities & WL_SEAT_CAPABILITY_TOUCH)) {
        touch = wl_seat_get_touch(which);
        wl_touch_add_listener(touch, &touch_listener, NULL);
    }
}

static void seat_name_event(void *data, struct wl_seat *which, const char *name)
{
    (void)data;
    (void)which;
    (void)name;
}

static const struct wl_seat_listener seat_listener = {seat_capabilities, seat_name_event};

/* ---- Outputs and their density ---- */

static void report_size(int window)
{
    wayland_window *w = &windows[window];
    int width = w->width * w->density;
    int height = w->height * w->density;

    if (!w->configured)
        return;
    tti_window_resized(window, width, height, scale_of(w));
    /* Send all of it, even if the pixels stay the same: the server has to hear
     * of the new size or density. */
    tti_window_exposed(window, (tti_rect){0, 0, width, height});
}

static void send_limits(const wayland_window *w)
{
    int width = surface_units(w, w->least_width);
    int height = surface_units(w, w->least_height);

    if (w->toplevel == NULL)
        return;
    xdg_toplevel_set_min_size(w->toplevel, width, height);
    if (w->one_size)
        xdg_toplevel_set_max_size(w->toplevel, width, height);
}

/* The same size in logical units, after the density changed. Only a forced
 * scale makes a difference: otherwise surface units mean the same everywhere. */
static int converted(const wayland_window *w, int units, int old_density)
{
    return surface_units(w, units * old_density / scale_of(w));
}

/* A window is as fine as the finest output that shows it. */
static void update_density(int window)
{
    wayland_window *w = &windows[window];
    int before = w->density;
    int density = 1;

    if (w->outputs == 0)
        return; /* not shown anywhere: keep the last one */
    for (int i = 0; i < OUTPUTS_MOST; i++)
        if (outputs[i].output != NULL && (w->outputs >> i & 1))
            density = greater(density, outputs[i].density);
    if (density == w->density)
        return;
    w->density = density;
    if (tti_forced_scale() != 0) {
        w->free_width = converted(w, w->free_width, before);
        w->free_height = converted(w, w->free_height, before);
        if (!w->fixed) {
            w->width = w->free_width;
            w->height = w->free_height;
        }
    }
    send_limits(w);
    report_size(window);
}

static void output_geometry(void *data, struct wl_output *output, int32_t x, int32_t y,
                            int32_t width, int32_t height, int32_t subpixel, const char *make,
                            const char *model, int32_t transform)
{
    (void)data;
    (void)output;
    (void)x;
    (void)y;
    (void)width;
    (void)height;
    (void)subpixel;
    (void)make;
    (void)model;
    (void)transform;
}

static void output_mode(void *data, struct wl_output *output, uint32_t flags, int32_t width,
                        int32_t height, int32_t refresh)
{
    (void)data;
    (void)output;
    (void)flags;
    (void)width;
    (void)height;
    (void)refresh;
}

static void output_done(void *data, struct wl_output *output)
{
    (void)data;
    (void)output;
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (windows[i].surface != NULL)
            update_density(i);
}

static void output_scale(void *data, struct wl_output *output, int32_t density)
{
    (void)data;
    for (int i = 0; i < OUTPUTS_MOST; i++)
        if (outputs[i].output == output)
            outputs[i].density = greater(1, lesser(8, density));
}

static const struct wl_output_listener output_listener = {
    .geometry = output_geometry,
    .mode = output_mode,
    .done = output_done,
    .scale = output_scale,
};

static void add_output(uint32_t name)
{
    for (int i = 0; i < OUTPUTS_MOST; i++) {
        if (outputs[i].output == NULL) {
            outputs[i].output = wl_registry_bind(registry, name, &wl_output_interface, 2);
            outputs[i].name = name;
            outputs[i].density = 1;
            wl_output_add_listener(outputs[i].output, &output_listener, NULL);
            return;
        }
    }
}

static void surface_enter(void *data, struct wl_surface *surface, struct wl_output *output)
{
    int window = find_window(surface);

    (void)data;
    for (int i = 0; i < OUTPUTS_MOST && window >= 0; i++)
        if (output != NULL && outputs[i].output == output)
            windows[window].outputs |= 1u << i;
    if (window >= 0)
        update_density(window);
}

static void surface_leave(void *data, struct wl_surface *surface, struct wl_output *output)
{
    int window = find_window(surface);

    (void)data;
    for (int i = 0; i < OUTPUTS_MOST && window >= 0; i++)
        if (output != NULL && outputs[i].output == output)
            windows[window].outputs &= ~(1u << i);
    if (window >= 0)
        update_density(window);
}

static const struct wl_surface_listener surface_listener = {
    .enter = surface_enter,
    .leave = surface_leave,
};

/* ---- Windows ---- */

static void shell_ping(void *data, struct xdg_wm_base *which, uint32_t serial)
{
    (void)data;
    xdg_wm_base_pong(which, serial);
}

static const struct xdg_wm_base_listener shell_listener = {shell_ping};

static void toplevel_configure(void *data, struct xdg_toplevel *toplevel, int32_t width,
                               int32_t height, struct wl_array *states)
{
    wayland_window *w = data;
    const char *state = states->data;

    (void)toplevel;
    w->offered_width = width;
    w->offered_height = height;
    w->fixed = 0;
    for (size_t at = 0; at + sizeof(uint32_t) <= states->size; at += sizeof(uint32_t)) {
        uint32_t value;
        memcpy(&value, state + at, sizeof value);
        if (value == XDG_TOPLEVEL_STATE_MAXIMIZED || value == XDG_TOPLEVEL_STATE_FULLSCREEN ||
            (value >= XDG_TOPLEVEL_STATE_TILED_LEFT && value <= XDG_TOPLEVEL_STATE_TILED_BOTTOM))
            w->fixed = 1;
    }
}

static void toplevel_close(void *data, struct xdg_toplevel *toplevel)
{
    (void)toplevel;
    tti_window_close_wanted((int)((wayland_window *)data - windows));
}

static const struct xdg_toplevel_listener toplevel_listener = {
    .configure = toplevel_configure,
    .close = toplevel_close,
};

static void popup_configure(void *data, struct xdg_popup *popup, int32_t x, int32_t y,
                            int32_t width, int32_t height)
{
    wayland_window *w = data;

    (void)popup;
    w->offered_width = width;
    w->offered_height = height;
    tti_window_placed((int)(w - windows), x * w->density, y * w->density);
}

static void popup_done(void *data, struct xdg_popup *popup)
{
    wayland_window *w = data;

    (void)popup;
    w->popup_ended = 1;
    tti_window_dismissed((int)(w - windows));
}

static const struct xdg_popup_listener popup_listener = {
    .configure = popup_configure,
    .popup_done = popup_done,
};

static void decoration_configure(void *data, struct zxdg_toplevel_decoration_v1 *decoration,
                                 uint32_t mode)
{
    (void)decoration;
    tti_window_own_title((int)((wayland_window *)data - windows),
                         mode != ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
}

static const struct zxdg_toplevel_decoration_v1_listener decoration_listener = {
    decoration_configure};

/* 0 means that we may decide. A size that no picture can have is not better. */
static int is_usable(const wayland_window *w, int width, int height)
{
    int most = TTI_PICTURE_SIDE_MOST / w->density;

    return width > 0 && height > 0 && width <= most && height <= most &&
           width * w->density <= INT32_MAX / 4 / (height * w->density);
}

/* The end of a series of configure events: now the new size counts. */
static void surface_configure(void *data, struct xdg_surface *xdg_surface, uint32_t serial)
{
    wayland_window *w = data;
    int window = (int)(w - windows);
    int width = w->offered_width;
    int height = w->offered_height;
    int first = !w->configured;

    xdg_surface_ack_configure(xdg_surface, serial);
    if (first) {
        w->free_width = surface_units(w, greater(w->first_width, w->least_width));
        w->free_height = surface_units(w, greater(w->first_height, w->least_height));
    }
    if (width <= 0)
        width = w->free_width;
    if (height <= 0)
        height = w->free_height;
    if (!is_usable(w, width, height)) {
        width = first ? w->free_width : w->width;
        height = first ? w->free_height : w->height;
    }
    if (!w->fixed) {
        w->free_width = width;
        w->free_height = height;
    }
    if (!first && width == w->width && height == w->height) {
        /* The answer only counts with a commit. If the picture of this size was
         * not sent yet, it brings the commit. The old one would be wrong. */
        if (w->sent_width == width * w->density && w->sent_height == height * w->density)
            wl_surface_commit(w->surface);
        return;
    }
    w->width = width;
    w->height = height;
    w->configured = 1;
    report_size(window);
}

static const struct xdg_surface_listener xdg_surface_listener = {surface_configure};

static void wayland_set_title(int window, const char *title)
{
    xdg_toplevel_set_title(windows[window].toplevel, title);
}

static void wayland_set_least(int window, int width, int height)
{
    wayland_window *w = &windows[window];

    w->least_width = width;
    w->least_height = height;
    send_limits(w);
    if (!w->configured)
        return;
    w->free_width = greater(w->free_width, surface_units(w, width));
    w->free_height = greater(w->free_height, surface_units(w, height));
    if (!w->fixed && (w->width < w->free_width || w->height < w->free_height)) {
        w->width = w->free_width;
        w->height = w->free_height;
        report_size(window);
    }
}

/* Surfaces of closed windows. libwayland loses the memory of a surface that is
 * destroyed while an event that names it waits to be handled. So this happens
 * when no event waits. */
static struct wl_surface *closed_surfaces[TTI_WINDOWS_MOST];
static int closed_surface_count;

static void destroy_closed_surfaces(void)
{
    for (int i = 0; i < closed_surface_count; i++)
        wl_surface_destroy(closed_surfaces[i]);
    closed_surface_count = 0;
}

static void wayland_close(int window)
{
    wayland_window *w = &windows[window];

    if (w->decoration != NULL)
        zxdg_toplevel_decoration_v1_destroy(w->decoration);
    if (w->popup != NULL) {
        if (!menu_unsent && !w->popup_ended)
            menu_replaced = 1;
        xdg_popup_destroy(w->popup);
    }
    if (w->toplevel != NULL)
        xdg_toplevel_destroy(w->toplevel);
    if (w->xdg_surface != NULL)
        xdg_surface_destroy(w->xdg_surface);
    if (closed_surface_count == TTI_WINDOWS_MOST)
        destroy_closed_surfaces();
    if (w->surface != NULL)
        closed_surfaces[closed_surface_count++] = w->surface;
    buffer_free(&w->buffers[0]);
    buffer_free(&w->buffers[1]);
    memset(w, 0, sizeof *w);
    if (pointer_window == window)
        pointer_window = -1;
    if (keyboard_window == window)
        keyboard_window = -1;
    if (touch_window == window)
        touch_window = -1;
}

static void open_toplevel(int window, const tti_opening *opening)
{
    wayland_window *w = &windows[window];
    const char *own_title = getenv("TT_OWN_TITLE"); /* for tests, see docs/testing.md */

    w->toplevel = xdg_surface_get_toplevel(w->xdg_surface);
    xdg_toplevel_add_listener(w->toplevel, &toplevel_listener, w);
    xdg_toplevel_set_title(w->toplevel, opening->title);
    xdg_toplevel_set_app_id(w->toplevel, opening->application);
    if (opening->owner >= 0)
        xdg_toplevel_set_parent(w->toplevel, windows[opening->owner].toplevel);
    if (decorations != NULL && (own_title == NULL || strcmp(own_title, "1") != 0)) {
        w->decoration =
            zxdg_decoration_manager_v1_get_toplevel_decoration(decorations, w->toplevel);
        zxdg_toplevel_decoration_v1_add_listener(w->decoration, &decoration_listener, w);
        zxdg_toplevel_decoration_v1_set_mode(w->decoration,
                                             ZXDG_TOPLEVEL_DECORATION_V1_MODE_SERVER_SIDE);
    } else {
        tti_window_own_title(window, 1);
    }
    wayland_set_least(window, w->least_width, w->least_height);
}

/* A menu hangs below its title. If there is no room, the server moves it. */
static void open_popup(int window, const tti_opening *opening)
{
    wayland_window *w = &windows[window];
    struct xdg_positioner *positioner = xdg_wm_base_create_positioner(shell);
    int left = surface_units(w, opening->anchor.x);
    int top = surface_units(w, opening->anchor.y);

    xdg_positioner_set_size(positioner, surface_units(w, opening->width),
                            surface_units(w, opening->height));
    xdg_positioner_set_anchor_rect(positioner, left, top,
                                   greater(1, surface_units(w, opening->anchor.width)),
                                   greater(1, surface_units(w, opening->anchor.height)));
    xdg_positioner_set_anchor(positioner, XDG_POSITIONER_ANCHOR_BOTTOM_LEFT);
    xdg_positioner_set_gravity(positioner, XDG_POSITIONER_GRAVITY_BOTTOM_RIGHT);
    xdg_positioner_set_constraint_adjustment(positioner,
                                             XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_X |
                                                 XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_FLIP_Y |
                                                 XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_Y);
    w->popup = xdg_surface_get_popup(w->xdg_surface, windows[opening->owner].xdg_surface,
                                     positioner);
    xdg_popup_add_listener(w->popup, &popup_listener, w);
    xdg_positioner_destroy(positioner);
    /* From now on the server closes the menu when the user clicks elsewhere. */
    if (seat != NULL)
        xdg_popup_grab(w->popup, seat, press_serial);
    menu_unsent = !menu_replaced;
}

static int wayland_open(int window, const tti_opening *opening)
{
    wayland_window *w = &windows[window];

    memset(w, 0, sizeof *w);
    w->kind = opening->kind;
    w->density = 1;
    if (opening->owner >= 0) {
        w->density = windows[opening->owner].density;
    } else {
        /* The first guess, until the server says where the window is. */
        for (int i = 0; i < OUTPUTS_MOST; i++)
            if (outputs[i].output != NULL)
                w->density = greater(w->density, outputs[i].density);
    }
    w->least_width = opening->least_width;
    w->least_height = opening->least_height;
    w->first_width = opening->width;
    w->first_height = opening->height;
    w->one_size = opening->one_size;
    w->surface = wl_compositor_create_surface(compositor);
    wl_surface_add_listener(w->surface, &surface_listener, NULL);
    w->xdg_surface = xdg_wm_base_get_xdg_surface(shell, w->surface);
    xdg_surface_add_listener(w->xdg_surface, &xdg_surface_listener, w);
    if (opening->kind == TTI_MENU)
        open_popup(window, opening);
    else
        open_toplevel(window, opening);
    /* Without a picture. The server answers with a configure event. */
    wl_surface_commit(w->surface);
    return 0;
}

/* ---- Sending pictures ---- */

static void expand(wayland_buffer *buffer, const tti_picture *picture, tti_rect area)
{
    uint32_t ink = pixel(0, 255);
    uint32_t paper = pixel(255, 255);

    for (int y = area.y; y < area.y + area.height; y++) {
        const unsigned char *bits = picture->bits + (size_t)y * (size_t)picture->stride;
        uint32_t *pixels = buffer->pixels + (size_t)y * (size_t)buffer->width;
        for (int x = area.x; x < area.x + area.width; x++)
            pixels[x] = bits[x / 8] >> (x % 8) & 1 ? ink : paper;
    }
}

static int wayland_send(int window, const tti_picture *picture, tti_rect pixels)
{
    wayland_window *w = &windows[window];
    wayland_buffer *buffer = NULL;

    for (int i = 0; i < 2; i++) {
        wayland_buffer *each = &w->buffers[i];
        if (each->buffer != NULL &&
            (each->width != picture->width || each->height != picture->height))
            buffer_free(each);
        each->stale = tti_rect_around(each->stale, pixels);
        if (buffer == NULL && !each->busy)
            buffer = each;
    }
    if (buffer == NULL)
        return 0;
    if (buffer->buffer == NULL) {
        int error = buffer_make(buffer, picture->width, picture->height, WL_SHM_FORMAT_XRGB8888);
        if (error != 0)
            return error;
    }
    expand(buffer, picture, buffer->stale);
    buffer->stale = (tti_rect){0, 0, 0, 0};
    buffer->busy = 1;
    wl_surface_set_buffer_scale(w->surface, w->density);
    wl_surface_attach(w->surface, buffer->buffer, 0, 0);
    wl_surface_damage_buffer(w->surface, pixels.x, pixels.y, pixels.width, pixels.height);
    wl_surface_commit(w->surface);
    w->sent_width = picture->width;
    w->sent_height = picture->height;
    if (w->popup != NULL)
        check_keyboard();
    return 1;
}

/* ---- The connection ---- */

static void registry_global(void *data, struct wl_registry *which, uint32_t name,
                            const char *interface, uint32_t version)
{
    (void)data;
    if (strcmp(interface, wl_compositor_interface.name) == 0 && version >= 4) {
        compositor = wl_registry_bind(which, name, &wl_compositor_interface, 4);
    } else if (strcmp(interface, wl_shm_interface.name) == 0) {
        shm = wl_registry_bind(which, name, &wl_shm_interface, 1);
    } else if (strcmp(interface, xdg_wm_base_interface.name) == 0) {
        shell = wl_registry_bind(which, name, &xdg_wm_base_interface, version < 2 ? 1 : 2);
        xdg_wm_base_add_listener(shell, &shell_listener, NULL);
    } else if (strcmp(interface, zxdg_decoration_manager_v1_interface.name) == 0) {
        decorations = wl_registry_bind(which, name, &zxdg_decoration_manager_v1_interface, 1);
    } else if (strcmp(interface, wl_output_interface.name) == 0 && version >= 2) {
        add_output(name);
    } else if (strcmp(interface, wl_seat_interface.name) == 0 && version >= 5 && seat == NULL) {
        seat = wl_registry_bind(which, name, &wl_seat_interface, 5);
        seat_name = name;
        wl_seat_add_listener(seat, &seat_listener, NULL);
    }
}

static void registry_global_remove(void *data, struct wl_registry *which, uint32_t name)
{
    (void)data;
    (void)which;
    if (seat != NULL && name == seat_name) {
        drop_devices(0);
        wl_seat_release(seat);
        seat = NULL;
    }
    for (int i = 0; i < OUTPUTS_MOST; i++) {
        if (outputs[i].output == NULL || outputs[i].name != name)
            continue;
        wl_output_destroy(outputs[i].output);
        memset(&outputs[i], 0, sizeof outputs[i]);
        for (int j = 0; j < TTI_WINDOWS_MOST; j++) {
            windows[j].outputs &= ~(1u << i);
            if (windows[j].surface != NULL)
                update_density(j);
        }
    }
}

static const struct wl_registry_listener registry_listener = {registry_global,
                                                              registry_global_remove};

static void wayland_disconnect(void)
{
    wl_display_dispatch_pending(display); /* all windows are closed by now */
    destroy_closed_surfaces();
    drop_devices(0);
    if (keyboard_check != NULL)
        wl_callback_destroy(keyboard_check);
    keyboard_check = NULL;
    buffer_free(&cursor_buffer);
    if (cursor != NULL)
        wl_surface_destroy(cursor);
    for (int i = 0; i < OUTPUTS_MOST; i++)
        if (outputs[i].output != NULL)
            wl_output_destroy(outputs[i].output);
    if (seat != NULL)
        wl_seat_release(seat);
    if (decorations != NULL)
        zxdg_decoration_manager_v1_destroy(decorations);
    if (shell != NULL)
        xdg_wm_base_destroy(shell);
    if (shm != NULL)
        wl_shm_destroy(shm);
    if (compositor != NULL)
        wl_compositor_destroy(compositor);
    if (registry != NULL)
        wl_registry_destroy(registry);
    xkb_state_unref(key_state);
    xkb_keymap_unref(keymap);
    xkb_context_unref(xkb);
    wl_display_flush(display);
    wl_display_disconnect(display);
    memset(outputs, 0, sizeof outputs);
    cursor = NULL;
    seat = NULL;
    decorations = NULL;
    shell = NULL;
    shm = NULL;
    compositor = NULL;
    registry = NULL;
    key_state = NULL;
    keymap = NULL;
    xkb = NULL;
    display = NULL;
}

static void silent(const char *format, va_list values)
{
    (void)format;
    (void)values;
}

static int wayland_connect(void)
{
    display = wl_display_connect(NULL);
    if (display == NULL)
        return TT_ERROR_NO_SERVER;
    wl_log_set_handler_client(silent); /* errors are returned, not printed */
    pointer_window = keyboard_window = touch_window = -1;
    xkb = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    registry = wl_display_get_registry(display);
    wl_registry_add_listener(registry, &registry_listener, NULL);
    /* The first round brings the list of interfaces, the second what they say. */
    if (xkb == NULL || wl_display_roundtrip(display) < 0 || compositor == NULL || shm == NULL ||
        shell == NULL || wl_display_roundtrip(display) < 0) {
        wayland_disconnect();
        return TT_ERROR_NO_SERVER;
    }
    return 0;
}

static int wayland_descriptor(void) { return wl_display_get_fd(display); }

/* Sends everything. If the server is slow to take it, waits until it does, so
 * that a program with its own event loop only ever has to wait for reading. */
static int flush(void)
{
    while (wl_display_flush(display) < 0) {
        struct pollfd writable = {wl_display_get_fd(display), POLLOUT, 0};
        if (errno != EAGAIN)
            return -1;
        if (poll(&writable, 1, -1) < 0 && errno != EINTR)
            return -1;
    }
    menu_unsent = menu_replaced = 0;
    return 0;
}

static int wayland_receive(void)
{
    struct pollfd readable = {wl_display_get_fd(display), POLLIN, 0};
    int ready;

    /* libwayland wants reading to be announced, and that is only possible when
     * no old events are waiting. */
    while (wl_display_prepare_read(display) != 0)
        if (wl_display_dispatch_pending(display) < 0)
            return TT_ERROR_SERVER_LOST;
    /* A broken connection can still hold events; the reading below finds out. */
    if (flush() < 0 && errno != EPIPE) {
        wl_display_cancel_read(display);
        return TT_ERROR_SERVER_LOST;
    }
    do
        ready = poll(&readable, 1, 0);
    while (ready < 0 && errno == EINTR);
    if (ready > 0) {
        if (wl_display_read_events(display) < 0)
            return TT_ERROR_SERVER_LOST;
    } else {
        wl_display_cancel_read(display);
    }
    if (wl_display_dispatch_pending(display) < 0)
        return TT_ERROR_SERVER_LOST;
    destroy_closed_surfaces();
    /* Handling events may have left answers to send. */
    return flush() < 0 ? TT_ERROR_SERVER_LOST : 0;
}

static void wayland_drag(int window, int edges)
{
    if (seat == NULL || windows[window].toplevel == NULL)
        return;
    /* Wayland gives the edges other numbers. */
    if (edges == 0)
        xdg_toplevel_move(windows[window].toplevel, seat, press_serial);
    else
        xdg_toplevel_resize(windows[window].toplevel, seat, press_serial,
                            (edges & TTI_TOP ? XDG_TOPLEVEL_RESIZE_EDGE_TOP : 0u) |
                                (edges & TTI_BOTTOM ? XDG_TOPLEVEL_RESIZE_EDGE_BOTTOM : 0u) |
                                (edges & TTI_LEFT ? XDG_TOPLEVEL_RESIZE_EDGE_LEFT : 0u) |
                                (edges & TTI_RIGHT ? XDG_TOPLEVEL_RESIZE_EDGE_RIGHT : 0u));
}

const tti_carrier tti_carrier_wayland = {
    .name = "wayland",
    .connect = wayland_connect,
    .disconnect = wayland_disconnect,
    .descriptor = wayland_descriptor,
    .open = wayland_open,
    .close = wayland_close,
    .set_title = wayland_set_title,
    .set_least = wayland_set_least,
    .send = wayland_send,
    .receive = wayland_receive,
    .drag = wayland_drag,
};
