#ifdef __DUNIT_CXX_TLS
#include <errno.h>
#include <stdlib.h>
#include "pthread_impl.h"

struct dunit_cxx_tls_entry {
	struct dunit_cxx_tls_entry *next;
	void (*destroy)(void *);
	void *object;
};

static void drain(struct dunit_cxx_tls *state)
{
	while (state->pending) {
		struct dunit_cxx_tls_entry *entry = state->pending;
		void (*destroy)(void *) = entry->destroy;
		void *object = entry->object;
		state->pending = entry->next;
		free(entry);
		/* The callback may register more TLS for this thread. */
		destroy(object);
	}
	state->drain = 0;
}

int __cxa_thread_atexit_impl(void (*destroy)(void *), void *object, void *dso)
{
	/* Dunit musl keeps dlopen'ed DSOs resident through thread teardown.
	 * An unloading loader would also need to retain the owning DSO. */
	(void)dso;
	if (!destroy) {
		errno = EINVAL;
		return -1;
	}
	struct dunit_cxx_tls_entry *entry = malloc(sizeof *entry);
	if (!entry) {
		errno = ENOMEM;
		return -1;
	}
	struct dunit_cxx_tls *state = &__pthread_self()->cxx_tls;
	entry->destroy = destroy;
	entry->object = object;
	entry->next = state->pending;
	state->pending = entry;
	state->drain = drain;
	return 0;
}
#endif
