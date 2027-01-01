/* The trash of the desktop, as the Trash specification 1.0 of freedesktop.org describes it.
 *
 * A file always stays on its disk. So it is moved at once, whatever its size, and it is never
 * in two places or in none. Inside, all functions say with errno what went wrong. */
#define _FILE_OFFSET_BITS 64 /* stat() refuses larger files otherwise on 32-bit systems */
#define _XOPEN_SOURCE 700 /* for realpath() and S_ISVTX */

#include "trash.h"
#include "places.h"
#include "twotone.h"

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static const char info_end[] = ".trashinfo";

/* ---- Paths ---- */

static char *text_of(const char *format, ...)
{
    va_list values;
    char *text;
    int length;

    va_start(values, format);
    length = vsnprintf(NULL, 0, format, values);
    va_end(values);
    text = length < 0 ? NULL : malloc((size_t)length + 1);
    if (text == NULL)
        return NULL;
    va_start(values, format);
    vsnprintf(text, (size_t)length + 1, format, values);
    va_end(values);
    return text;
}

static char *join(const char *folder, const char *name)
{
    return text_of("%s/%s", strcmp(folder, "/") == 0 ? "" : folder, name);
}

/* "/a/b" becomes "/a", and "/a" becomes "/". */
static void cut_last(char *path)
{
    char *slash = strrchr(path, '/');

    slash[slash == path] = '\0';
}

/* The whole path without links, but if the last part is a link itself, it stays one: then the
 * link goes to the trash, and not what it points to. */
static char *whole_path(const char *path)
{
    char *copy = strdup(path);
    size_t length = strlen(path);
    char *slash;
    char *name;
    char *folder;
    char *whole = NULL;

    if (copy == NULL)
        return NULL;
    while (length > 1 && copy[length - 1] == '/')
        copy[--length] = '\0';
    slash = strrchr(copy, '/');
    name = slash == NULL ? copy : slash + 1;
    if (name[0] == '\0' || strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
        free(copy);
        errno = EINVAL;
        return NULL;
    }
    if (slash != NULL)
        *slash = '\0';
    folder = realpath(slash == NULL ? "." : slash == copy ? "/" : copy, NULL);
    if (folder != NULL)
        whole = join(folder, name);
    free(folder);
    free(copy);
    return whole;
}

/* ---- Which trash ---- */

/* A folder only for the user, made if it is missing. 1, or 0. */
static int has_own_folder(const char *path)
{
    struct stat about;

    if ((mkdir(path, 0700) != 0 && errno != EEXIST) || lstat(path, &about) != 0)
        return 0;
    if (!S_ISDIR(about.st_mode)) {
        errno = ENOTDIR;
        return 0;
    }
    /* On a disk for all, somebody else could have made it, to get what we throw away. Disks that
     * know no owners can say that all is of root. */
    if (about.st_uid != geteuid() && about.st_uid != 0) {
        errno = EACCES;
        return 0;
    }
    return 1;
}

char *tti_trash_at(const char *top)
{
    unsigned long user = (unsigned long)geteuid();
    char *shared = join(top, ".Trash");
    char *own = shared == NULL ? NULL : text_of("%s/%lu", shared, user);
    struct stat about;

    /* One for all users, if the administrator has made it. The specification wants this to be
     * checked: others could put a link there, or take away what is not theirs. */
    if (own != NULL && lstat(shared, &about) == 0 && S_ISDIR(about.st_mode) &&
        (about.st_mode & S_ISVTX) != 0 && has_own_folder(own)) {
        free(shared);
        return own;
    }
    free(shared);
    free(own);
    own = text_of("%s/.Trash-%lu", strcmp(top, "/") == 0 ? "" : top, user);
    if (own != NULL && has_own_folder(own))
        return own;
    free(own);
    return NULL;
}

/* Where the trash of the home folder is, or will be. */
static char *home_trash(void)
{
    const char *data = getenv("XDG_DATA_HOME");
    char *home;
    char *trash;

    if (data != NULL && data[0] == '/')
        return join(data, "Trash");
    home = tti_home();
    trash = home == NULL ? NULL : join(home, ".local/share/Trash");
    free(home);
    return trash;
}

