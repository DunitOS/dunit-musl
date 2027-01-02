#include <dirent.h>
#include <errno.h>

/* Dunit snapshots own a path-derived array, not a native directory fd.
 * Never allocate an upstream fd-backed stream: readdir/closedir expect the
 * different Dunit snapshot layout. Failure leaves the caller's fd alone. */
DIR *fdopendir(int fd)
{
    (void)fd;
    errno = ENOTSUP;
    return 0;
}
