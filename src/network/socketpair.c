#include <sys/socket.h>
#include <fcntl.h>
#include <errno.h>
#include "syscall.h"

/* Dunit LocalSocketPair v1: private, packet-oriented, permanently nonblocking.
 * The kernel creates both endpoints close-on-exec atomically and allows only
 * explicit spawn descriptor actions to convey an endpoint to a child.
 * This is not a general Unix socket or SCM_RIGHTS implementation. */
int socketpair(int domain, int type, int protocol, int fd[2])
{
    if (domain != AF_UNIX) { errno = EAFNOSUPPORT; return -1; }
    if (protocol) { errno = EPROTONOSUPPORT; return -1; }
    if (type != (SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK)) {
        errno = EOPNOTSUPP;
        return -1;
    }
    return __syscall_ret(__syscall(121, 192, fd, 0, 0, 0, 0));
}
