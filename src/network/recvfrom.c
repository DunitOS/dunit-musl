#include <sys/socket.h>
#include "syscall.h"
#include "dunit_local_packet.h"

ssize_t recvfrom(int fd, void *restrict buf, size_t len, int flags, struct sockaddr *restrict addr, socklen_t *restrict alen)
{
    struct dunit_local_info local;
    if (dunit_local_query(fd,&local)) {
        if (addr || alen || (flags & ~(MSG_DONTWAIT | MSG_NOSIGNAL))) return __syscall_ret(-EOPNOTSUPP);
        size_t capacity = len > DUNIT_LOCAL_PACKET_MAX ? DUNIT_LOCAL_PACKET_MAX : len;
        return __syscall_ret(__syscall(DUNIT_LOCAL_PACKET_OP,2,fd,buf,capacity,0,0));
    }

	return socketcall_cp(recvfrom, fd, buf, len, flags, addr, alen);
}
