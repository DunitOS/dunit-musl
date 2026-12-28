#define _GNU_SOURCE
#include "pthread_impl.h"
#include "libc.h"
#include <sys/auxv.h>
#include <stdint.h>

int pthread_getattr_np(pthread_t t, pthread_attr_t *a)
{
	*a = (pthread_attr_t){0};
	a->_a_detach = t->detach_state>=DT_DETACHED;
	a->_a_guardsize = t->guard_size;
	if (t->stack) {
		a->_a_stackaddr = (uintptr_t)t->stack;
		a->_a_stacksize = t->stack_size;
	} else {
		/* Dunit native main stack v1: only the kernel's verified
		 * usable range and unmapped lower guard are authoritative.
		 * These keys mirror dunit/main-stack.h in the OS ABI.
		 * Older kernels without the metadata cannot report bounds. */
		int saved_errno = errno;
		unsigned long version = getauxval(0x44550000);
		uintptr_t base = getauxval(0x44550001);
		size_t size = getauxval(0x44550002);
		size_t guard = getauxval(0x44550003);
		errno = saved_errno;
		if (version != 1 || base < 2*4096 || base % 4096 ||
		    size < 64*1024 || size > 1024*1024 || size % 4096 ||
		    guard != 4096 || base > UINTPTR_MAX - size) {
			*a = (pthread_attr_t){0};
			return ENOTSUP;
		}
		a->_a_stackaddr = base + size;
		a->_a_stacksize = size;
		a->_a_guardsize = guard;
	}
	return 0;
}
