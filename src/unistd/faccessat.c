#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include "syscall.h"

/* Dunit port: access/faccessat.
 *
 * Dunit has no POSIX permission query yet. Only F_OK (existence)
 * is implemented; R_OK/W_OK/X_OK and AT_EACCESS return EOPNOTSUPP
 * instead of claiming a permission. Only AT_FDCWD / absolute paths
 * are supported; dirfd-relative access returns ENOSYS. Mirrors the Stat(28) wire struct in
 * kernel/src/syscall/mod.rs (UserFileStat, #[repr(C)]: u32 then usize). */
#define DUNIT_SYS_STAT 28

struct dunit_stat {
	uint32_t file_type;
	size_t size;
};

int faccessat(int fd, const char *path, int amode, int flag)
{
	if (amode & ~(R_OK|W_OK|X_OK)) return __syscall_ret(-EINVAL);
	if (flag & ~AT_EACCESS) return __syscall_ret(-EINVAL);
	/* No POSIX ownership/permission query exists. Never claim R/W/X authority. */
	if (amode != F_OK || flag) return __syscall_ret(-EOPNOTSUPP);
	if (fd != AT_FDCWD && path && path[0] != '/')
		return __syscall_ret(-ENOSYS);
	struct dunit_stat ds = { 0, 0 };
	long r = __syscall(DUNIT_SYS_STAT, path, strlen(path), &ds);
	return __syscall_ret(r < 0 ? r : 0);
}
