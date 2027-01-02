/* The Wayland carrier. The only file that knows Wayland.
 *
 * Three kinds of numbers meet here. Logical units are those of the toolkit.
 * Surface units are those of Wayland. Pixels are those of our pictures. One
 * surface unit is `density` pixels, one logical unit is `scale` pixels. The two
 * are the same unless TT_SCALE says otherwise. */
#include "carrier.h"
#include "clipboard.h"
#include "editor.h"
#include "event.h"
#include "twotone.h"

#include "primary-selection-client.h"
#ifdef TWOTONE_ACTIVATION
#include "xdg-activation-client.h"
#endif
#include "xdg-decoration-client.h"
#include "xdg-shell-client.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon-compose.h>
#include <xkbcommon/xkbcommon.h>

enum { OUTPUTS_MOST = 16, /* the numbers from the evdev protocol */
       BUTTON_LEFT = 0x110, BUTTON_RIGHT = 0x111, BUTTON_MIDDLE = 0x112 };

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
    int has_grab;    /* a menu that is no submenu */
    struct zxdg_toplevel_decoration_v1 *decoration;
    int kind, one_size;
    int owner; /* of a toplevel: the window that it belongs to, or -1 */
    int first_width, first_height; /* it opens with this size, if we may decide */
    int width, height;               /* surface units */
    int offered_width, offered_height; /* by the configure event that is under way */
    int free_width, free_height;     /* the last size that was not fixed, surface units */
    int least_width, least_height;   /* logical units */
    int sent_width, sent_height;     /* of the last picture sent, pixels */
    int sent_density;                /* and what it was sent for */
    int fixed;                       /* maximised or tiled: the server decides the size */
    int configured;
    int has_text; /* a text field has the keyboard */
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
#ifdef TWOTONE_ACTIVATION
static struct xdg_activation_v1 *activation;
static struct xdg_activation_token_v1 *token_wanted;
static int token_window; /* that comes to the front with it */
#endif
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
static struct xkb_compose_state *composing; /* dead keys and the compose key, or NULL */
static int composing_tried;

/* The server says once that a key went down. Repeating it is our work. */
static struct {
    int code; /* -1: none */
    int key, modifiers;
    char text[64];
    int64_t next;        /* milliseconds */
    int rate, delay;     /* what the user has chosen: times per second, milliseconds */
} repeat = {.code = -1, .rate = 25, .delay = 600};

/* The letter may be one of a password. */
static void stop_repeating(void)
{
    repeat.code = -1;
    tti_editor_wipe(repeat.text, sizeof repeat.text);
}

/* There are no timers in the library. But while a key is held or a long text is on its
 * way, the server can tell us at each new frame of the screen that it is time to go on. */
static struct wl_callback *pulse;
static int pulse_window;
static void keep_pulse(void);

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
static uint32_t pixel(uint32_t colour)
{
    unsigned char bytes[4] = {(unsigned char)colour, (unsigned char)(colour >> 8),
                              (unsigned char)(colour >> 16), 255};
    uint32_t value;

    memcpy(&value, bytes, sizeof value);
    return value;
}

/* Fills the file with zeros. ftruncate() alone would only promise the memory:
 * if there is none left, the program would crash when it draws. And writing alone does not
 * make it longer on FreeBSD. */
