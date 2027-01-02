#include "places.h"

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

char *tti_append(char *to, const char *text)
{
    size_t length = strlen(text);

    memcpy(to, text, length + 1);
    return to + length;
}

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

/* It can be of any length: a file in /proc does not say. */
char *tti_read_file(const char *path)
{
    enum { MOST = 4000000 };
    /* Opening something else than a file could wait for ever, or do something. */
    int file = open(path, O_RDONLY | O_CLOEXEC | O_NOCTTY | O_NONBLOCK);
    struct stat about;
    int is_file = file >= 0 && fstat(file, &about) == 0 && S_ISREG(about.st_mode);
    size_t size = 4096;
    size_t used = 0;
    char *text = is_file ? malloc(size) : NULL;
    ssize_t count = 1;
    int error = file >= 0 && !is_file ? EINVAL : errno;

    while (text != NULL && count != 0) {
        char *larger = text;
        count = read(file, text + used, size - used - 1);
        if (count < 0 && errno == EINTR)
            continue;
        used += count > 0 ? (size_t)count : 0;
        if (count > 0 && used + 1 == size) {
            errno = EFBIG;
            larger = size < MOST ? realloc(text, 2 * size) : NULL;
            size *= 2;
        }
        if (count < 0 || larger == NULL) { /* a part of it could say something else */
            error = errno;
            free(text);
            larger = NULL;
        }
        text = larger;
    }
    if (text != NULL)
        text[used] = '\0';
    if (file >= 0)
        close(file);
    errno = error;
    return text;
}

/* ---- Places ---- */

/* A line such as XDG_DESKTOP_DIR="$HOME/Desktop". Everything else is ignored. */
static void add_place(list *places, const char *line, size_t length, const char *home)
{
    static const char start[] = "$HOME";
    const char *from = memchr(line, '"', length);
    const char *to = from == NULL ? NULL
                                  : memchr(from + 1, '"', length - (size_t)(from + 1 - line));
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
    enum { LINES_MOST = 1000 }; /* such a file has about ten */
    list places = {NULL, 0, 0};

    add(&places, home);
    for (int i = 0; i < LINES_MOST && text != NULL && *text != '\0'; i++) {
        const char *end = strchr(text, '\n');
        size_t length = end == NULL ? strlen(text) : (size_t)(end - text);
        add_place(&places, text, length, home);
        text += length + (end != NULL);
    }
    return places.bytes;
}

char *tti_home(void)
{
    const char *home = getenv("HOME");
    size_t length = home == NULL || home[0] != '/' ? 0 : strlen(home);
    char *copy;

    while (length > 1 && home[length - 1] == '/')
        length--;
    copy = malloc(length + 3);
    if (copy == NULL)
        return NULL;
    memcpy(copy, length == 0 ? "/" : home, length == 0 ? 1 : length);
    length = length == 0 ? 1 : length;
    copy[length] = copy[length + 1] = '\0';
    return copy;
}

char *tti_config_file(const char *home, const char *name)
{
    const char *config = getenv("XDG_CONFIG_HOME");
    int is_set = config != NULL && config[0] == '/';
    char *path = malloc(strlen(is_set ? config : home) + sizeof "/.config" + strlen(name));
    char *end;

    if (path == NULL)
        return NULL;
    end = tti_append(path, is_set ? config : home);
    if (!is_set)
        end = tti_append(end, "/.config");
    tti_append(end, name);
    return path;
}

/* Is this folder there? If it lies on another disk that may not answer, that is not asked.
 * Then the user will see. */
static int may_be_there(const char *path, const char *home, const char *distant)
{
    struct stat about;

    return !tti_is_near(path, home, distant) || stat(path, &about) == 0 || errno != ENOENT;
}

char *tti_places(const char *home, const char *file, const char *mounts)
{
    list places = {NULL, 0, 0};
    char *text = tti_read_file(file);
    char *all = tti_places_in(text, home);
    char *distant = tti_distant_in(mounts);

    for (const char *at = NULL; (at = tti_next_path(all, at)) != NULL;)
        if (strcmp(at, home) == 0 || may_be_there(at, home, distant))
            add(&places, at);
    free(text);
    free(all);
    free(distant);
    return places.bytes;
}

/* ---- Mounts ---- */

/* A disk in a network can take minutes to answer, or never do it. The same goes for all
 * that a program provides, and for what is only mounted when somebody asks for it. */
static int is_distant(const char *device, const char *path, const char *type)
{
    static const char *const types[] = {"nfs", "nfs4", "cifs", "smb3", "smbfs", "9p", "ceph",
                                        "afs", "glusterfs", "davfs", "fuse", "autofs"};

    (void)path;
    for (size_t i = 0; i < sizeof types / sizeof *types; i++)
        if (strcmp(type, types[i]) == 0)
            return 1;
    /* Others can be recognised by their device, such as host:/folder or //host/folder. In
     * the names of ZFS, a colon means nothing. */
    return strncmp(type, "fuse.", 5) == 0 || strncmp(type, "fusefs", 6) == 0 ||
           strncmp(device, "//", 2) == 0 ||
           (device[0] != '/' && strchr(device, ':') != NULL && strcmp(type, "zfs") != 0);
}

