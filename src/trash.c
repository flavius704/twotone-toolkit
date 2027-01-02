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

/* Is this a folder only for the user? It can be made if it is missing. 1, or 0. */
static int has_own_folder(const char *path, int may_make)
{
    int error = may_make && mkdir(path, 0700) != 0 ? errno : 0;
    struct stat about;

    if (lstat(path, &about) != 0) {
        errno = error != 0 ? error : errno; /* that it is missing does not say why */
        return 0;
    }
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

/* A trash for all users of a disk, if the administrator has made one. The specification wants
 * this to be checked in both directions: others could put a link there, or take away what is not
 * theirs. */
static int is_for_all(const char *shared)
{
    struct stat about;

    if (lstat(shared, &about) != 0)
        return 0;
    errno = S_ISDIR(about.st_mode) ? EACCES : ENOTDIR;
    return S_ISDIR(about.st_mode) && (about.st_mode & S_ISVTX) != 0;
}

char *tti_trash_at(const char *top)
{
    unsigned long user = (unsigned long)geteuid();
    char *shared = join(top, ".Trash");
    char *own = shared == NULL ? NULL : text_of("%s/%lu", shared, user);

    if (own != NULL && is_for_all(shared) && has_own_folder(own, 1)) {
        free(shared);
        return own;
    }
    free(shared);
    free(own);
    own = text_of("%s/.Trash-%lu", strcmp(top, "/") == 0 ? "" : top, user);
    if (own != NULL && has_own_folder(own, 1))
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

/* Is it on this disk? If it is not there yet: will it be? -1 without memory. */
static int is_on_disk(const char *path, dev_t disk)
{
    char *at = strdup(path);
    struct stat about;
    int result;

    if (at == NULL)
        return -1;
    while ((result = stat(at, &about)) != 0 && errno == ENOENT &&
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
    int is_here = -1;

    *named = file;
    if (folder == NULL)
        return NULL;
    cut_last(folder);
    if (stat(folder, &about) == 0)
        trash = home_trash();
    if (trash != NULL)
        is_here = is_on_disk(trash, about.st_dev);
    if (is_here == 1) {
        char *real = make_home_trash(trash) == 0 ? realpath(trash, NULL) : NULL;
        free(trash);
        trash = real;
    } else {
        free(trash);
        trash = NULL;
    }
    if (is_here == 0) {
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

static int is_at(const char *path, const struct stat *file)
{
    struct stat about;

    return lstat(path, &about) == 0 && about.st_dev == file->st_dev &&
           about.st_ino == file->st_ino;
}

/* The Hurd gives a file its new name first. If it then may not take away the old one, both stay. A
 * network can show the old name for a while after the move, too, but then the file has no more
 * names than before. Folders never have two, and their number counts what is in them. */
static int has_both_names(const char *from, const char *to, const struct stat *before)
{
    struct stat now;

    return !S_ISDIR(before->st_mode) && is_at(from, before) && lstat(to, &now) == 0 &&
           now.st_nlink > before->st_nlink;
}

/* Nothing may be there yet. Nobody else can come in between when this moves into the trash: the
 * name is ours then, as it belongs to whoever has made the description. 0, or -1, or 1: it has
 * failed, and the file is gone from where it was. */
static int move(const char *from, const char *to, int is_ours)
{
    struct stat file;
    struct stat other;
    int is_gone;
    int error;

    if (lstat(from, &file) != 0)
        return -1;
    if (lstat(to, &other) == 0) {
        errno = EEXIST;
        return -1;
    }
    if (errno != ENOENT)
        return -1;
    if (rename(from, to) == 0)
        return 0;
    error = errno;
    if (is_at(to, &file)) {
        /* On a network it can have been done, and only the answer was lost. */
        if (!is_ours || !has_both_names(from, to, &file))
            return 0;
        unlink(to);
        errno = error;
        return -1;
    }
    is_gone = lstat(from, &other) != 0;
    errno = error;
    return is_gone ? 1 : -1;
}

/* To a place where other programs can write at the same moment. A second name for the file never
 * replaces anything, as rename() would. Folders cannot have one, but rename() does not replace
 * a folder with something in it. That leaves disks that know no second names, such as FAT.
 *
 * If the file is at its old place already, we have not put it there: the description can name its
 * place in the trash, or another program is bringing it back now. So that is an error, too. */
static int move_back(const char *from, const char *to)
{
    struct stat file;

    if (lstat(from, &file) != 0)
        return -1;
    if (S_ISDIR(file.st_mode) || linkat(AT_FDCWD, from, AT_FDCWD, to, 0) != 0)
        return move(from, to, 0);
    unlink(from); /* if that fails, it is back all the same, and the trash has it too */
    return 0;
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
    int result;
    int error;

    if (write_new(info, text) != 0)
        return -1;
    result = move(file, to, 1);
    error = errno;
    if (result < 0) /* but if the file is gone, it may be in the trash after all */
        unlink(info);
    errno = error;
    return result == 0 ? 0 : -1;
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

static int has_parts(const char *trash, int may_make)
{
    char *files = join(trash, "files");
    char *info = join(trash, "info");
    int result = files != NULL && info != NULL && has_own_folder(files, may_make) &&
                 has_own_folder(info, may_make);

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

    if (entry != NULL && size > 0)
        entry[0] = '\0';
    if (path == NULL || path[0] == '\0' || (entry != NULL && size < 1))
        return TT_ERROR_VALUE;
    file = whole_path(path);
    if (file != NULL && lstat(file, &about) == 0)
        trash = trash_for(file, &named);
    if (trash != NULL && tti_path_is_in(file, trash))
        result = TT_ERROR_VALUE;
    else if (trash == NULL || !has_parts(trash, 1) || (text = description(named)) == NULL)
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
    char *end;
    char *path = NULL;

    text = tti_read_file(info);
    if (text == NULL)
        return NULL;
    line = strncmp(text, first, strlen(first)) == 0 ? strstr(text, "\nPath=") : NULL;
    line = line == NULL ? NULL : line + strlen("\nPath=");
    end = line == NULL ? NULL : strchr(line, '\n');
    errno = EINVAL;
    if (end != NULL) { /* without an end, somebody has written only a part of it */
        *end = '\0';
        path = unescape(line) ? strdup(line) : NULL;
    }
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

/* "/disk/.Trash/1000", and not "/disk/.Trash-1000". */
static int is_in_shared(const char *trash)
{
    static const char shared[] = "/.Trash";
    size_t length = strlen(shared);
    const char *name = strrchr(trash, '/');

    return name[1] != '.' && (size_t)(name - trash) >= length &&
           strncmp(name - length, shared, length) == 0;
}

/* Where the file was. NULL also if somebody else could have put it into this trash. */
static char *old_place(const char *trash, const char *named)
{
    char *home = home_trash();
    char *folder = home == NULL ? NULL : strdup(trash);
    int is_home = folder != NULL && is_same_folder(home, trash);
    int is_good = folder != NULL && has_parts(trash, 0);
    char *place = NULL;

    if (is_good)
        cut_last(folder);
    if (is_good && !is_home)
        is_good = has_own_folder(trash, 0);
    if (is_good && !is_home && is_in_shared(trash)) {
        is_good = is_for_all(folder);
        cut_last(folder);
    }
    if (is_good && named[0] != '/')
        place = join(folder, named);
    else if (is_good && is_home)
        place = strdup(named);
    else if (is_good)
        errno = EINVAL; /* another disk has nothing to say about this one */
    free(home);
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
    struct stat about;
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
    if (place == NULL || move_back(file, place) != 0)
        result = error_of_system();
    else if (lstat(file, &about) != 0) /* the last thing, because it keeps the name for us */
        unlink(entry);
    free(place);
    free(named);
    free(file);
    free(trash);
    return result;
}
