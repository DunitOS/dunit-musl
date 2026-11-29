#include <sys/epoll.h>
#include <signal.h>
#include <time.h>
#include <stdlib.h>
#include <stdint.h>
#include <errno.h>
#include "syscall.h"

/* Dunit port: persistent WaitSet adapter for epoll_create1/ctl/pwait/wait.
 * Backed by WaitSetCreate(112), WaitSetCtl(113), WaitSetPoll(114) using O(ready)
 * kernel dispatch and dunit_wait_abi::Event (24 bytes per returned event). */
#define DUNIT_SYS_WAIT_SET_CREATE 112
#define DUNIT_SYS_WAIT_SET_CTL    113
#define DUNIT_SYS_WAIT_SET_POLL   114

#define DUNIT_WS_DESCRIPTOR 2U
#define DUNIT_WS_READ       1U
#define DUNIT_WS_WRITE      2U
#define DUNIT_WS_HANGUP     4U
#define DUNIT_WS_ERROR      8U
#define DUNIT_WS_ONESHOT    (1U << 30)
#define DUNIT_WS_EDGE       (1U << 31)

struct dunit_wait_event {
	uint64_t token;
	uint32_t events;
	uint32_t reserved;
	uint64_t data;
};

int epoll_create(int size)
{
	if (size <= 0) return __syscall_ret(-EINVAL);
	return epoll_create1(0);
}

int epoll_create1(int flags)
{
	if (flags & ~EPOLL_CLOEXEC) {
		errno = EINVAL;
		return -1;
	}
	int dflags = (flags & EPOLL_CLOEXEC) ? 1 : 0;
	long r = __syscall(DUNIT_SYS_WAIT_SET_CREATE, dflags);
	return __syscall_ret(r);
}

int epoll_ctl(int fd, int op, int fd2, struct epoll_event *ev)
{
	uint32_t devents = 0;
	uint64_t token = 0;
	if (op == EPOLL_CTL_ADD || op == EPOLL_CTL_MOD) {
		if (!ev) {
			errno = EFAULT;
			return -1;
		}
		if (ev->events & (EPOLLIN | EPOLLRDNORM))
			devents |= DUNIT_WS_READ;
		if (ev->events & (EPOLLOUT | EPOLLWRNORM))
			devents |= DUNIT_WS_WRITE;
		if (ev->events & EPOLLONESHOT)
			devents |= DUNIT_WS_ONESHOT;
		if (ev->events & EPOLLET)
			devents |= DUNIT_WS_EDGE;
		token = ev->data.u64;
	} else if (op != EPOLL_CTL_DEL) {
		errno = EINVAL;
		return -1;
	}
	long r = __syscall(DUNIT_SYS_WAIT_SET_CTL, fd, op, DUNIT_WS_DESCRIPTOR,
			   (uint64_t)(unsigned int)fd2, devents, token);
	return __syscall_ret(r);
}

int epoll_pwait(int fd, struct epoll_event *ev, int cnt, int to, const sigset_t *sigs)
{
	if (cnt <= 0 || cnt > 1024) {
		errno = EINVAL;
		return -1;
	}
	if (!ev) {
		errno = EFAULT;
		return -1;
	}
	uint64_t deadline = 0;
	if (to < 0) {
		deadline = UINT64_MAX;
	} else if (to > 0) {
		struct timespec ts;
		if (clock_gettime(CLOCK_MONOTONIC, &ts))
			return -1;
		deadline = (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec
			+ (uint64_t)(unsigned int)to * 1000000ULL;
	}
	struct dunit_wait_event *kbuf = calloc((size_t)cnt, sizeof *kbuf);
	if (!kbuf) {
		errno = ENOMEM;
		return -1;
	}
	long r = __syscall(DUNIT_SYS_WAIT_SET_POLL, fd, kbuf, (size_t)cnt,
			   deadline, sigs, sigs ? _NSIG / 8 : 0);
	if (r >= 0) {
		for (long i = 0; i < r; i++) {
			uint32_t mask = 0;
			uint32_t src = kbuf[i].events;
			if (src & DUNIT_WS_READ)   mask |= EPOLLIN;
			if (src & DUNIT_WS_WRITE)  mask |= EPOLLOUT;
			if (src & DUNIT_WS_HANGUP) mask |= EPOLLHUP;
			if (src & DUNIT_WS_ERROR)  mask |= EPOLLERR;
			ev[i].events = mask;
			ev[i].data.u64 = kbuf[i].token;
		}
	}
	free(kbuf);
	return __syscall_ret(r);
}

int epoll_wait(int fd, struct epoll_event *ev, int cnt, int to)
{
	return epoll_pwait(fd, ev, cnt, to, 0);
}
