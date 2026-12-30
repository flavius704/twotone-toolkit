/* Who is at the other end of a socket. Each system has its own way, and none is in POSIX. */
#ifdef TWOTONE_HAS_GETPEEREID
#undef _POSIX_C_SOURCE /* it would hide getpeereid() */
#else
#define _GNU_SOURCE /* for struct ucred */
#endif
#include "one_copy.h"

#include <sys/types.h>
#include <sys/socket.h>
#include <unistd.h>

int tti_same_user(int fd)
{
#if defined TWOTONE_HAS_GETPEEREID
    uid_t user;
    gid_t group;

    return getpeereid(fd, &user, &group) == 0 && user == geteuid();
#elif defined TWOTONE_HAS_PEERCRED
    struct ucred other;
    socklen_t size = sizeof other;

    return getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &other, &size) == 0 && other.uid == geteuid();
#else
    (void)fd;
    return -1;
#endif
}
