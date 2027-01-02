/* Dunit VFS has no symlink traversal. Canonicalize through real native
 * metadata and cwd operations; do not use the unsupported Linux readlink
 * path. Each component must exist, and a traversed component must be a
 * directory. In particular "missing/../file" is not a successful lookup. */
#include <stdlib.h>
#include <sys/stat.h>
#include <errno.h>
#include <unistd.h>
#include <string.h>

/* Native Dunit path ABI stores at most 256 counted UTF-8 bytes. */
#define DUNIT_PATH_CAP 256

/* If a future backend introduces actual symlinks, fail rather than treating
 * the symlink spelling as canonical before that feature is ported. */
static int metadata(const char *path, struct stat *st)
{
	if (lstat(path, st) < 0) return -1;
	if (S_ISLNK(st->st_mode)) {
		errno = ENOTSUP;
		return -1;
	}
	return 0;
}

char *realpath(const char *restrict filename, char *restrict resolved)
{
	char output[DUNIT_PATH_CAP + 1];
	struct stat st;
	size_t used, length;

	if (!filename) {
		errno = EINVAL;
		return 0;
	}
	length = strnlen(filename, DUNIT_PATH_CAP + 1);
	if (!length) {
		errno = ENOENT;
		return 0;
	}
	if (length > DUNIT_PATH_CAP) goto toolong;

	if (filename[0] == '/') {
		output[0] = '/';
		output[1] = 0;
		used = 1;
	} else {
		/* Read cwd once; all remaining lookups are absolute. */
		if (!getcwd(output, sizeof output)) return 0;
		used = strnlen(output, sizeof output);
		if (!used || used > DUNIT_PATH_CAP || output[0] != '/') {
			errno = EIO;
			return 0;
		}
	}
	if (metadata(output, &st) < 0) return 0;

	const char *p = filename;
	while (*p) {
		/* Slashes including a trailing slash require a directory. */
		if (!S_ISDIR(st.st_mode)) goto notdir;
		while (*p == '/') p++;
		if (!*p) break;
		const char *end = strchr(p, '/');
		if (!end) end = p + strlen(p);
		size_t n = end - p;
		if (n == 1 && p[0] == '.') {
			p = end;
			continue;
		}
		if (n == 2 && p[0] == '.' && p[1] == '.') {
			while (used > 1 && output[used-1] != '/') used--;
			if (used > 1) used--;
			output[used] = 0;
		} else {
			size_t separator = used > 1;
			if (separator > DUNIT_PATH_CAP - used ||
			    n > DUNIT_PATH_CAP - used - separator) goto toolong;
			if (separator) output[used++] = '/';
			memcpy(output + used, p, n);
			used += n;
			output[used] = 0;
		}
		if (metadata(output, &st) < 0) return 0;
		p = end;
	}
	/* POSIX caller-supplied storage is PATH_MAX bytes. Never publish a
	 * partially traversed or failed result to the caller. */
	return resolved ? memcpy(resolved, output, used+1) : strdup(output);

notdir:
	errno = ENOTDIR;
	return 0;
toolong:
	errno = ENAMETOOLONG;
	return 0;
}
