#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# check.sh <tree> <test program>
#
# The trees are not built with the debug macros.  This compiles the one file
# src/libscotch/bgraph_bipart_st.c of the tree with SCOTCH_DEBUG_BGRAPH2, with
# the compiler and the flags of the tree, into a shared library that is
# loaded before libscotch, and runs the test program against it.
#
# Exit: that of the test program; 77 when the file cannot be compiled here.

tree=$1
test=$2

# The value of a variable of the Makefile.inc of the tree, as make sees it.
makevar () {
  printf 'include %s\n$(info $(%s))\nwitnessvar: ;\n' "$tree/src/Makefile.inc" "$1" | make -s -f - witnessvar
}

ccs=$(makevar CCS)
cflags=$(makevar CFLAGS)
ldflags=$(makevar LDFLAGS)

if ! $ccs $cflags -DSCOTCH_DEBUG_BGRAPH2 -I"$tree/src/libscotch" -I"$tree/include" -shared -fPIC \
     "$tree/src/libscotch/bgraph_bipart_st.c" -o ./bgraph_bipart_st_debug.so $ldflags; then
  echo "check.sh: cannot compile bgraph_bipart_st.c with SCOTCH_DEBUG_BGRAPH2"
  exit 77
fi

# A sanitized tree gives a sanitized library: let it come before the runtime,
# and define again the global variables of the file.
ASAN_OPTIONS="${ASAN_OPTIONS:+$ASAN_OPTIONS:}verify_asan_link_order=0:detect_odr_violation=0"
export ASAN_OPTIONS

LD_PRELOAD="$PWD/bgraph_bipart_st_debug.so" "$test"
