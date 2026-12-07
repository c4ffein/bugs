#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# check.sh <tree> <test program> <graph file>
#
# The trees are not built with the debug macros.  This compiles the one file
# src/libscotch/vdgraph_separate_ml.c of the tree with SCOTCH_DEBUG_VDGRAPH2,
# with the MPI compiler and the flags of the tree, into a shared library that
# is loaded before libptscotch, and runs the test program on two processes
# against it.
#
# Exit: that of mpirun; 77 when the file cannot be compiled here.

tree=$1
test=$2
graf=$3

# The value of a variable of the Makefile.inc of the tree, as make sees it.
makevar () {
  printf 'include %s\n$(info $(%s))\nwitnessvar: ;\n' "$tree/src/Makefile.inc" "$1" | make -s -f - witnessvar
}

ccp=$(makevar CCP)
cflags=$(makevar CFLAGS)
ldflags=$(makevar LDFLAGS)

if ! $ccp $cflags -DSCOTCH_PTSCOTCH -DSCOTCH_DEBUG_VDGRAPH2 -I"$tree/src/libscotch" -I"$tree/include" -shared -fPIC \
     "$tree/src/libscotch/vdgraph_separate_ml.c" -o ./vdgraph_separate_ml_debug.so $ldflags; then
  echo "check.sh: cannot compile vdgraph_separate_ml.c with SCOTCH_DEBUG_VDGRAPH2"
  exit 77
fi

# A sanitized tree gives a sanitized library: let it come before the runtime,
# and define again the global variables of the file.
ASAN_OPTIONS="${ASAN_OPTIONS:+$ASAN_OPTIONS:}verify_asan_link_order=0:detect_odr_violation=0"
export ASAN_OPTIONS

mpirun --oversubscribe -np 2 env LD_PRELOAD="$PWD/vdgraph_separate_ml_debug.so" "$test" "$graf"
