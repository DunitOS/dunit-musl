#include <assert.h>
#include <errno.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "pthread_impl.h"

int dunit_test_register(void (*destroy)(void *), void *object, void *dso);

static struct pthread first, second;
static struct pthread *current = &first;
static size_t live, count;
static int fail_alloc;
static char trace[16];

struct pthread *dunit_test_self(void)
{
	return current;
}

void *dunit_test_alloc(size_t size)
{
	if (fail_alloc) return 0;
	void *ptr = malloc(size);
	assert(ptr);
	live++;
	return ptr;
}

void dunit_test_free(void *ptr)
{
	assert(ptr && live);
	live--;
	free(ptr);
}

static void record(void *object)
{
	assert(count < sizeof trace);
	trace[count++] = *(char *)object;
}

static void register_during_drain(void *object)
{
	record(object);
	static char registered = 'R';
	assert(dunit_test_register(record, &registered, 0) == 0);
}

int main(void)
{
	char a = 'A', b = 'B', c = 'C', q = 'Q', late = 'L', never = 'N';

	/* Empty lanes never reach the provider or its allocator. */
	dunit_cxx_tls_drain(&first.cxx_tls);
	assert(count == 0 && live == 0 && first.cxx_tls.drain == 0);
	assert(dunit_test_register(record, &a, 0) == 0);
	assert(dunit_test_register(register_during_drain, &b, 0) == 0);

	/* Distinct pthread states use independent queues. */
	current = &second;
	assert(dunit_test_register(record, &c, 0) == 0);
	dunit_cxx_tls_drain(&second.cxx_tls);
	assert(count == 1 && trace[0] == 'C' && live == 2);
	current = &first;
	dunit_cxx_tls_drain(&first.cxx_tls);
	assert(count == 4 && !memcmp(trace, "CBRA", count) && live == 0);

	/* Last-worker/process-exit recheck is empty; a late registration
	 * from a POSIX key can re-arm the provider for the second drain. */
	dunit_cxx_tls_drain(&first.cxx_tls);
	assert(count == 4 && first.cxx_tls.drain == 0);
	assert(dunit_test_register(record, &late, 0) == 0);
	dunit_cxx_tls_drain(&first.cxx_tls);
	assert(count == 5 && trace[4] == 'L' && live == 0);

	assert(dunit_test_register(record, &q, 0) == 0);
	fail_alloc = 1;
	assert(dunit_test_register(record, &never, 0) == -1 && errno == ENOMEM);
	assert(live == 1);
	assert(dunit_test_register(0, &never, 0) == -1 && errno == EINVAL);
	dunit_cxx_tls_drain(&first.cxx_tls);
	assert(count == 6 && trace[5] == 'Q' && live == 0);
	assert(!first.cxx_tls.pending && !first.cxx_tls.drain);
}
