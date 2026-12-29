/* The list of mounts on FreeBSD, OpenBSD, NetBSD and DragonFly. */
#undef _POSIX_C_SOURCE /* it would hide getmntinfo() */
#include <sys/param.h>
#include <sys/types.h>
#include <sys/mount.h>
#ifdef TWOTONE_HAS_STATVFS_MOUNTS /* NetBSD */
#include <sys/statvfs.h>
typedef struct statvfs mounted;
#else
typedef struct statfs mounted;
#endif

#include <stdlib.h>
#include <string.h>

char *tti_mounts_text(void);

/* As /proc/self/mounts would write it. */
static size_t write_path(char *to, const char *path)
{
    size_t length = 0;

    for (; *path != '\0'; path++) {
        unsigned char c = (unsigned char)*path;
        if (c == ' ' || c == '\t' || c == '\n' || c == '\\') {
            to[length++] = '\\';
            to[length++] = (char)('0' + c / 64);
            to[length++] = (char)('0' + c / 8 % 8);
            to[length++] = (char)('0' + c % 8);
        } else {
            to[length++] = *path;
        }
    }
    to[length++] = ' ';
    return length;
}

char *tti_mounts_text(void)
{
    mounted *all = NULL;
    int count = getmntinfo(&all, MNT_NOWAIT); /* the memory belongs to the system */
    size_t used = 0;
    char *text;

    if (count <= 0)
        return NULL;
    text = malloc((size_t)count * (4 * sizeof *all + 8));
    for (int i = 0; text != NULL && i < count; i++) {
        used += write_path(text + used, all[i].f_mntfromname);
        used += write_path(text + used, all[i].f_mntonname);
        used += write_path(text + used, all[i].f_fstypename);
        text[used++] = '\n';
    }
    if (text != NULL)
        text[used] = '\0';
    return text;
}
