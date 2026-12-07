#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# check.sh <tree> <graph file>
#
# Builds, in the current directory, test_dgraph_fold_comm_debug.c together
# with the tree's dgraph_fold_comm.c compiled under SCOTCH_DEBUG_DGRAPH2, so
# that the debug version of dgraphFoldComm() replaces the one of the library,
# and runs it on 2 processes.  Exits 0 when the fold fails cleanly, 77 when
# the program cannot be built here, and with the status of mpirun otherwise.

tree=$1
graf=$2
dir=$(cd "$(dirname "$0")" && pwd)

var () {
  sed -n "s/^$1[ 	]*=[ 	]*//p" "$tree/src/Makefile.inc"
}
CCP=$(var CCP)
CFLAGS=$(var CFLAGS)
LDFLAGS=$(var LDFLAGS)

$CCP $CFLAGS -DSCOTCH_PTSCOTCH -DSCOTCH_DEBUG_DGRAPH2 -I"$tree/src/libscotch" -I"$tree/include" \
  -c "$tree/src/libscotch/dgraph_fold_comm.c" -o dgraph_fold_comm.o || exit 77
$CCP $CFLAGS -I"$tree/include" -I"$tree/src/check" "$dir/test_dgraph_fold_comm_debug.c" dgraph_fold_comm.o \
  -o test_dgraph_fold_comm_debug -rdynamic -L"$tree/lib" -Wl,-rpath,"$tree/lib" \
  -lptscotch -lscotch -lptscotcherr $LDFLAGS || exit 77

mpirun --oversubscribe -np 2 ./test_dgraph_fold_comm_debug "$graf"
