#include <unistd.h>
#include "syscall.h"

int fdatasync(int fd)
{
	/* Dunit has one native durability operation. A full file sync is
	 * stronger than data-only sync; preserve the backend result. */
	return syscall_cp(SYS_fsync, fd);
}
