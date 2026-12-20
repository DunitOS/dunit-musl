#include <errno.h>
#include <string.h>
#include <unistd.h>
#include "syscall.h"

/* Dunit Execve v1 is a six-argument adapter, not raw SYS_execve.
 * Keep these limits in sync with dunit-os abi/README.md. */
enum {
	DUNIT_EXECVE_V1 = 118,
	DUNIT_EXEC_PATH_MAX = 255,
	DUNIT_EXEC_ITEMS = 16,
	DUNIT_EXEC_ITEM_MAX = 128,
	DUNIT_EXEC_WIRE_MAX = 2 * DUNIT_EXEC_ITEMS * (DUNIT_EXEC_ITEM_MAX + 1),
};

struct exec_string {
	const char *bytes;
	size_t len;
};

static long collect(char *const vector[], struct exec_string out[], size_t *total)
{
	if (!vector) return 0;
	for (long count = 0; ; count++) {
		const char *bytes = vector[count];
		if (!bytes) return count;
		if (count == DUNIT_EXEC_ITEMS) return -E2BIG;
		size_t len = strnlen(bytes, DUNIT_EXEC_ITEM_MAX + 1);
		if (len > DUNIT_EXEC_ITEM_MAX || len + 1 > DUNIT_EXEC_WIRE_MAX - *total)
			return -E2BIG;
		out[count] = (struct exec_string){ bytes, len };
		*total += len + 1;
	}
}

int execve(const char *path, char *const argv[], char *const envp[])
{
	if (!path) return __syscall_ret(-EFAULT);
	size_t path_len = strnlen(path, DUNIT_EXEC_PATH_MAX + 1);
	if (!path_len) return __syscall_ret(-ENOENT);
	if (path_len > DUNIT_EXEC_PATH_MAX) return __syscall_ret(-ENAMETOOLONG);

	struct exec_string args[2 * DUNIT_EXEC_ITEMS];
	size_t total = 0;
	long argc = collect(argv, args, &total);
	if (argc < 0) return __syscall_ret(argc);
	if (!argc) return __syscall_ret(-EINVAL);
	long envc = collect(envp, args + argc, &total);
	if (envc < 0) return __syscall_ret(envc);

	/* No heap or process-global state. A NULL envp is an empty environment;
	 * execv passes the current environ explicitly. */
	char block[total];
	size_t offset = 0;
	for (long i = 0; i < argc + envc; i++) {
		memcpy(block + offset, args[i].bytes, args[i].len);
		offset += args[i].len;
		block[offset++] = 0;
	}
	return __syscall_ret(__syscall(DUNIT_EXECVE_V1, path, path_len,
		block, offset, argc, envc));
}
