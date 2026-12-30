#include <sys/socket.h>
#include "syscall.h"
#include "dunit_local_packet.h"

int getpeername(int fd, struct sockaddr *restrict addr, socklen_t *restrict len)
{
	struct dunit_local_info local;
	if (dunit_local_query(fd,&local)) return __syscall_ret(dunit_local_name(&local,1,addr,len));

	return socketcall(getpeername, fd, addr, len, 0, 0, 0);
}