/* Is it on this disk? If it is not there yet: will it be? */
static int is_on_disk(const char *path, dev_t disk)
{
    char *at = strdup(path);
    struct stat about;
    int result = -1;

    while (at != NULL && (result = stat(at, &about)) != 0 && errno == ENOENT &&
           strcmp(at, "/") != 0)
        cut_last(at);
    free(at);
    return result == 0 && about.st_dev == disk;
}

/* With the folders above it. */
static int make_home_trash(const char *trash)
{
    char *path = strdup(trash);
    int result = 0;

    if (path == NULL)
        return -1;
    for (char *at = path + 1; result == 0 && (at = strchr(at, '/')) != NULL; at++) {
        *at = '\0';
        if (mkdir(path, 0700) != 0) {
            struct stat about;
            int error = errno; /* not always EEXIST, if nobody may write there */
            result = stat(path, &about) == 0 ? 0 : -1;
            errno = error;
        }
        *at = '/';
    }
    if (result == 0 && mkdir(path, 0700) != 0 && errno != EEXIST)
        result = -1;
    free(path);
    return result;
}

/* The top folder of the disk that this folder is on. */
static char *top_of(const char *folder, dev_t disk)
{
    char *top = strdup(folder);
    char *above = strdup(folder);
    struct stat about;

    while (top != NULL && above != NULL && strcmp(top, "/") != 0) {
        cut_last(above);
        if (stat(above, &about) != 0 || about.st_dev != disk)
            break;
        memcpy(top, above, strlen(above) + 1); /* it is shorter */
    }
    if (above == NULL) {
        free(top);
        top = NULL;
    }
    free(above);
    return top;
}

/* The trash for this file, and *named is the file as the trash calls it: on other disks from
 * their top folder on, because they can be mounted elsewhere the next time. */
static char *trash_for(const char *file, const char **named)
{
    char *folder = strdup(file);
    char *trash = NULL;
    char *top = NULL;
    struct stat about;

    *named = file;
    if (folder == NULL)
        return NULL;
    cut_last(folder);
    if (stat(folder, &about) == 0)
        trash = home_trash();
    if (trash != NULL && is_on_disk(trash, about.st_dev)) {
        char *real = make_home_trash(trash) == 0 ? realpath(trash, NULL) : NULL;
        free(trash);
        trash = real;
    } else if (trash != NULL) {
        free(trash);
        top = top_of(folder, about.st_dev);
        trash = top == NULL ? NULL : tti_trash_at(top);
        if (trash != NULL)
            *named = file + (strcmp(top, "/") == 0 ? 1 : strlen(top) + 1);
    }
    free(top);
    free(folder);
    return trash;
}

/* ---- Moving ---- */

/* Never over anything. rename() would do that, so an empty file or folder of our own takes the
 * new name first, which fails if it is taken. Then only that one is replaced. */
