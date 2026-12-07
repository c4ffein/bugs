#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# check.sh <tree> <graph file>
#
# Builds, in the current directory, test_scotch_dgraph_halo_debug.c together
# with the tree's dgraph_halo.c compiled under SCOTCH_DEBUG_DGRAPH2, so that
# the debug version of dgraphHaloSync() replaces the one of the library, and
# the allocation shim, and runs the program on 2 processes with the shim
# preloaded.  Exits 0 when the failed halo exchange leaves no memory
# allocated, 77 when the program cannot be built here, and with the status
# of mpirun otherwise.

tree=$1
graf=$2
dir=$(cd "$(dirname "$0")" && pwd)

var () {
  sed -n "s/^$1[ 	]*=[ 	]*//p" "$tree/src/Makefile.inc"
}
CCP=$(var CCP)
CFLAGS=$(var CFLAGS)
LDFLAGS=$(var LDFLAGS)

gcc -O0 -g -fPIC -shared -o allocshim.so "$dir/allocshim.c" -ldl || exit 77
$CCP $CFLAGS -DSCOTCH_PTSCOTCH -DSCOTCH_DEBUG_DGRAPH2 -I"$tree/src/libscotch" -I"$tree/include" \
  -c "$tree/src/libscotch/dgraph_halo.c" -o dgraph_halo.o || exit 77
$CCP $CFLAGS -I"$tree/include" "$dir/test_scotch_dgraph_halo_debug.c" dgraph_halo.o \
  -o test_scotch_dgraph_halo_debug -rdynamic -L"$tree/lib" -Wl,-rpath,"$tree/lib" \
  -lptscotch -lscotch -lptscotcherr $LDFLAGS || exit 77

mpirun --oversubscribe -np 2 env LD_PRELOAD="$PWD/allocshim.so" ./test_scotch_dgraph_halo_debug "$graf"
