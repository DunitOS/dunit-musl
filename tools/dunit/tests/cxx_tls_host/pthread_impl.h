#ifndef DUNIT_TEST_PTHREAD_IMPL_H
#define DUNIT_TEST_PTHREAD_IMPL_H
#include "dunit_cxx_tls.h"

/* Lift the real registration object into the host test without libc TP. */
struct pthread {
	struct dunit_cxx_tls cxx_tls;
};
struct pthread *dunit_test_self(void);
#define __pthread_self dunit_test_self

#endif