static int move(const char *from, const char *to)
{
    struct stat about;
    int is_folder;
    int error;

    if (lstat(from, &about) != 0)
        return -1;
    is_folder = S_ISDIR(about.st_mode);
    if (is_folder) {
        if (mkdir(to, 0700) != 0)
            return -1;
    } else {
        int file = open(to, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
        if (file < 0)
            return -1;
        close(file);
    }
    if (rename(from, to) == 0)
        return 0;
    error = errno;
    if (is_folder)
        rmdir(to);
    else
        unlink(to);
    errno = error;
    return -1;
}

/* ---- Into the trash ---- */

static int write_all(int file, const char *text)
{
    size_t left = strlen(text);

    while (left > 0) {
        ssize_t count = write(file, text, left);
        if (count < 0 && errno != EINTR)
            return -1;
        if (count > 0) {
            text += count;
            left -= (size_t)count;
        }
    }
    return 0;
}

/* As in the address of a page: %20 for a blank. */
static char *escaped(const char *path)
{
    static const char plain[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"
                                "0123456789-_.~/";
    static const char digits[] = "0123456789ABCDEF";
    char *text = malloc(3 * strlen(path) + 1);
    char *to = text;

    if (text == NULL)
        return NULL;
    for (; *path != '\0'; path++) {
        unsigned char byte = (unsigned char)*path;
        if (strchr(plain, *path) != NULL) {
            *to++ = *path;
            continue;
        }
        *to++ = '%';
        *to++ = digits[byte >> 4];
        *to++ = digits[byte & 15];
    }
    *to = '\0';
    return text;
}

static char *description(const char *named)
{
    time_t now = time(NULL);
    struct tm here;
    char when[40];
    char *path;
    char *text;

    if (localtime_r(&now, &here) == NULL ||
        strftime(when, sizeof when, "%Y-%m-%dT%H:%M:%S", &here) == 0)
        return NULL;
    path = escaped(named);
    if (path == NULL)
        return NULL;
    text = text_of("[Trash Info]\nPath=%s\nDeletionDate=%s\n", path, when);
    free(path);
    return text;
}

/* A new file, or nothing. */
static int write_new(const char *path, const char *text)
{
    int file = open(path, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    int result;
    int error;

    if (file < 0)
        return -1;
    result = write_all(file, text);
    error = errno;
    if (close(file) != 0 && result == 0) {
        result = -1;
        error = errno;
    }
    if (result != 0)
        unlink(path);
    errno = error;
    return result;
}

/* First the description, and then the file: one without a description could not be brought
 * back. */
static int put_as(const char *file, const char *to, const char *info, const char *text)
{
    int error;

    if (write_new(info, text) != 0)
        return -1;
    if (move(file, to) == 0)
        return 0;
    error = errno;
    unlink(info);
    errno = error;
    return -1;
}

/* Two with the same name have to have different ones in the trash, and the end has to fit. The
 * full name is in the description. */
static char *name_in_trash(const char *file, int number)
{
    enum { MOST = 120 };
    const char *name = strrchr(file, '/') + 1;
    size_t length = strlen(name);

    if (length > MOST) {
        length = MOST;
        while (length > 1 && ((unsigned char)name[length] & 0xC0) == 0x80)
            length--; /* not in the middle of a letter */
    }
    return number == 1 ? text_of("%.*s", (int)length, name)
                       : text_of("%.*s.%d", (int)length, name, number);
}

static int error_of_system(void)
{
    return errno == ENOMEM ? TT_ERROR_MEMORY : TT_ERROR_SYSTEM;
}

/* 0, or an error. TT_ERROR_FULL: the path of the description does not fit into entry. */
static int put_in(const char *file, const char *trash, const char *text, char *entry, int size)
{
    enum { TRIES = 100000 };
    int result = -1;

    errno = EEXIST;
    for (int number = 1; result < 0 && errno == EEXIST && number <= TRIES; number++) {
        char *name = name_in_trash(file, number);
        char *to = name == NULL ? NULL : text_of("%s/files/%s", trash, name);
        char *info = to == NULL ? NULL : text_of("%s/info/%s%s", trash, name, info_end);
        if (info != NULL && entry != NULL && strlen(info) >= (size_t)size)
            result = 1;
        else if (info != NULL)
            result = put_as(file, to, info, text);
        if (result == 0 && entry != NULL)
            memcpy(entry, info, strlen(info) + 1);
        free(name);
        free(to);
        free(info);
    }
    return result == 1 ? TT_ERROR_FULL : result == 0 ? 0 : error_of_system();
}

static int has_parts(const char *trash)
{
    char *files = join(trash, "files");
    char *info = join(trash, "info");
    int result = files != NULL && info != NULL && has_own_folder(files) && has_own_folder(info);

    free(files);
    free(info);
    return result;
}

int tt_trash(const char *path, char *entry, int size)
{
    const char *named;
    struct stat about;
    char *file;
    char *trash = NULL;
    char *text = NULL;
    int result;

    if (path == NULL || path[0] == '\0' || (entry != NULL && size < 1))
        return TT_ERROR_VALUE;
    file = whole_path(path);
    if (file != NULL && lstat(file, &about) == 0)
        trash = trash_for(file, &named);
    if (trash != NULL && tti_path_is_in(file, trash))
        result = TT_ERROR_VALUE;
    else if (trash == NULL || !has_parts(trash) || (text = description(named)) == NULL)
        result = error_of_system();
    else
        result = put_in(file, trash, text, entry, size);
    free(text);
    free(trash);
    free(file);
    return result;
}

/* ---- And back ---- */

static int digit_of(char sign)
{
    if (sign >= '0' && sign <= '9')
        return sign - '0';
    if (sign >= 'A' && sign <= 'F')
        return sign - 'A' + 10;
    return sign >= 'a' && sign <= 'f' ? sign - 'a' + 10 : -1;
}

/* Takes the %20 and the like out. 0: it is no path that anybody could have written there. */
static int unescape(char *path)
{
    char *to = path;
    char *part;

    for (const char *at = path; *at != '\0'; at++) {
        int high = digit_of(at[1]);
        int low = high < 0 ? -1 : digit_of(at[2]);
        if (*at != '%') {
            *to++ = *at;
            continue;
        }
        if (low < 0 || high + low == 0)
            return 0;
        *to++ = (char)(16 * high + low);
        at += 2;
    }
    *to = '\0';
    for (part = path; part != NULL; part = strchr(part, '/')) {
        part += *part == '/';
        if (strncmp(part, "..", 2) == 0 && (part[2] == '/' || part[2] == '\0'))
            return 0; /* out of the disk */
    }
    return path[0] != '\0';
}

/* What the description says, or NULL. Another program can have written it. */
static char *path_in(const char *info)
{
    static const char first[] = "[Trash Info]\n";
    char *text;
    char *line;
    char *path = NULL;

    errno = 0;
    text = tti_read_file(info);
    if (text == NULL) {
        errno = errno == 0 ? EINVAL : errno;
        return NULL;
    }
    line = strncmp(text, first, strlen(first)) == 0 ? strstr(text, "\nPath=") : NULL;
    if (line != NULL) {
        line += strlen("\nPath=");
        line[strcspn(line, "\n")] = '\0';
        errno = EINVAL;
        path = unescape(line) ? strdup(line) : NULL;
    } else
        errno = EINVAL;
    free(text);
    return path;
}

static int is_same_folder(const char *a, const char *b)
{
    struct stat about_a;
    struct stat about_b;

    return stat(a, &about_a) == 0 && stat(b, &about_b) == 0 && about_a.st_dev == about_b.st_dev &&
           about_a.st_ino == about_b.st_ino;
}

/* Where the file was. */
static char *old_place(const char *trash, const char *named)
{
    char *home = home_trash();
    int is_home = home != NULL && is_same_folder(home, trash);
    char *folder = home == NULL ? NULL : strdup(trash);
    char *place;

    free(home);
    if (folder == NULL)
        return NULL;
    if (named[0] == '/') {
        free(folder);
        errno = EINVAL; /* another disk has nothing to say about this one */
        return is_home ? strdup(named) : NULL;
    }
    cut_last(folder);
    if (!is_home && strcmp(strrchr(folder, '/'), "/.Trash") == 0)
        cut_last(folder);
    place = join(folder, named);
    free(folder);
    return place;
}

/* "/trash/info/name.trashinfo" becomes "/trash", and *file is "/trash/files/name". 0: it is
 * no such path. */
static int take_apart(char *entry, char **file)
{
    size_t length = strlen(entry);
    size_t end = strlen(info_end);
    char *name;
    char *folder;

    if (entry[0] != '/' || length <= end || strcmp(entry + length - end, info_end) != 0)
        return 0;
    entry[length - end] = '\0';
    name = strrchr(entry, '/');
    *name++ = '\0';
    folder = strrchr(entry, '/');
    if (name[0] == '\0' || folder == NULL || folder == entry || strcmp(folder, "/info") != 0)
        return 0;
    *folder = '\0';
    *file = text_of("%s/files/%s", entry, name);
    return 1;
}

int tt_take_back(const char *entry)
{
    char *trash = entry == NULL ? NULL : strdup(entry);
    char *file = NULL;
    char *named = NULL;
    char *place = NULL;
    int result = 0;

    if (entry == NULL)
        return TT_ERROR_VALUE;
    if (trash != NULL && !take_apart(trash, &file)) {
        free(trash);
        return TT_ERROR_VALUE;
    }
    if (file != NULL)
        named = path_in(entry);
    if (named != NULL)
        place = old_place(trash, named);
    if (place == NULL || move(file, place) != 0)
        result = error_of_system();
    else
        unlink(entry); /* if that fails, only a description without a file is left */
    free(place);
    free(named);
    free(file);
    free(trash);
    return result;
}
