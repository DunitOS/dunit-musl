#include <sys/socket.h>
#include "syscall.h"
#include "dunit_local_packet.h"

ssize_t sendto(int fd, const void *buf, size_t len, int flags, const struct sockaddr *addr, socklen_t alen)
{
    struct dunit_local_info local;
    if (dunit_local_query(fd,&local)) {
        if (addr || alen || (flags & ~(MSG_DONTWAIT | MSG_NOSIGNAL))) return __syscall_ret(-EOPNOTSUPP);
        return __syscall_ret(__syscall(DUNIT_LOCAL_PACKET_OP,1,fd,buf,len,0,0));
    }

	return socketcall_cp(sendto, fd, buf, len, flags, addr, alen);
}
