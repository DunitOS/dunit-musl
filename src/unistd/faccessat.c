#include <unistd.h>
#include <fcntl.h>
#include <string.h>
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include "syscall.h"

/* Dunit port: F_OK remains the stat-based existence check. PathAccess
 * supplies an advisory native namespace query (not ownership, chmod or ACL
 * metadata); nonzero requests are currently qualified only on x86-64 MemFS.
 * Directory X_OK is traversal, not executable-file permission. Unknown
 * service/backends and unsupported AT_EACCESS retain fail-closed behavior.
 * AT_FDCWD / absolute paths only; other dirfd-relative access is unsupported. */
#define DUNIT_SYS_STAT 28
#define DUNIT_SYS_PATH_ACCESS 120
_Static_assert(R_OK == 4 && W_OK == 2 && X_OK == 1, "Dunit PathAccess wire");

struct dunit_stat {
	uint32_t file_type;
	size_t size;
};

int faccessat(int fd, const char *path, int amode, int flag)
{
	if (amode & ~(R_OK|W_OK|X_OK)) return __syscall_ret(-EINVAL);
	if (flag & ~AT_EACCESS) return __syscall_ret(-EINVAL);
	if (flag) return __syscall_ret(-EOPNOTSUPP);
	if (!path) return __syscall_ret(-EFAULT);
	if (!*path) return __syscall_ret(-ENOENT);
	if (fd != AT_FDCWD && path[0] != '/')
		return __syscall_ret(-ENOSYS);
	if (amode != F_OK) {
#if defined(__x86_64__)
		long r = __syscall(DUNIT_SYS_PATH_ACCESS, path, strlen(path), amode);
		return __syscall_ret(r == -ENOSYS ? -EOPNOTSUPP : r);
#else
		return __syscall_ret(-EOPNOTSUPP);
#endif
	}
	struct dunit_stat ds = { 0, 0 };
	long r = __syscall(DUNIT_SYS_STAT, path, strlen(path), &ds);
	return __syscall_ret(r < 0 ? r : 0);
}
