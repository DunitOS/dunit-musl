#include <sys/socket.h>
#include "syscall.h"
#include "dunit_local_packet.h"

int getsockname(int fd, struct sockaddr *restrict addr, socklen_t *restrict len)
{
	struct dunit_local_info local;
	if (dunit_local_query(fd,&local)) return __syscall_ret(dunit_local_name(&local,0,addr,len));

	return socketcall(getsockname, fd, addr, len, 0, 0, 0);
}