/* Is something with this path, on this device and with this kind of file system, a place
 * where the user keeps files? */
static int is_for_files(const char *device, const char *path, const char *type)
{
    static const char *const systems[] = {"/run", "/boot", "/efi", "/snap", "/proc", "/sys",
                                          "/dev", "/var", "/usr", "/etc", "/tmp", "/nix",
                                          "/compat"};

    if (strcmp(path, "/") == 0)
        return 1;
    if (tti_path_is_in(path, "/run/media")) /* where desktops put a USB stick */
        return 1;
    for (size_t i = 0; i < sizeof systems / sizeof *systems; i++)
        if (tti_path_is_in(path, systems[i]))
            return 0;
    /* The disks of ZFS are called pool/name, and not after a device. */
    return device[0] == '/' || strcmp(type, "zfs") == 0 ||
           (is_distant(device, path, type) && strcmp(type, "autofs") != 0);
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

/* The paths of those for which the question is answered with yes. */
static char *choose_mounts(const char *text, int (*is_meant)(const char *device,
                                                             const char *path,
                                                             const char *type))
{
    list mounts = {NULL, 0, 0};
    char *copy = malloc(strlen(text) + 1);
    char *line = copy;

    if (copy == NULL)
        return NULL;
    tti_append(copy, text);
    while (line != NULL && *line != '\0') {
        char *next = strchr(line, '\n');
        char *device;
        char *path;
        if (next != NULL)
            *next++ = '\0';
        device = cut_word(&line);
        path = cut_word(&line);
        unescape(path);
        if (path[0] == '/' && is_meant(device, path, cut_word(&line)))
            add(&mounts, path);
        line = next;
    }
    free(copy);
    return mounts.bytes;
}

char *tti_mounts_in(const char *text) { return choose_mounts(text, is_for_files); }
char *tti_distant_in(const char *text) { return choose_mounts(text, is_distant); }

/* ---- Where a path leads ---- */

/* What the link says, or NULL if this is none. */
static char *link_target(const char *path)
{
    size_t size = 128;
    char *target = malloc(size);

    while (target != NULL) {
        ssize_t length = readlink(path, target, size);
        char *larger;
        if (length < 0)
            break;
        if ((size_t)length < size) {
            target[length] = '\0';
            return target;
        }
        size *= 2;
        larger = realloc(target, size);
        if (larger == NULL)
            break;
        target = larger;
    }
    free(target);
    return NULL;
}

static int is_near_step(const char *path, const char *from, const char *distant)
{
    for (const char *at = NULL; (at = tti_next_path(distant, at)) != NULL;)
        if (tti_path_is_in(path, at) && !tti_path_is_in(from, at))
            return 0;
    return 1;
}

/* The first bytes of the way, then the target of a link, and then the rest. */
static char *with_link(const char *way, size_t before, const char *target, const char *rest)
{
    char *longer = malloc(before + strlen(target) + strlen(rest) + 2);

    if (longer == NULL)
        return NULL;
    memcpy(longer, way, before);
    longer[before] = '/';
    tti_append(tti_append(longer + before + 1, target), rest);
    return longer;
}

/* Is this step "." or ".."? Then it is taken out, and with ".." the one before it, too. */
static int take_dots(char *way, size_t *known, size_t start, size_t end)
{
    size_t length = end - start;

    if (length > 2 || strspn(way + start, ".") < length)
        return 0;
    while (length == 2 && *known > 0 && way[--*known] != '/')
        ;
    memmove(way + *known, way + end, strlen(way + end) + 1);
    return 1;
}

/* The way is cut into steps. Each one is only looked at when it is known to be near. */
int tti_is_near(const char *path, const char *from, const char *distant)
{
    enum { LINKS_MOST = 40 }; /* the system gives up, too */
    char *way = strdup(path);
    size_t known = 0; /* so much of it is near, and no link */
    int links = 0;
    int is_near = way != NULL;

    while (is_near) {
        size_t slashes = strspn(way + known, "/");
        size_t start = known + (slashes > 0);
        size_t end;
        char after;
        char *target;
        if (slashes > 1) /* the mounts are compared with this, so it has to be tidy */
            memmove(way + start, way + known + slashes, strlen(way + known + slashes) + 1);
        end = start + strcspn(way + start, "/");
        after = way[end];
        if (end == start)
            break;
        if (take_dots(way, &known, start, end))
            continue;
        way[end] = '\0';
        is_near = is_near_step(way, from, distant);
        target = is_near ? link_target(way) : NULL;
        way[end] = after;
        known = target == NULL ? end : target[0] == '/' ? 0 : known;
        if (target != NULL) {
            char *longer = with_link(way, known, target, way + end);
            links++; /* round and round: that leads nowhere */
            free(way);
            free(target);
            way = longer;
            is_near = way != NULL && links <= LINKS_MOST;
        }
    }
    free(way);
    return is_near;
}

#ifdef TWOTONE_HAS_GETMNTINFO
/* tti_mounts_text() is in places_bsd.c: with what BSD needs for it, POSIX would be hidden
 * here. */
#else
/* On Linux the same as /proc/self/mounts, which the Hurd does not have. */
char *tti_mounts_text(void) { return tti_read_file("/proc/mounts"); }
#endif
