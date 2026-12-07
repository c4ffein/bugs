#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# check.sh <tree> <test program> <graph file> [nodebug]
#
# The trees are not built with the debug macros.  This compiles the one file
# src/libscotch/library_dgraph_band.c of the tree with SCOTCH_DEBUG_LIBRARY1,
# with the MPI compiler and the flags of the tree, into a shared library that
# is loaded before libptscotch, and runs the test program on two processes
# against it, with failalloc.c (built by the runner, named in
# $WITNESS_PRELOAD) making the first allocation that SCOTCH_dgraphBand()
# requests itself fail on both.
#
# With "nodebug", the library of the tree is used as it is.
#
# Exit: that of mpirun; 77 when failalloc is not there or the file cannot be
# compiled here.

tree=$1
test=$2
graf=$3
mode=$4

# The value of a variable of the Makefile.inc of the tree, as make sees it.
makevar () {
  printf 'include %s\n$(info $(%s))\nwitnessvar: ;\n' "$tree/src/Makefile.inc" "$1" | make -s -f - witnessvar
}

ccp=$(makevar CCP)
cflags=$(makevar CFLAGS)
ldflags=$(makevar LDFLAGS)

if [ -z "$WITNESS_PRELOAD" ]; then
  echo "check.sh: no failalloc library in WITNESS_PRELOAD"
  exit 77
fi
preload="$WITNESS_PRELOAD"

if [ "$mode" != "nodebug" ]; then
  if ! $ccp $cflags -DSCOTCH_PTSCOTCH -DSCOTCH_DEBUG_LIBRARY1 -I"$tree/src/libscotch" -I"$tree/include" -shared -fPIC \
       "$tree/src/libscotch/library_dgraph_band.c" -o ./library_dgraph_band_debug.so $ldflags; then
    echo "check.sh: cannot compile library_dgraph_band.c with SCOTCH_DEBUG_LIBRARY1"
    exit 77
  fi
  preload="$preload:$PWD/library_dgraph_band_debug.so"
fi

# A sanitized tree gives a sanitized library: let it define again the global
# variables of the file.
ASAN_OPTIONS="${ASAN_OPTIONS:+$ASAN_OPTIONS:}detect_odr_violation=0"
export ASAN_OPTIONS

mpirun --oversubscribe -np 2 env LD_PRELOAD="$preload" FAILALLOC_FUNC=SCOTCH_dgraphBand FAILALLOC_NTH=0 "$test" "$graf"
