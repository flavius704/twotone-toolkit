#include "places.h"

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

const char *tti_next_path(const char *list, const char *path)
{
    if (list == NULL)
        return NULL;
    path = path == NULL ? list : path + strlen(path) + 1;
    return path[0] == '\0' ? NULL : path;
}

int tti_has_path(const char *list, const char *path)
{
    for (const char *at = NULL; (at = tti_next_path(list, at)) != NULL;)
        if (strcmp(at, path) == 0)
            return 1;
    return 0;
}

int tti_path_is_in(const char *path, const char *folder)
{
    size_t length = strlen(folder);

    if (strcmp(folder, "/") == 0)
        return path[0] == '/';
    return strncmp(path, folder, length) == 0 && (path[length] == '/' || path[length] == '\0');
}

const char *tti_mount_of(const char *mounts, const char *path)
{
    const char *best = "/";

    for (const char *at = NULL; (at = tti_next_path(mounts, at)) != NULL;)
        if (tti_path_is_in(path, at) && strlen(at) > strlen(best))
            best = at;
    return best;
}

/* ---- Making a list ---- */

typedef struct {
    char *bytes;
    size_t used;
    int failed;
} list;

static void add(list *to, const char *path)
{
    size_t length = strlen(path);
    char *larger;

    if (length == 0 || (to->bytes != NULL && tti_has_path(to->bytes, path)))
        return;
    larger = realloc(to->bytes, to->used + length + 2);
    if (larger == NULL) {
        to->failed = 1;
        return;
    }
    memcpy(larger + to->used, path, length + 1);
    to->used += length + 1;
    larger[to->used] = '\0';
    to->bytes = larger;
}

/* The whole file, or NULL. It can be of any length: a file in /proc does not say. */
static char *read_file(const char *path)
{
    enum { MOST = 4000000 };
    int file = open(path, O_RDONLY | O_CLOEXEC | O_NOCTTY);
    size_t size = 4096;
    size_t used = 0;
    char *text = file < 0 ? NULL : malloc(size);

    while (text != NULL) {
        ssize_t count = read(file, text + used, size - used - 1);
        char *larger;
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0)
            break;
        used += (size_t)count;
        if (used + 1 < size)
            continue;
        larger = size < MOST ? realloc(text, 2 * size) : NULL;
        if (larger == NULL)
            break;
        text = larger;
        size *= 2;
    }
    if (text != NULL)
        text[used] = '\0';
    if (file >= 0)
        close(file);
    return text;
}

/* ---- Places ---- */

/* A line such as XDG_DESKTOP_DIR="$HOME/Desktop". Everything else is ignored. */
static void add_place(list *places, const char *line, size_t length, const char *home)
{
    static const char start[] = "$HOME";
    const char *from = memchr(line, '"', length);
    const char *to = from == NULL ? NULL : memchr(from + 1, '"', length - (size_t)(from + 1 - line));
    size_t before = 0;
    char *path;

    if (strncmp(line, "XDG_", 4) != 0 || to == NULL)
        return;
    from++;
    path = malloc(strlen(home) + (size_t)(to - from) + 1);
    if (path == NULL) {
        places->failed = 1;
        return;
    }
    if ((size_t)(to - from) >= sizeof start - 1 && memcmp(from, start, sizeof start - 1) == 0) {
        before = strcmp(home, "/") == 0 ? 0 : strlen(home);
        memcpy(path, home, before);
        from += sizeof start - 1;
    }
    memcpy(path + before, from, (size_t)(to - from));
    path[before + (size_t)(to - from)] = '\0';
    for (size_t end = strlen(path); end > 1 && path[end - 1] == '/'; end--)
        path[end - 1] = '\0';
    if (path[0] == '/')
        add(places, path);
    free(path);
}

char *tti_places_in(const char *text, const char *home)
{
    list places = {NULL, 0, 0};

    add(&places, home);
    while (text != NULL && *text != '\0') {
        const char *end = strchr(text, '\n');
        size_t length = end == NULL ? strlen(text) : (size_t)(end - text);
        add_place(&places, text, length, home);
        text += length + (end != NULL);
    }
    return places.bytes;
}

