#include <dirent.h>
#include <errno.h>
#include "__dirent.h"

int dirfd(DIR *d)
{
    if (d->fd < 0) {
        errno = ENOTSUP;
        return -1;
    }
    return d->fd;
}
