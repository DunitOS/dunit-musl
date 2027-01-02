# Porting musl to Dunit OS (`x86_64-dunit`, static-first)

This fork ports musl to the **Green Tea Kernel's native ABI** — not a new CPU, a
new **OS**. The kernel takes no Linux syscall numbers and exports no Linux kernel
structs; musl's public headers stay as the portable C facade, and a thin Dunit
adaptation layer translates POSIX flags/`errno`/paths/`stat`/dirents/clocks/
process ops into Dunit contracts. See `DUNIT_OS_TECHNICAL_ROADMAP.md` §M6 in the
`dunit-os` repo.

## The ABI contract (source of truth)

The target ABI is **Dunit Userspace ABI v0**, generated and documented in the
`dunit-os` repo under `abi/`:

- `abi/include/dunit/syscall.h` — `SYS_<NAME>` numbers (NOT Linux numbers)
- `abi/include/dunit/errno.h` — `DUNIT_E<NAME>` (== POSIX errno magnitudes)
- `abi/include/dunit/rights.h` — handle capability bits
- `abi/README.md` — syscall calling convention, errno, process-entry stack
  (argc/argv/envp/**auxv**: AT_PAGESZ/AT_SECURE/AT_RANDOM), ELF contract
  (ELF64 LE `ET_EXEC`, static-first), capability query (`sys_abi_query`)

When this fork is used as `dunit-os/toolchains/dunit-musl`, those headers live at
`../../abi/include/dunit/`. The low-level syscall mechanism already matches:
musl's x86_64 `syscall` instruction convention (`rax`=number, `rdi/rsi/rdx/r10/
r8/r9`=args, `rax`=result) is exactly Dunit's. The port's work is the NUMBERS and
the SEMANTICS, not the instruction.

A reference crt0 that already parses the Dunit initial stack + auxv lives at
`dunit-os/userspace/ctests/crt0.s` — the seed for this port's `crt1`.

## Workflow — thematic commits

Carry the Dunit delta as small, reviewable, themed commits (roadmap M6.2):

| area | scope |
|---|---|
| `build`   | `x86_64-dunit` target, `configure`/`Makefile` wiring, sysroot layout |
| `crt`     | `crt1`/`Scrt1`/`crti`/`crtn` for the Dunit initial stack + auxv |
| `syscall` | Dunit syscall numbers + the `__syscall` thin layer to Dunit's native set |
| `fs`      | `open`/`stat`/dirents/paths → Dunit VFS contracts |
| `vm`      | `mmap`/`mprotect`/`brk` → Dunit VM syscalls |
| `thread`  | TLS (Variant II, already in the ELF/kernel), `clone`/futex → Dunit |
| `signal`  | signal surface (stub to documented `ENOSYS` until the kernel grows it) |
| `ldso`    | `ld-musl-x86_64.so.1` (`/system/lib`), `libc.so`, `dlopen`/`dlsym`, `PT_GNU_RELRO`, dynamic TLS (`DTV`) |

## Rules (roadmap M6.1)

- No fake success. An unimplemented function returns a **documented** `ENOSYS`/
  `ENOTSUP` or is excluded from the declared profile — never a silent fake OK.
- Don't delete temporarily-unsupported subsystems from the tree; exclude them from
  the build profile so they can be restored without re-fetching upstream.
- `x86_64-dunit` is the logical target name — never pass a Dunit binary off as
  `x86_64-linux-musl`.

## Build & test (as the port lands)

Build produces a static `libc.a` for `x86_64-dunit`, installed into the Dunit
sysroot. Conformance is driven from the `dunit-os` repo via `tools/qemu_test.py`:
a static-musl `hello`/`file`/`malloc`/`thread` suite runs on the kernel and is
checked by serial markers (the M6 acceptance target). The existing freestanding
`c_hello` (`dunit-os/userspace/ctests/`) is the no-libc baseline this builds on.

## Native C++ thread destruction

On the Dunit target, libc supplies `__cxa_thread_atexit_impl` for the
paired C++ ABI runtime. It records destructors on the current thread,
in reverse registration order, and reports allocation failure without
scheduling a callback. Threads that never register callbacks do not
acquire an allocator dependency on ordinary exit. Worker teardown drains
before POSIX key destructors; a second drain retires C++ registrations made
by those key callbacks before the TLS is discarded. This does not restart
the POSIX key phase or impose an ordering between arbitrary POSIX keys;
a key callback's late C++ registration cannot be ordered before a notify
hook already dispatched by an earlier key. Normal process exit drains the
calling thread before global exit handlers. It does not drain TLS first
initialized during the global exit-handler or finalizer phase. `_Exit`,
`abort`, `quick_exit` and unsupported pthread cancellation keep their
existing behavior.

The implementation relies on the native loader's existing resident DSO
semantics, not actual unloading at `dlclose`. For the isolated host registry
check, run `sh tools/dunit/test-cxx-tls-registry.sh`; verify ordinary worker
and main teardown, static and native PIE/DSO behavior via the Dunit OS
runtime fixtures before claiming support.

## Current static profile

The port provides native startup/argv/env/static TLS, errno, scalar/buffered
I/O, allocation, files/directories/seek/stat/fsync, clocks/sleep, a pthread
subset, pipes/dup, and direct spawn/wait. Unsupported calls remain in the full
upstream tree and return documented errors. This is not a complete POSIX OS.

- `fdatasync(fd)` delegates to the existing native Fsync operation, which
  commits persistent file data and metadata together. It preserves native
  errors and does not add a separate syscall or authority. Nonpersistent
  backends retain their native Fsync semantics; no durability claim for RAM.
- Open translates access/create/truncate/append/exclusive/nonblocking/CLOEXEC
  flags; unsupported semantics fail explicitly. Fcntl=86 translates descriptor
  flags separately from shared open-description status and duplicates.
- Poll=87 translates bounded native readiness records and absolute monotonic
  deadlines; it waits in kernel queues. select delegates to poll with explicit
  overflow/unsupported-event errors; signal-mask/ppoll support is not claimed.
- Ioctl=88 uses typed, length-checked Dunit operations for terminal geometry,
  pending input and probing. Internal musl ioctl calls use the same adapter;
  Linux requests/termios records do not enter the kernel. Canonical input,
  echo, process groups, baud rates and signal generation are unsupported.
- system(NULL) reports no available command processor; system(command)/popen
  explicitly return ENOSYS until shell policy and signal semantics are defined.
  Architecture backends exclude, but retain, the complete upstream sources.
- Posix_spawn serializes argv/env and ordered open/close/dup2/chdir actions.
  Bit 63 of bounded block length opts into the extension; old calls ignore
  register six. The kernel prepares a private child fd table and ELF before
  publishing it; inherited native capabilities are not granted. The only
  supported spawn attributes are `POSIX_SPAWN_SETSIGDEF` and
  `POSIX_SPAWN_SETSIGMASK`: when either is requested, tag 7 carries the
  64-bit default-disposition set (zero if unspecified), and optional tag 8
  carries the explicit 64-bit child mask. Both records have zero reserved
  words and count against the existing 64-record limit. Signals outside
  the native 64-signal domain are not supported. The kernel applies the
  opt-in signal inheritance only to the new child; no-attribute calls retain
  their original behavior. Other attributes and fchdir fail before creating
  a child. PATH search is userspace, excludes empty/relative components, and
  has no compiled implicit cwd.
- `execve` translates the public C interface to native `Execve=118`; `execv`
  passes the current environment to it without PATH lookup. The bounded
  adapter accepts up to 16 arguments and 16 environment strings (128 bytes
  each) and a 255-byte path. A null `envp` means an empty environment; valid
  callers pass a NULL-terminated `argv` with at least one entry. Errors return
  `-1` and set `errno`; an older Dunit kernel returns `ENOSYS` on valid calls.
  The kernel's v1 scope is unprivileged single-thread static ET_EXEC; dynamic
  targets, scripts, exec-by-fd, fork and broader exec-family behavior are not
  qualified. Raw `SYS_execve` still uses the unsupported three-argument slot.
  `sh tools/dunit/test-execve-adapter.sh` verifies the adapter at the native
  call boundary without running guest code.
- Dunit I/O chunks allow POSIX short transfers. Blocking EAGAIN waits for
  readiness; O_NONBLOCK returns EAGAIN. FILE refill preserves scanf/ungetc
  buffer invariants. tmpfile uses the path adapter and unlink retains an open
  file object until close. Snapshot directories support seek/rewind cookies;
  overflow is explicit. fdopendir and dirfd fail with ENOTSUP; neither
  synthesizes a fake directory fd nor consumes a caller-owned fd. Native Readdir reports
  counted names up to 64 bytes; the POSIX adapter appends its own NUL and
  preserves all 64 bytes. On a kernel with the strict bounded Readdir path,
  an entry that exceeds the wire name capacity fails with EFBIG rather than
  presenting a truncated alias. A fully occupied 1024-entry native snapshot
  remains EOVERFLOW because the path ABI has no continuation token.
- `realpath` walks the actual native cwd and lstat metadata. The current
  backend has no symlink support: normal files/directories are resolved
  component by component, missing intermediate names and non-directories
  fail, and a future observed symlink is rejected until its traversal is
  implemented. Maximum counted pathname is the native 256-byte path
  limit; no Linux readlink fallback or fabricated canonical name.
- Static TLS uses ELF AT_PHDR/AT_PHENT/AT_PHNUM/AT_ENTRY supplied by Dunit
  startup. pthread keeps a private native TID after musl clears its public tid;
  join uses ThreadJoin=30 after clear-child-tid synchronization. Detached exit
  opts into ThreadExit=31 v1 (arg0 high32=1, low32 signed code), including the
  stackless __unmapself path. The kernel releases heavy thread resources after
  HAL escape and retains only joinable status. The OS acceptance test runs
  1000 joins plus 1000 detached workers with TLS/errno/allocation checks.
- Barrier waits route through the native futex dispatcher. pthread_cancel and
  asynchronous cancellation return ENOTSUP without side effects; signals,
  interruption/cancellation points and dynamic TLS remain separate contracts.
- CLOCK_MONOTONIC is elapsed time. CLOCK_REALTIME uses a valid bootloader UTC
  timestamp plus that timebase; a missing timestamp returns an error.
- Static private mmap includes eager file snapshots with explicit EOF bounds;
  shared/COW/demand mappings are not claimed. W+X remains forbidden.
- `getrandom()` and `getentropy()` route through `SYS_getrandom` -> Dunit
  `GetRandom=101` (kernel ChaCha20 CSPRNG). `flags=0` and `GRND_NONBLOCK` (`1`)
  are accepted up to 4096 bytes per call; `GRND_RANDOM`/`GRND_INSECURE` return
  `EINVAL` and `getentropy()` rejects lengths > 256 with `EIO`.
- Dynamic linking (`-dynamic` / `-shared` in `dunit-cc`) builds `libc.so` /
  `/system/lib/ld-musl-x86_64.so.1` (`PT_INTERP`), `PT_GNU_RELRO`, `.init_array`
  / `.fini_array`, `dlopen`/`dlsym`/`dlclose` and multi-threaded `DTV` TLS;
  `dynlink.c` searches `/system/lib`, deduplicates libraries by path when
  `st_dev == 0 && st_ino == 0`, falls back from `pread` to `lseek+read`, and
  uses `AT_SECURE` when `AT_UID..AT_EGID` are absent. Static `ET_EXEC` remains
  the `dunit-cc` default.
- POSIX signals map through `SigAction=102`, `SigProcMask=103`,
  `SigReturn=104`, `SigKill=105`, `SigThreadKill=106`, `SigAltStack=107`,
  `SigPending=108`, and `SigSuspend=109`. `__restore_rt` uses `SigReturn=104`,
  `clock_nanosleep` reports `EINTR` + remaining time, and `waitpid` translates
  signal exits (`WIFSIGNALED`/`WTERMSIG`).
- `epoll_create`, `epoll_create1`, `epoll_ctl`, `epoll_wait`, and `epoll_pwait`
  route through persistent O(ready) kernel WaitSets (`WaitSetCreate=112`,
  `WaitSetCtl=113`, `WaitSetPoll=114`) supporting `EPOLL_CLOEXEC`, `EPOLLET`,
  `EPOLLONESHOT`, and atomic signal-mask swaps.

The Dunit OS repository supplies the QEMU marker contracts and pinned upstream
libc-test subset. Its acceptance record is the source of execution evidence;
code presence and building libc are not runtime proof. Signal/interruption,
fd-backed directory iteration, POSIX ownership
and network objects are outside this declared static subset. F_OK is a real
Stat-based existence check; R/W/X permission queries explicitly fail until the
native permission model can answer them.

## Sysroot isolation and reproducibility

`tools/dunit/build-libc.sh` installs crt/libc/headers and relocatable compiler
wrappers. Headers use -nostdinc; explicit host include roots are refused;
ambient include/library environment is cleared. Linking uses --sysroot and the
selected target lib directory before user -l options (including musl's empty
libm archive), so a host libm cannot be linked accidentally. Compiler support
libgcc is an explicit input. The OS build fingerprints actual source/compiler
inputs, regenerates SDK CMake/Meson/Autoconf cross files and provenance hashes,
and rejects ELF files outside its static profile before packing the initrd.

DELTA.md is regenerated from committed history with tools/dunit/gen-delta.sh.

### Private local packet pairs

Dunit ABI 121 supports `socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0, fds)` only. Both endpoint descriptors are private, packet-oriented, permanently nonblocking and created close-on-exec atomically; only explicit spawn dup actions can pass them to children. `read` and `write` transfer bounded inline packets and `poll` detects readiness. Other pair flag/domain/protocol requests fail closed. No general Unix socket, `sendmsg`/`recvmsg`, or ancillary capability transfer support is claimed. Native QEMU tested with the explicit GIO subprocess launcher; see Wing native-platform proof.

#### Typed inline packet sockets (ABI 122)

The private endpoint type is verified by LocalPacketOp metadata before the native local facade and checked again by each typed I/O operation. Scoped unnamed AF_UNIX metadata (SO_TYPE, SO_DOMAIN, SO_PROTOCOL, SO_ERROR), getsockname/getpeername, sendto/recvfrom with no address, and inline sendmsg/recvmsg with up to 16 iovecs and one atomic <=4096-byte packet are supported. Receive ancillary capacity may be present but contains no descriptors; any request to transmit ancillary data is rejected. Unsupported flags and options fail closed. Existing nonlocal syscall paths are unchanged. The actual GLib GSocket adoption, scatter/gather, readiness source, peer EOF, and ancillary refusal were verified natively using WPE's createPlatformConnection. This is not a general Unix socket or SCM_RIGHTS implementation.