/* The file with the user's folders, or NULL. */
static char *read_user_folders(const char *home)
{
    static const char name[] = "/user-dirs.dirs";
    const char *config = getenv("XDG_CONFIG_HOME");
    int is_set = config != NULL && config[0] == '/';
    char *path = malloc(strlen(is_set ? config : home) + sizeof "/.config" + sizeof name);
    char *text;

    if (path == NULL)
        return NULL;
    strcpy(path, is_set ? config : home);
    if (!is_set)
        strcat(path, "/.config");
    strcat(path, name);
    text = read_file(path);
    free(path);
    return text;
}

char *tti_places(const char *mounts, int *shows_hidden)
{
    const char *home = getenv("HOME");
    list places = {NULL, 0, 0};
    char *text;
    char *all;

    *shows_hidden = 1;
    if (home == NULL || home[0] != '/')
        home = "/";
    text = read_user_folders(home);
    all = tti_places_in(text, home);
    free(text);
    for (const char *at = NULL; (at = tti_next_path(all, at)) != NULL;) {
        /* Only what is on the same disk as Home is asked whether it is there. */
        int is_near = strcmp(tti_mount_of(mounts, at), tti_mount_of(mounts, home)) == 0;
        if (strcmp(at, home) == 0 || !is_near || access(at, F_OK) == 0)
            add(&places, at);
    }
    free(all);
    return places.bytes;
}

/* ---- Mounts ---- */

/* Is something with this path, on this device and with this kind of file system, a place
 * where the user keeps files? */
static int is_for_files(const char *device, const char *path, const char *type)
{
    static const char *const networks[] = {"nfs", "nfs4", "cifs", "smb3", "smbfs", "9p", "ceph",
                                           "afs", "glusterfs", "davfs", "fuse.sshfs"};
    static const char *const systems[] = {"/run", "/boot", "/efi", "/snap", "/proc", "/sys",
                                          "/dev", "/var", "/usr", "/etc", "/tmp", "/nix",
                                          "/compat"};
    int is_network = 0;

    for (size_t i = 0; i < sizeof networks / sizeof *networks; i++)
        is_network |= strcmp(type, networks[i]) == 0;
    if (strcmp(path, "/") == 0)
        return 1;
    if (tti_path_is_in(path, "/run/media")) /* where desktops put a USB stick */
        return 1;
    for (size_t i = 0; i < sizeof systems / sizeof *systems; i++)
        if (tti_path_is_in(path, systems[i]))
            return 0;
    /* The disks of ZFS are called pool/name, and not after a device. */
    return is_network || device[0] == '/' || strcmp(type, "zfs") == 0;
}

/* Blanks and the like are written as \040. */
static void unescape(char *text)
{
    char *to = text;

    while (*text != '\0') {
        if (text[0] == '\\' && text[1] >= '0' && text[1] <= '3' && text[2] >= '0' &&
            text[2] <= '7' && text[3] >= '0' && text[3] <= '7') {
            *to++ = (char)((text[1] - '0') * 64 + (text[2] - '0') * 8 + text[3] - '0');
            text += 4;
        } else {
            *to++ = *text++;
        }
    }
    *to = '\0';
}

/* Cuts off the next word, and says where the text goes on. */
static char *cut_word(char **text)
{
    char *word = *text + strspn(*text, " \t");

    *text = word + strcspn(word, " \t");
    if (**text != '\0')
        *(*text)++ = '\0';
    return word;
}

char *tti_mounts_in(const char *text)
{
    list mounts = {NULL, 0, 0};
    char *copy = malloc(strlen(text) + 1);
    char *line = copy;

    if (copy == NULL)
        return NULL;
    strcpy(copy, text);
    while (line != NULL && *line != '\0') {
        char *next = strchr(line, '\n');
        char *device;
        char *path;
        if (next != NULL)
            *next++ = '\0';
        device = cut_word(&line);
        path = cut_word(&line);
        unescape(path);
        if (path[0] == '/' && is_for_files(device, path, cut_word(&line)))
            add(&mounts, path);
        line = next;
    }
    free(copy);
    return mounts.bytes;
}

#ifdef TWOTONE_HAS_GETMNTINFO
/* In places_bsd.c: with what BSD needs for this, POSIX would be hidden here. */
char *tti_mounts_text(void);
#else
static char *tti_mounts_text(void) { return read_file("/proc/self/mounts"); }
#endif

char *tti_mounts(void)
{
    char *text = tti_mounts_text();
    char *mounts = text == NULL ? NULL : tti_mounts_in(text);

    free(text);
    return mounts;
}