static int reserve(int fd, size_t size)
{
    static char zeros[16384]; /* not const: then the library is 16 KB smaller */

    if (ftruncate(fd, (off_t)size) != 0)
        return -1;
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
                    dot == '#' ? pixel(tti_scheme.ink)
                             : dot == '.' ? pixel(tti_scheme.paper) : 0;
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

/* Where the pointer is now, or the finger. */
static void point_at(int window, int what, wl_fixed_t x, wl_fixed_t y, uint32_t time)
{
    pointer_x = to_pixels(window, x);
    pointer_y = to_pixels(window, y);
    tti_pointer(window, what, pointer_x, pointer_y, time);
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
    point_at(pointer_window, TTI_MOVE, x, y, 0);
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
    point_at(pointer_window, TTI_MOVE, x, y, time);
}

static void pointer_button(void *data, struct wl_pointer *which, uint32_t serial, uint32_t time,
                           uint32_t button, uint32_t state)
{
    int pressed = state == WL_POINTER_BUTTON_STATE_PRESSED;

    (void)data;
    (void)which;
    if (pointer_window < 0 || (button != BUTTON_LEFT && button != BUTTON_MIDDLE &&
                               button != BUTTON_RIGHT))
        return;
    if (pressed)
        note_press(serial);
    if (button == BUTTON_MIDDLE) {
        if (pressed)
            tti_middle(pointer_window, pointer_x, pointer_y, time);
        return;
    }
    if (button == BUTTON_RIGHT) {
        if (pressed)
            tti_right(pointer_window, pointer_x, pointer_y, time);
        return;
    }
    tti_pointer(pointer_window, pressed ? TTI_PRESS : TTI_RELEASE, pointer_x, pointer_y, time);
}

static void pointer_axis(void *data, struct wl_pointer *which, uint32_t time, uint32_t axis,
                         wl_fixed_t value)
{
    /* One step of a wheel is 15 on most servers, two fingers send less. What is
     * too little to scroll is kept for the next time. */
    static wl_fixed_t rests[2]; /* down, and to the side */
    int is_across = axis == WL_POINTER_AXIS_HORIZONTAL_SCROLL;
    wl_fixed_t most = wl_fixed_from_int(1000);
    int far;

    (void)data;
    (void)which;
    if ((axis != WL_POINTER_AXIS_VERTICAL_SCROLL && !is_across) || pointer_window < 0)
        return;
    rests[is_across] += greater(-most, lesser(most, value)) * (TTI_WHEEL_STEP / 15);
    far = wl_fixed_to_int(rests[is_across]);
    rests[is_across] -= wl_fixed_from_int(far);
    if (far != 0 && is_across)
        tti_wheel_across(pointer_window, pointer_x, pointer_y, far, time);
    else if (far != 0)
        tti_wheel(pointer_window, pointer_x, pointer_y, far, time);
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
    point_at(touch_window, TTI_PRESS, x, y, time);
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
    point_at(touch_window, TTI_MOVE, x, y, time);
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
    if (keyboard_window >= 0)
        tti_window_focused(keyboard_window);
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
    stop_repeating();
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

/* Only when the first text field gets the keyboard. The table of a language is large. */
static void open_composing(void)
{
    static const char *const names[] = {"LC_ALL", "LC_CTYPE", "LANG"};
    const char *language = NULL;
    struct xkb_compose_table *table;

    composing_tried = 1;
    for (int i = 0; i < 3 && (language == NULL || language[0] == '\0'); i++)
        language = getenv(names[i]);
    table = xkb_compose_table_new_from_locale(
        xkb, language == NULL || language[0] == '\0' ? "C" : language,
        XKB_COMPOSE_COMPILE_NO_FLAGS);
    if (table != NULL)
        composing = xkb_compose_state_new(table, XKB_COMPOSE_STATE_NO_FLAGS);
    xkb_compose_table_unref(table);
}

static void wayland_text_input(int window, int on)
{
    windows[window].has_text = on;
    if (on && !composing_tried)
        open_composing();
    if (composing != NULL)
        xkb_compose_state_reset(composing); /* half a letter does not wait */
}

/* Puts together what several keys mean. Returns 0 if this one only began a letter. */
static int compose(xkb_keysym_t *keysym, char *text, int size)
{
    enum xkb_compose_status status;

    if (composing == NULL || !windows[keyboard_window].has_text ||
        xkb_compose_state_feed(composing, *keysym) != XKB_COMPOSE_FEED_ACCEPTED)
        return 1;
    status = xkb_compose_state_get_status(composing);
    if (status == XKB_COMPOSE_NOTHING)
        return 1;
    if (status == XKB_COMPOSE_COMPOSED) {
        *keysym = xkb_compose_state_get_one_sym(composing);
        xkb_compose_state_get_utf8(composing, text, (size_t)size);
    }
    if (status != XKB_COMPOSE_COMPOSING)
        xkb_compose_state_reset(composing);
    /* If the two keys make no letter, both are dropped, as X does it. But Escape and the
     * function keys may belong to a stop button. */
    return status == XKB_COMPOSE_COMPOSED ||
           (status == XKB_COMPOSE_CANCELLED &&
            (*keysym == XKB_KEY_Escape || (*keysym >= XKB_KEY_F1 && *keysym <= XKB_KEY_F12)));
}

static int modifiers_now(void)
{
    return modifier(XKB_MOD_NAME_SHIFT, TT_SHIFT) + modifier(XKB_MOD_NAME_CTRL, TT_CTRL) +
           modifier(XKB_MOD_NAME_ALT, TT_ALT);
}

static void keyboard_key(void *data, struct wl_keyboard *which, uint32_t serial, uint32_t time,
                         uint32_t code, uint32_t state)
{
    int is_down = state == WL_KEYBOARD_KEY_STATE_PRESSED;
    xkb_keysym_t keysym;
    char text[sizeof repeat.text] = "";
    int modifiers;
    int key;
    int repeats;

    (void)data;
    (void)which;
    if (keyboard_window < 0 || key_state == NULL)
        return;
    if (is_down)
        note_press(serial);
    keysym = xkb_state_key_get_one_sym(key_state, code + 8); /* 8 is a rule of xkb */
    if (is_down) {
        stop_repeating(); /* a dead key ends it, too */
        xkb_state_key_get_utf8(key_state, code + 8, text, sizeof text);
        if (!compose(&keysym, text, sizeof text)) {
            tti_editor_wipe(text, sizeof text);
            return;
        }
    }
    modifiers = modifiers_now();
    key = keysym == XKB_KEY_Alt_L ? TTI_KEY_ALT : tti_key_from_keysym(keysym);
    if (key == 0)
        key = (int)xkb_keysym_to_utf32(keysym);
    repeats = tti_key(keyboard_window, is_down ? TTI_KEY_DOWN : TTI_KEY_UP, (int)(code & 0xFFFF),
                      key, modifiers, text, time);
    if (!is_down && (int)(code & 0xFFFF) == repeat.code)
        stop_repeating();
    if (is_down && repeats && repeat.rate > 0 && xkb_keymap_key_repeats(keymap, code + 8)) {
        repeat.code = (int)(code & 0xFFFF);
        repeat.key = key;
        repeat.modifiers = modifiers;
        memcpy(repeat.text, text, sizeof text);
        repeat.next = tti_clock_ms() + repeat.delay;
        keep_pulse();
    }
    tti_editor_wipe(text, sizeof text); /* it may be from a password */
}

static void repeat_key(void)
{
    int64_t now = tti_clock_ms();

    if (repeat.code < 0 || now < repeat.next)
        return;
    /* If we were late, the ones that were missed are not made up for. */
    repeat.next += 1000 / repeat.rate;
    if (repeat.next < now)
        repeat.next = now;
    if (keyboard_window < 0 || !tti_key(keyboard_window, TTI_KEY_AGAIN, repeat.code, repeat.key,
                                        repeat.modifiers, repeat.text, (uint32_t)now))
        stop_repeating();
}

static void keyboard_modifiers(void *data, struct wl_keyboard *which, uint32_t serial,
                               uint32_t depressed, uint32_t latched, uint32_t locked,
                               uint32_t group)
{
    (void)data;
    (void)which;
    (void)serial;
    /* Shift means something else from now on, for a key that is held, too. */
    stop_repeating();
    if (key_state != NULL)
        xkb_state_update_mask(key_state, depressed, latched, locked, 0, 0, group);
    tti_modifiers(key_state != NULL ? modifiers_now() : 0);
}

static void keyboard_repeat_info(void *data, struct wl_keyboard *which, int32_t rate,
                                 int32_t delay)
{
    (void)data;
    (void)which;
    repeat.rate = rate > 1000 ? 1000 : rate;
    repeat.delay = delay < 0 ? 0 : delay;
}

static const struct wl_keyboard_listener keyboard_listener = {
    .keymap = keyboard_keymap,
    .enter = keyboard_enter,
    .leave = keyboard_leave,
    .key = keyboard_key,
    .modifiers = keyboard_modifiers,
    .repeat_info = keyboard_repeat_info,
};

/* ---- The clipboard ---- */

/* There are two of everything: Wayland has the usual clipboard, and as an addition, what
 * was selected last. They work the same way, but every name differs. */

static struct wl_data_device_manager *data_manager;
static struct wl_data_device *data_device;
static struct zwp_primary_selection_device_manager_v1 *selected_manager; /* or NULL */
static struct zwp_primary_selection_device_v1 *selected_device;

/* What other programs offer. The server first describes an offer, and then says what it
 * is for. */
typedef struct {
    struct wl_data_offer *data;
    struct zwp_primary_selection_offer_v1 *selected;
    const char *type; /* that we would ask for, or NULL: it is no text */
    int is_ours;
} wayland_offer;

static wayland_offer described[TTI_CLIPBOARDS], current[TTI_CLIPBOARDS], dragged;
static struct wl_data_source *data_source;
static struct zwp_primary_selection_source_v1 *selected_source;

static const char *const text_types[] = {"text/plain;charset=utf-8", "UTF8_STRING", "text/plain"};
enum { TEXT_TYPES = 3 };
static const char picture_type[] = "image/png";

/* The server can refuse what we copy, and tells nobody. We would go on pasting our own text, also
 * when the user has copied something else since. So everything from us has a type that no other
 * program has, and if an offer comes without it, the clipboard is not ours. While `copy_check` is
 * under way, the server has not heard of our last copy yet. What it offers then is judged when the
 * answer is there: if the server took our copy, it has offered us that one before. */
static char own_type[64];
static struct wl_callback *copy_check;

/* What is on its way through a pipe. The other end can be slow, or never do anything, so the
 * windows get their turn again after TURN. A pipe can hold 64 KB, or only 4: if the other end is at
 * work, it has room again very soon, and waiting for the next pulse each time would make a large
 * text or picture take minutes. Milliseconds. */
enum { SENDS_MOST = 8, PATIENCE = 10000, TURN = 10, MOMENT = 2 };
typedef struct {
    tti_pieces content; /* empty: not in use */
    int64_t done;
    int fd;
    int64_t until; /* then we give up */
} wayland_send_job;
static wayland_send_job sends[SENDS_MOST];
static struct {
    int is_open;
    int fd;
    int64_t until;
} answer;

static void forget_offer(wayland_offer *offer)
{
    if (offer->data != NULL)
        wl_data_offer_destroy(offer->data);
    if (offer->selected != NULL)
        zwp_primary_selection_offer_v1_destroy(offer->selected);
    memset(offer, 0, sizeof *offer);
}

static void note_type(int which, const char *type)
{
    int rank = TEXT_TYPES;

    described[which].is_ours |= strcmp(type, own_type) == 0;
    for (int i = 0; i < TEXT_TYPES; i++) {
        if (described[which].type == text_types[i])
            rank = i;
        if (i < rank && strcmp(type, text_types[i]) == 0)
            described[which].type = text_types[i];
    }
}

static void data_offer_offer(void *data, struct wl_data_offer *offer, const char *type)
{
    (void)data;
    if (offer == described[TTI_CLIPBOARD].data)
        note_type(TTI_CLIPBOARD, type);
}

static void data_offer_source_actions(void *data, struct wl_data_offer *offer, uint32_t actions)
{
    (void)data;
    (void)offer;
    (void)actions;
}

static void data_offer_action(void *data, struct wl_data_offer *offer, uint32_t action)
{
    (void)data;
    (void)offer;
    (void)action;
}

static const struct wl_data_offer_listener data_offer_listener = {
    data_offer_offer, data_offer_source_actions, data_offer_action};

static void data_device_offer(void *data, struct wl_data_device *device,
                              struct wl_data_offer *offer)
{
    (void)data;
    (void)device;
    forget_offer(&described[TTI_CLIPBOARD]);
    described[TTI_CLIPBOARD].data = offer;
    wl_data_offer_add_listener(offer, &data_offer_listener, NULL);
}

/* Something is dragged over our window. We take nothing yet. */
static void data_device_enter(void *data, struct wl_data_device *device, uint32_t serial,
                              struct wl_surface *surface, wl_fixed_t x, wl_fixed_t y,
                              struct wl_data_offer *offer)
{
    (void)data;
    (void)device;
    (void)serial;
    (void)surface;
    (void)x;
    (void)y;
    if (offer == NULL || offer != described[TTI_CLIPBOARD].data)
        return;
    forget_offer(&dragged);
    dragged = described[TTI_CLIPBOARD];
    memset(&described[TTI_CLIPBOARD], 0, sizeof described[TTI_CLIPBOARD]);
}

static void data_device_leave(void *data, struct wl_data_device *device)
{
    (void)data;
    (void)device;
    forget_offer(&dragged);
}

static void data_device_motion(void *data, struct wl_data_device *device, uint32_t time,
                               wl_fixed_t x, wl_fixed_t y)
{
    (void)data;
    (void)device;
    (void)time;
    (void)x;
    (void)y;
}

/* Another program has copied something, or ours was refused. */
static void lose_clipboard(int which)
{
    if (which == TTI_CLIPBOARD && data_source != NULL) {
        wl_data_source_destroy(data_source);
        data_source = NULL;
    }
    if (which == TTI_SELECTED && selected_source != NULL) {
        zwp_primary_selection_source_v1_destroy(selected_source);
        selected_source = NULL;
    }
    tti_clipboard_lost(which);
}

/* Without the keyboard we have heard nothing. Then the offer that comes with it decides. */
static void copy_checked(void *data, struct wl_callback *callback, uint32_t number)
{
    (void)data;
    (void)number;
    wl_callback_destroy(callback);
    copy_check = NULL;
    for (int i = 0; i < TTI_CLIPBOARDS; i++) {
        const wayland_offer *now = &current[i];
        if (keyboard_window >= 0 && (now->data != NULL || now->selected != NULL) && !now->is_ours)
            lose_clipboard(i);
    }
}

static const struct wl_callback_listener copy_check_listener = {copy_checked};

static void check_copy(void)
{
    if (copy_check != NULL)
        wl_callback_destroy(copy_check);
    copy_check = wl_display_sync(display);
    if (copy_check != NULL)
        wl_callback_add_listener(copy_check, &copy_check_listener, NULL);
}

static void take_offer(int which, const void *offer)
{
    const wayland_offer *new = &described[which];

    forget_offer(&current[which]);
    if (offer != NULL &&
        (offer == (const void *)new->data || offer == (const void *)new->selected)) {
        current[which] = *new;
        memset(&described[which], 0, sizeof described[which]);
        if (!current[which].is_ours && copy_check == NULL)
            lose_clipboard(which);
    }
}

static void data_device_selection(void *data, struct wl_data_device *device,
                                  struct wl_data_offer *offer)
{
    (void)data;
    (void)device;
    take_offer(TTI_CLIPBOARD, offer);
}

static const struct wl_data_device_listener data_device_listener = {
    data_device_offer, data_device_enter, data_device_leave,
    data_device_motion, data_device_leave, data_device_selection};

static void selected_offer_offer(void *data, struct zwp_primary_selection_offer_v1 *offer,
                                 const char *type)
{
    (void)data;
    if (offer == described[TTI_SELECTED].selected)
        note_type(TTI_SELECTED, type);
}

static const struct zwp_primary_selection_offer_v1_listener selected_offer_listener = {
    selected_offer_offer};

static void selected_device_offer(void *data, struct zwp_primary_selection_device_v1 *device,
                                  struct zwp_primary_selection_offer_v1 *offer)
{
    (void)data;
    (void)device;
    forget_offer(&described[TTI_SELECTED]);
    described[TTI_SELECTED].selected = offer;
    zwp_primary_selection_offer_v1_add_listener(offer, &selected_offer_listener, NULL);
}

static void selected_device_selection(void *data, struct zwp_primary_selection_device_v1 *device,
                                      struct zwp_primary_selection_offer_v1 *offer)
{
    (void)data;
    (void)device;
    take_offer(TTI_SELECTED, offer);
}

static const struct zwp_primary_selection_device_v1_listener selected_device_listener = {
    selected_device_offer, selected_device_selection};

/* If the reader has gone away, writing would end the whole program with a signal. The
 * program's own handling of that signal is not ours to change, so it is only held back
 * for this moment. */
static ssize_t write_quietly(int fd, const char *bytes, size_t length)
{
    sigset_t pipe_only, before, waiting;
    ssize_t written;
    int error;
    int taken;

    sigemptyset(&pipe_only);
    sigaddset(&pipe_only, SIGPIPE);
    sigpending(&waiting);
    if (sigismember(&waiting, SIGPIPE))
        return write(fd, bytes, length); /* it is held back already */
    sigprocmask(SIG_BLOCK, &pipe_only, &before);
    written = write(fd, bytes, length);
    error = errno;
    sigpending(&waiting);
    if (sigismember(&waiting, SIGPIPE))
        sigwait(&pipe_only, &taken);
    sigprocmask(SIG_SETMASK, &before, NULL);
    errno = error;
    return written;
}

static void end_send(wayland_send_job *job)
{
    close(job->fd);
    tti_pieces_free(&job->content);
    memset(job, 0, sizeof *job);
}

/* Something came or went a short time ago, so it is worth coming back at once. */
static int is_moving(int64_t until)
{
    return tti_clock_ms() < until - PATIENCE + 2 * TURN;
}

/* One part, as much as the pipe takes at once. 0: it takes nothing now. */
static int send_part(wayland_send_job *job)
{
    int64_t length;
    const char *bytes = tti_pieces_at(&job->content, job->done, &length);
    ssize_t written = write_quietly(job->fd, bytes, (size_t)length);

    if (written > 0) {
        job->done += written;
        job->until = tti_clock_ms() + PATIENCE;
        if (job->done < job->content.length)
            return 1;
    } else if (written < 0 && errno == EINTR) {
        return 1;
    } else if (written < 0 && errno == EAGAIN && tti_clock_ms() < job->until) {
        return 0;
    }
    end_send(job);
    return 1;
}

static void start_send(int which, int fd)
{
    const tti_pieces *content = tti_clipboard_content(which);
    wayland_send_job *job = NULL;

    for (int i = 0; i < SENDS_MOST; i++)
        if (sends[i].content.length == 0)
            job = &sends[i];
    if (content == NULL || job == NULL || !tti_make_ours(fd) ||
        tti_pieces_part(content, 0, content->length, &job->content) != 0) {
        close(fd);
        return;
    }
    job->done = 0;
    job->fd = fd;
    job->until = tti_clock_ms() + PATIENCE;
    /* A short text is gone with this, and has its place only for a moment. So any number of
     * programs may ask at once. */
    (void)send_part(job);
    keep_pulse();
}

static char answer_bytes[65536];

static void close_answer(void)
{
    if (answer.is_open) {
        close(answer.fd);
        tti_editor_wipe(answer_bytes, sizeof answer_bytes); /* it may be a password */
    }
    answer.is_open = 0;
}

/* The same for the text that we get. */
static int take_part(void)
{
    ssize_t count = read(answer.fd, answer_bytes, sizeof answer_bytes);

    if (count > 0) {
        answer.until = tti_clock_ms() + PATIENCE;
        if (tti_clipboard_part(answer_bytes, (int)count))
            return 1;
        count = 0; /* no more is wanted */
    } else if (count < 0 && errno == EINTR) {
        return 1;
    } else if (count < 0 && errno == EAGAIN && tti_clock_ms() < answer.until) {
        return 0;
    }
    close_answer();
    tti_clipboard_end(count == 0);
    return 1;
}

static int has_transfers(void)
{
    for (int i = 0; i < SENDS_MOST; i++)
        if (sends[i].content.length != 0)
            return 1;
    return answer.is_open;
}

/* The pipes of those that are moving. Nobody waits for the others. */
static int moving_transfers(struct pollfd pipes[SENDS_MOST + 1])
{
    int count = 0;

    for (int i = 0; i < SENDS_MOST; i++)
        if (sends[i].content.length != 0 && is_moving(sends[i].until))
            pipes[count++] = (struct pollfd){sends[i].fd, POLLOUT, 0};
    if (answer.is_open && is_moving(answer.until))
        pipes[count++] = (struct pollfd){answer.fd, POLLIN, 0};
    return count;
}

/* Whether another program has done something within a moment. */
static int moves_soon(void)
{
    struct pollfd pipes[SENDS_MOST + 1];
    int count = moving_transfers(pipes);

    return count > 0 && poll(pipes, (nfds_t)count, MOMENT) > 0;
}

/* All of them share one turn, and each gets one part after the other, so that neither many of
 * them nor a fast one hold up the rest. */
static void continue_transfers(void)
{
    int64_t turn_ends = tti_clock_ms() + TURN;
    int has_moved;

    do {
        has_moved = 0;
        for (int i = 0; i < SENDS_MOST; i++)
            if (sends[i].content.length != 0)
                has_moved |= send_part(&sends[i]);
        if (answer.is_open)
            has_moved |= take_part();
    } while (tti_clock_ms() < turn_ends && (has_moved || moves_soon()));
}

static void data_source_target(void *data, struct wl_data_source *source, const char *type)
{
    (void)data;
    (void)source;
    (void)type;
}

/* The server passes on what the other program has asked for, even if it is none of ours. */
static int is_offered(int which, const char *type)
{
    if (tti_clipboard_is_picture(which))
        return strcmp(type, picture_type) == 0;
    for (int i = 0; i < TEXT_TYPES; i++)
        if (strcmp(type, text_types[i]) == 0)
            return 1;
    return 0;
}

static void data_source_send(void *data, struct wl_data_source *source, const char *type,
                             int32_t fd)
{
    (void)data;
    if (source != data_source || !is_offered(TTI_CLIPBOARD, type))
        close(fd);
    else if (tti_clipboard_is_promised(TTI_CLIPBOARD))
        (void)tti_event_wanted(fd); /* the program writes to the other one without us */
    else
        start_send(TTI_CLIPBOARD, fd);
}

static void data_source_cancelled(void *data, struct wl_data_source *source)
{
    (void)data;
    /* One that we have replaced ourselves is destroyed already. */
    if (source == data_source)
        lose_clipboard(TTI_CLIPBOARD);
}

static void data_source_nothing(void *data, struct wl_data_source *source)
{
    (void)data;
    (void)source;
}

static void data_source_action(void *data, struct wl_data_source *source, uint32_t action)
{
    (void)data;
    (void)source;
    (void)action;
}

static const struct wl_data_source_listener data_source_listener = {
    data_source_target, data_source_send, data_source_cancelled,
    data_source_nothing, data_source_nothing, data_source_action};

static void selected_source_send(void *data, struct zwp_primary_selection_source_v1 *source,
                                 const char *type, int32_t fd)
{
    (void)data;
    if (source == selected_source && is_offered(TTI_SELECTED, type))
        start_send(TTI_SELECTED, fd);
    else
        close(fd);
}

static void selected_source_cancelled(void *data, struct zwp_primary_selection_source_v1 *source)
{
    (void)data;
    if (source == selected_source)
        lose_clipboard(TTI_SELECTED);
}

static const struct zwp_primary_selection_source_v1_listener selected_source_listener = {
    selected_source_send, selected_source_cancelled};

static int own_clipboard(void)
{
    struct wl_data_source *before = data_source;

    if (data_device == NULL)
        return 0; /* it still works within the program */
    data_source = wl_data_device_manager_create_data_source(data_manager);
    wl_data_source_add_listener(data_source, &data_source_listener, NULL);
    if (tti_clipboard_is_picture(TTI_CLIPBOARD))
        wl_data_source_offer(data_source, picture_type);
    else
        for (int i = 0; i < TEXT_TYPES; i++)
            wl_data_source_offer(data_source, text_types[i]);
    wl_data_source_offer(data_source, own_type);
    wl_data_device_set_selection(data_device, data_source, press_serial);
    check_copy();
    if (before != NULL)
        wl_data_source_destroy(before);
    return 0;
}

static int own_selected(void)
{
    struct zwp_primary_selection_source_v1 *before = selected_source;

    if (selected_device == NULL)
        return 0;
    selected_source = zwp_primary_selection_device_manager_v1_create_source(selected_manager);
    zwp_primary_selection_source_v1_add_listener(selected_source, &selected_source_listener, NULL);
    for (int i = 0; i < TEXT_TYPES; i++)
        zwp_primary_selection_source_v1_offer(selected_source, text_types[i]);
    zwp_primary_selection_source_v1_offer(selected_source, own_type);
    zwp_primary_selection_device_v1_set_selection(selected_device, selected_source, press_serial);
    check_copy();
    if (before != NULL)
        zwp_primary_selection_source_v1_destroy(before);
    return 0;
}

static int wayland_own(int which)
{
    return which == TTI_CLIPBOARD ? own_clipboard() : own_selected();
}

static int wayland_ask(int which, int window)
{
    const wayland_offer *offer = &current[which];
    int ends[2];

    (void)window;
    close_answer();
    if (offer->type == NULL)
        return TT_ERROR_NOT_SUPPORTED;
    if (pipe(ends) != 0)
        return TT_ERROR_SYSTEM;
    if (!tti_make_ours(ends[0]) || fcntl(ends[1], F_SETFD, FD_CLOEXEC) == -1) {
        close(ends[0]);
        close(ends[1]);
        return TT_ERROR_SYSTEM;
    }
    if (offer->data != NULL)
        wl_data_offer_receive(offer->data, offer->type, ends[1]);
    else
        zwp_primary_selection_offer_v1_receive(offer->selected, offer->type, ends[1]);
    close(ends[1]); /* libwayland has made a copy */
    answer.is_open = 1;
    answer.fd = ends[0];
    answer.until = tti_clock_ms() + PATIENCE;
    keep_pulse();
    return 0;
}

static void open_clipboard(void)
{
    if (seat == NULL)
        return;
    if (own_type[0] == '\0') /* we come here again for each new output */
        snprintf(own_type, sizeof own_type, "application/x-twotone-%ld-%lld", (long)getpid(),
                 (long long)tti_clock_ms());
    if (data_manager != NULL && data_device == NULL) {
        data_device = wl_data_device_manager_get_data_device(data_manager, seat);
        wl_data_device_add_listener(data_device, &data_device_listener, NULL);
    }
    if (selected_manager != NULL && selected_device == NULL) {
        selected_device =
            zwp_primary_selection_device_manager_v1_get_device(selected_manager, seat);
        zwp_primary_selection_device_v1_add_listener(selected_device, &selected_device_listener,
                                                     NULL);
    }
}

/* Belongs to the seat, and goes with it. */
static void close_clipboard(void)
{
    close_answer();
    for (int i = 0; i < SENDS_MOST; i++)
        if (sends[i].content.length != 0)
            end_send(&sends[i]);
    for (int i = 0; i < TTI_CLIPBOARDS; i++) {
        forget_offer(&described[i]);
        forget_offer(&current[i]);
    }
    forget_offer(&dragged);
    if (copy_check != NULL)
        wl_callback_destroy(copy_check);
    copy_check = NULL;
    own_type[0] = '\0';
    if (data_source != NULL && tti_clipboard_is_promised(TTI_CLIPBOARD))
        tti_clipboard_lost(TTI_CLIPBOARD); /* nobody can ask for it any more */
    if (data_source != NULL)
        wl_data_source_destroy(data_source);
    if (selected_source != NULL)
        zwp_primary_selection_source_v1_destroy(selected_source);
    if (data_device != NULL)
        wl_data_device_release(data_device);
    if (selected_device != NULL)
        zwp_primary_selection_device_v1_destroy(selected_device);
    data_source = NULL;
    selected_source = NULL;
    data_device = NULL;
    selected_device = NULL;
}

/* ---- The pulse ---- */

static void pulse_done(void *data, struct wl_callback *callback, uint32_t time)
{
    (void)data;
    (void)time;
    wl_callback_destroy(callback);
    pulse = NULL; /* wayland_receive() goes on: a key may be let go in the next event */
}

static const struct wl_callback_listener pulse_listener = {pulse_done};

static void stop_pulse(void)
{
    if (pulse != NULL)
        wl_callback_destroy(pulse);
    pulse = NULL;
}

/* Whether the picture that the server has is of the size we agreed to. If not, a
 * commit would show the old one in the new size. The new one brings its own. The
 * same pixels can be another size, if the density changed. */
static int is_up_to_date(const wayland_window *w)
{
    return w->sent_density == w->density && w->sent_width == w->width * w->density &&
           w->sent_height == w->height * w->density;
}

static void keep_pulse(void)
{
    int window = keyboard_window;

    /* The keyboard went to another window. The one before may be hidden by now. */
    if (pulse != NULL && window >= 0 && window != pulse_window)
        stop_pulse();
    if (pulse != NULL || (repeat.code < 0 && !has_transfers()))
        return;
    for (int i = 0; i < TTI_WINDOWS_MOST && window < 0; i++)
        if (windows[i].sent_width > 0)
            window = i;
    /* Asking takes a commit. We come here again when the new picture was sent. */
    if (window < 0 || windows[window].sent_width == 0 || !is_up_to_date(&windows[window]))
        return;
    pulse = wl_surface_frame(windows[window].surface);
    pulse_window = window;
    wl_callback_add_listener(pulse, &pulse_listener, NULL);
    wl_surface_commit(windows[window].surface);
}

/* A window that nobody sees gets no frames. And without a pulse a held key has to go
 * on, too: a new picture that is due may fail for want of memory. */
static int wayland_patience(void)
{
    struct pollfd pipes[SENDS_MOST + 1];

    if (moving_transfers(pipes) > 0)
        return 0;
    return has_transfers() || (repeat.code >= 0 && pulse == NULL) ? 20 : -1;
}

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
    int is_fullscreen = 0;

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
        is_fullscreen |= value == XDG_TOPLEVEL_STATE_FULLSCREEN;
    }
    tti_window_fullscreen((int)(w - windows), is_fullscreen);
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
        /* The answer only counts with a commit. */
        if (is_up_to_date(w))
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

/* ---- To the front ---- */

static const char *wayland_display_name(void)
{
    static char name[256];
    const char *display_name = getenv("WAYLAND_DISPLAY");

    snprintf(name, sizeof name, "wayland %s", display_name == NULL ? "wayland-0" : display_name);
    return name;
}

static void wayland_start_token(char *buffer, size_t size)
{
    const char *token = getenv("XDG_ACTIVATION_TOKEN");

    if (token != NULL && strlen(token) < size)
        memcpy(buffer, token, strlen(token) + 1);
    unsetenv("XDG_ACTIVATION_TOKEN"); /* it is not for the programs that we start */
}

#ifdef TWOTONE_ACTIVATION
static void stop_token(void)
{
    if (token_wanted != NULL)
        xdg_activation_token_v1_destroy(token_wanted);
    token_wanted = NULL;
}

static void token_done(void *data, struct xdg_activation_token_v1 *which, const char *token)
{
    (void)data;
    (void)which;
    xdg_activation_v1_activate(activation, token, windows[token_window].surface);
    stop_token();
}

static const struct xdg_activation_token_v1_listener token_listener = {token_done};

/* Without a token from the desktop we ask for one of our own. It is good if the user has just
 * clicked in another window of the program. Otherwise the server may only make the window
 * blink in the task bar. */
static void wayland_present(int window, const char *token)
{
    if (activation == NULL)
        return;
    stop_token();
    if (token != NULL && token[0] != 0) {
        xdg_activation_v1_activate(activation, token, windows[window].surface);
        return;
    }
    token_window = window;
    token_wanted = xdg_activation_v1_get_activation_token(activation);
    if (token_wanted == NULL)
        return;
    xdg_activation_token_v1_add_listener(token_wanted, &token_listener, NULL);
    if (seat != NULL && press_serial != 0)
        xdg_activation_token_v1_set_serial(token_wanted, press_serial, seat);
    if (keyboard_window >= 0)
        xdg_activation_token_v1_set_surface(token_wanted, windows[keyboard_window].surface);
    xdg_activation_token_v1_commit(token_wanted);
}
#else /* the description of the protocol was not there when this was built */
static void wayland_present(int window, const char *token)
{
    (void)window;
    (void)token;
}
#endif

static void wayland_close(int window)
{
    wayland_window *w = &windows[window];

    if (w->decoration != NULL)
        zxdg_toplevel_decoration_v1_destroy(w->decoration);
    if (w->popup != NULL) {
        if (w->has_grab && !menu_unsent && !w->popup_ended)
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
    if (pulse != NULL && pulse_window == window)
        stop_pulse();
#ifdef TWOTONE_ACTIVATION
    if (token_window == window)
        stop_token();
#endif
    if (pointer_window == window)
        pointer_window = -1;
    if (keyboard_window == window)
        keyboard_window = -1;
    if (touch_window == window)
        touch_window = -1;
}

/* No program can ask if it is possible. The server says what has come of it. */
static int wayland_has_fullscreen(void) { return 1; }

static void wayland_set_fullscreen(int window, int on)
{
    if (on)
        xdg_toplevel_set_fullscreen(windows[window].toplevel, NULL); /* NULL: it takes the screen */
    else
        xdg_toplevel_unset_fullscreen(windows[window].toplevel);
}

static void open_toplevel(int window, const tti_opening *opening)
{
    wayland_window *w = &windows[window];
    const char *own_title = getenv("TT_OWN_TITLE"); /* for tests, see docs/testing.md */

    w->toplevel = xdg_surface_get_toplevel(w->xdg_surface);
    xdg_toplevel_add_listener(w->toplevel, &toplevel_listener, w);
    xdg_toplevel_set_title(w->toplevel, opening->title);
    xdg_toplevel_set_app_id(w->toplevel, opening->application);
    w->owner = opening->owner;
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

/* A menu hangs below its title, a submenu beside its row. If there is no room, the server moves
 * it, and if it is wider than the screen, the server makes it narrower. */
static void open_popup(int window, const tti_opening *opening)
{
    wayland_window *w = &windows[window];
    struct xdg_positioner *positioner = xdg_wm_base_create_positioner(shell);
    int left = surface_units(w, opening->anchor.x);
    int top = surface_units(w, opening->anchor.y);
    uint32_t other_side = opening->is_beside ? XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_FLIP_X
                                             : XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_FLIP_Y;

    xdg_positioner_set_size(positioner, surface_units(w, opening->width),
                            surface_units(w, opening->height));
    xdg_positioner_set_anchor_rect(positioner, left, top,
                                   greater(1, surface_units(w, opening->anchor.width)),
                                   greater(1, surface_units(w, opening->anchor.height)));
    xdg_positioner_set_anchor(positioner, opening->is_beside ? XDG_POSITIONER_ANCHOR_TOP_RIGHT
                                                             : XDG_POSITIONER_ANCHOR_BOTTOM_LEFT);
    xdg_positioner_set_gravity(positioner, XDG_POSITIONER_GRAVITY_BOTTOM_RIGHT);
    xdg_positioner_set_constraint_adjustment(positioner,
                                             XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_X |
                                                 XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_RESIZE_X |
                                                 other_side |
                                                 XDG_POSITIONER_CONSTRAINT_ADJUSTMENT_SLIDE_Y);
    w->popup = xdg_surface_get_popup(w->xdg_surface, windows[opening->owner].xdg_surface,
                                     positioner);
    xdg_popup_add_listener(w->popup, &popup_listener, w);
    xdg_positioner_destroy(positioner);
    /* The first menu has the keyboard for its submenus, too, and they go with it. */
    if (opening->is_beside)
        return;
    w->has_grab = 1;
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

static void expand(wayland_buffer *buffer, const tti_picture *picture, tti_rect area,
                   tti_pair pair)
{
    uint32_t ink = pixel(pair.ink);
    uint32_t paper = pixel(pair.paper);

    for (int y = area.y; y < area.y + area.height; y++) {
        const unsigned char *bits = picture->bits + (size_t)y * (size_t)picture->stride;
        uint32_t *pixels = buffer->pixels + (size_t)y * (size_t)buffer->width;
        for (int x = area.x; x < area.x + area.width; x++)
            pixels[x] = bits[x / 8] >> (x % 8) & 1 ? ink : paper;
    }
}

/* The server takes 32 bits per pixel from everybody. */
static int wayland_has_colours(void) { return 1; }

static void put_in_colours(int window, wayland_buffer *buffer, const tti_picture *picture,
                           tti_rect area)
{
    tti_coloured coloured;

    for (int at = tti_window_coloured(window, -1, area, &coloured); at >= 0;
         at = tti_window_coloured(window, at, area, &coloured)) {
        tti_rect rect = coloured.rect;
        if (coloured.pixels == NULL) {
            expand(buffer, picture, rect, coloured.pair);
            continue;
        }
        for (int y = 0; y < rect.height; y++) {
            const uint32_t *from = coloured.pixels + (size_t)y * (size_t)coloured.stride;
            uint32_t *to = buffer->pixels + (size_t)(rect.y + y) * (size_t)buffer->width + rect.x;
            for (int x = 0; x < rect.width; x++)
                to[x] = pixel(from[x]);
        }
    }
}

/* A window can only belong to one that is seen already; before that, the server forgets it. So
 * it is said again to those that were opened together with this one. */
static void tell_owner_again(int owner)
{
    for (int i = 0; i < TTI_WINDOWS_MOST; i++)
        if (windows[i].toplevel != NULL && windows[i].owner == owner)
            xdg_toplevel_set_parent(windows[i].toplevel, windows[owner].toplevel);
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
    expand(buffer, picture, buffer->stale, tti_scheme);
    put_in_colours(window, buffer, picture, buffer->stale);
    buffer->stale = (tti_rect){0, 0, 0, 0};
    buffer->busy = 1;
    wl_surface_set_buffer_scale(w->surface, w->density);
    wl_surface_attach(w->surface, buffer->buffer, 0, 0);
    wl_surface_damage_buffer(w->surface, pixels.x, pixels.y, pixels.width, pixels.height);
    wl_surface_commit(w->surface);
    if (w->sent_width == 0 && w->toplevel != NULL)
        tell_owner_again(window);
    w->sent_width = picture->width;
    w->sent_height = picture->height;
    w->sent_density = w->density;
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
    } else if (strcmp(interface, wl_data_device_manager_interface.name) == 0 &&
               data_manager == NULL) {
        data_manager = wl_registry_bind(which, name, &wl_data_device_manager_interface,
                                        version < 3 ? version : 3);
    } else if (strcmp(interface, zwp_primary_selection_device_manager_v1_interface.name) == 0 &&
               selected_manager == NULL) {
        selected_manager = wl_registry_bind(
            which, name, &zwp_primary_selection_device_manager_v1_interface, 1);
    }
#ifdef TWOTONE_ACTIVATION
    if (strcmp(interface, xdg_activation_v1_interface.name) == 0 && activation == NULL)
        activation = wl_registry_bind(which, name, &xdg_activation_v1_interface, 1);
#endif
    open_clipboard();
}

static void registry_global_remove(void *data, struct wl_registry *which, uint32_t name)
{
    (void)data;
    (void)which;
    if (seat != NULL && name == seat_name) {
        drop_devices(0);
        close_clipboard();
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
    stop_pulse();
    close_clipboard();
    if (data_manager != NULL)
        wl_data_device_manager_destroy(data_manager);
    if (selected_manager != NULL)
        zwp_primary_selection_device_manager_v1_destroy(selected_manager);
    data_manager = NULL;
    selected_manager = NULL;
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
#ifdef TWOTONE_ACTIVATION
    stop_token();
    if (activation != NULL)
        xdg_activation_v1_destroy(activation);
    activation = NULL;
#endif
    if (shell != NULL)
        xdg_wm_base_destroy(shell);
    if (shm != NULL)
        wl_shm_destroy(shm);
    if (compositor != NULL)
        wl_compositor_destroy(compositor);
    if (registry != NULL)
        wl_registry_destroy(registry);
    xkb_compose_state_unref(composing);
    composing = NULL;
    composing_tried = 0;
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
    stop_repeating();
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
    if (pulse == NULL)
        repeat_key();
    continue_transfers();
    keep_pulse();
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
    .has_colours = wayland_has_colours,
    .send = wayland_send,
    .receive = wayland_receive,
    .text_input = wayland_text_input,
    .own = wayland_own,
    .ask = wayland_ask,
    .patience = wayland_patience,
    .drag = wayland_drag,
    .display_name = wayland_display_name,
    .start_token = wayland_start_token,
    .present = wayland_present,
    .has_fullscreen = wayland_has_fullscreen,
    .set_fullscreen = wayland_set_fullscreen,
};
