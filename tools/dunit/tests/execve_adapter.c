#include <assert.h>
#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static size_t native_calls;
static long native_result = -ENOENT;
static struct {
	char path[256];
	char data[4128];
	size_t len;
	long argc, envc;
} seen;
char **test_environ;

long test_native_exec(long nr, const char *path, size_t path_len,
	const char *data, size_t len, long argc, long envc)
{
	assert(nr == 118);
	assert(path_len == strlen(path) && path_len < sizeof seen.path);
	assert(len <= sizeof seen.data);
	native_calls++;
	memcpy(seen.path, path, path_len + 1);
	memcpy(seen.data, data, len);
	seen.len = len;
	seen.argc = argc;
	seen.envc = envc;
	return native_result;
}

static void rejected(const char *path, char *const argv[], char *const envp[], int error)
{
	size_t before = native_calls;
	errno = 0;
	assert(execve(path, argv, envp) == -1 && errno == error);
	assert(native_calls == before);
}

int main(void)
{
	char raw[] = { (char)0xff, 0 };
	char *argv[] = { "caller", "", raw, NULL };
	char *envp[] = { "VALUE=env", NULL };
	const char want[] = "caller\0\0\xff\0VALUE=env";
	assert(execve("./program", argv, envp) == -1 && errno == ENOENT);
	assert(native_calls == 1 && !strcmp(seen.path, "./program"));
	assert(seen.argc == 3 && seen.envc == 1 && seen.len == sizeof want);
	assert(!memcmp(seen.data, want, seen.len));

	assert(execve("./program", argv, NULL) == -1 && seen.envc == 0 && seen.len == 10);
	test_environ = envp;
	assert(execv("./program", argv) == -1 && seen.envc == 1 && seen.len == sizeof want);
	assert(!memcmp(seen.data, want, seen.len));

	char path[257], item[130];
	memset(path, 'p', sizeof path);
	path[255] = 0;
	memset(item, 'a', sizeof item);
	item[128] = 0;
	char *max[18];
	for (size_t i = 0; i < 17; i++) max[i] = item;
	max[16] = NULL;
	max[17] = NULL;
	assert(execve(path, max, max) == -1);
	assert(strlen(seen.path) == 255 && seen.argc == 16 && seen.envc == 16);
	assert(seen.len == sizeof seen.data);
	for (size_t i = 0; i < 32; i++) assert(!memcmp(seen.data + i * 129, item, 129));

	char *none[] = { NULL };
	rejected(NULL, argv, envp, EFAULT);
	rejected("", argv, envp, ENOENT);
	rejected("./program", NULL, envp, EINVAL);
	rejected("./program", none, envp, EINVAL);
	path[255] = 'p';
	path[256] = 0;
	rejected(path, argv, envp, ENAMETOOLONG);
	max[16] = item;
	rejected("./program", max, envp, E2BIG);
	rejected("./program", argv, max, E2BIG);
	item[128] = 'a';
	item[129] = 0;
	char *long_item[] = { item, NULL };
	rejected("./program", long_item, envp, E2BIG);
	rejected("./program", argv, long_item, E2BIG);

	char *empty_name[] = { "", NULL };
	assert(execve("./program", empty_name, none) == -1);
	assert(seen.argc == 1 && seen.envc == 0 && seen.len == 1 && !seen.data[0]);
	const int errors[] = { ENOSYS, ENOEXEC, EOPNOTSUPP, ENOMEM, EPERM, EBUSY };
	for (size_t i = 0; i < sizeof errors / sizeof *errors; i++) {
		native_result = -errors[i];
		errno = 0;
		assert(execve("./program", argv, envp) == -1 && errno == errors[i]);
	}
	puts("execve adapter: native ABI packing, execv environment, bounds and errno OK");
}
