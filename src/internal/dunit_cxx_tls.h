#ifndef _DUNIT_CXX_TLS_H
#define _DUNIT_CXX_TLS_H

struct dunit_cxx_tls_entry;
struct dunit_cxx_tls {
	struct dunit_cxx_tls_entry *pending;
	/* Set only by a successful registration. Ordinary C startup/exit
	 * need not link the provider or touch an allocator on this path. */
	void (*drain)(struct dunit_cxx_tls *);
};

static inline void dunit_cxx_tls_drain(struct dunit_cxx_tls *state)
{
	if (state->drain) state->drain(state);
}

#endif
