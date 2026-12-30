#define _GNU_SOURCE
#include <spawn.h>
#include <signal.h>
#include <errno.h>
#include <string.h>
#include <stdlib.h>
#include "syscall.h"
#include "fdop.h"
#include <stdint.h>
extern hidden int __dunit_oflags(int);

/* Dunit port: posix_spawn maps directly onto the native SpawnArgs syscall — no
 * clone/vfork+exec. argv and envp are packed into one NUL-terminated-string
 * block (argv first, then envp); the kernel loads the ELF with that argv/env
 * and schedules it, returning the child pid. Unsupported actions/attributes
 * fail before creating a child; never mutate the parent's descriptor table. */
#define DUNIT_SYS_SPAWN_ARGS 79
#define DUNIT_SPAWN_SIGNAL_DEFAULTS 7
#define DUNIT_SPAWN_SIGNAL_MASK 8

/* Dunit's x86-64 signal ABI has 64 signal bits. Musl's larger sigset_t
 * includes unspecified padding beyond _NSIG-1 (sigemptyset/sigfillset do
 * not initialize that padding), so never read or forward those bytes. */
_Static_assert(_NSIG <= 65 && sizeof(unsigned long) == sizeof(uint64_t),
    "Dunit SpawnArgs signal bitset must fit the native ABI");

static void encode_signal_record(char *out, uint32_t tag, uint64_t bits)
{
    uint32_t words[6] = { tag, (uint32_t)bits, (uint32_t)(bits >> 32), 0, 0, 0 };
    memcpy(out, words, sizeof words);
}

extern char **__environ;

static int dunit_spawn(pid_t *restrict res, const char *path,
	const posix_spawn_file_actions_t *fa,
	const posix_spawnattr_t *attr,
	char *const argv[], char *const envp[])
{
	if (!res || !path || !argv || !argv[0]) return EINVAL;
    int signal_attrs = attr ? attr->__flags : 0;
    if (attr && (attr->__fn || (signal_attrs & ~(POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETSIGMASK)))) return ENOSYS;
	if (!envp) envp = __environ;

	int argc = 0;
	size_t total = 0;
	while (argv && argv[argc]) {
		size_t n = strlen(argv[argc]) + 1;
		if (n > 65536 - total) return E2BIG;
		total += n; argc++;
	}
	int envc = 0;
	while (envp && envp[envc]) {
		size_t n = strlen(envp[envc]) + 1;
		if (n > 65536 - total) return E2BIG;
		total += n; envc++;
	}

    size_t string_bytes=total;
    struct fdop *last=fa ? fa->__actions : 0;
    /* Tag 7 explicitly opts the new child in to POSIX signal inheritance;
     * tag 8 is present only for an explicitly requested child mask. No
     * signal metadata is emitted for legacy callers with no attributes. */
    unsigned count = signal_attrs ? 1 + !!(signal_attrs & POSIX_SPAWN_SETSIGMASK) : 0;
    if (total > 65536 - 24 * count) return E2BIG;
    total += 24 * count;
    while(last && last->next) last=last->next;
    for(struct fdop *op=last;op;op=op->prev) {
        if(++count>64)return E2BIG;
        if(op->cmd==FDOP_FCHDIR)return ENOTSUP;
        if(op->cmd<FDOP_CLOSE || op->cmd>FDOP_CHDIR)return EINVAL;
        size_t length=(op->cmd==FDOP_OPEN || op->cmd==FDOP_CHDIR)?strlen(op->path):0;
        if(length>255 || total>65536-24-length)return E2BIG;
        if(op->cmd==FDOP_OPEN && __dunit_oflags(op->oflag)<0)return EOPNOTSUPP;
        total+=24+length;
    }
    char *block = malloc(total ? total : 1);
	if (!block) return ENOMEM;
	size_t off = 0;
	for (int i = 0; i < argc; i++) { size_t n = strlen(argv[i]) + 1; memcpy(block + off, argv[i], n); off += n; }
	for (int i = 0; i < envc; i++) { size_t n = strlen(envp[i]) + 1; memcpy(block + off, envp[i], n); off += n; }

    if (signal_attrs) {
        uint64_t defaults = signal_attrs & POSIX_SPAWN_SETSIGDEF ? attr->__def.__bits[0] : 0;
        encode_signal_record(block + off, DUNIT_SPAWN_SIGNAL_DEFAULTS, defaults);
        off += 24;
        if (signal_attrs & POSIX_SPAWN_SETSIGMASK) {
            encode_signal_record(block + off, DUNIT_SPAWN_SIGNAL_MASK, attr->__mask.__bits[0]);
            off += 24;
        }
    }
    for(struct fdop *op=last;op;op=op->prev) {
        uint32_t words[6]={op->cmd,0,0,0,0,0};
        size_t length=(op->cmd==FDOP_OPEN || op->cmd==FDOP_CHDIR)?strlen(op->path):0;
        if(op->cmd!=FDOP_CHDIR)words[1]=op->fd;
        if(op->cmd==FDOP_DUP2)words[2]=op->srcfd;
        if(op->cmd==FDOP_OPEN){words[3]=__dunit_oflags(op->oflag);words[4]=op->mode;}
        words[5]=length;
        memcpy(block+off,words,24); off+=24;
        if(length){memcpy(block+off,op->path,length);off+=length;}
    }
    long r = __syscall(DUNIT_SYS_SPAWN_ARGS, path, strlen(path), block, off | (1UL<<63), (long)argc, string_bytes);
	free(block);
	if (r < 0) return (int)-r;   /* posix_spawn returns the error number */
	if (res) *res = (pid_t)r;
	return 0;
}

int posix_spawn(pid_t *restrict res, const char *restrict path,
	const posix_spawn_file_actions_t *fa,
	const posix_spawnattr_t *restrict attr,
	char *const argv[restrict], char *const envp[restrict])
{
	return dunit_spawn(res, path, fa, attr, argv, envp);
}
