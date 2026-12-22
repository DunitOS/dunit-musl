#!/bin/sh
# Exercise the exact provider with simulated pthread state and allocation failure.
# This is a host registry test, not a native startup/exit-order qualification.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
host="$root/tools/dunit/tests/cxx_tls_host"
provider="$root/src/dunit/cxa_thread_atexit.c"
cc=${CC:-cc}
"$cc" -std=c99 -Wall -Wextra -Werror -I"$host" -I"$root/src/internal" \
	-D__DUNIT_CXX_TLS=1 -D__cxa_thread_atexit_impl=dunit_test_register \
	-Dmalloc=dunit_test_alloc -Dfree=dunit_test_free -c "$provider" -o "$tmp/provider.o"
"$cc" -std=c99 -Wall -Wextra -Werror -I"$host" -I"$root/src/internal" \
	"$host/registry.c" "$tmp/provider.o" -o "$tmp/test"
"$tmp/test"
# The native target gate must not enable an export in the host build.
"$cc" -std=c99 -Wall -Wextra -Werror -c "$provider" -o "$tmp/disabled.o"
if nm -g --defined-only "$tmp/disabled.o" | grep -qw __cxa_thread_atexit_impl; then
	echo 'TLS provider was exported without the Dunit target gate' >&2
	exit 1
fi
echo 'Dunit C++ TLS registration, allocation failure, LIFO and rearming passed'
