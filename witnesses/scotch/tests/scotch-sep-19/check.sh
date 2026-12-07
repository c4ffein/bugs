#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# check.sh <tree> <test program> <graph file> [nodebug]
#
# The trees are not built with the debug macros. This compiles the one file
# src/libscotch/bgraph_bipart_gg.c of the tree with SCOTCH_DEBUG_BGRAPH2,
# with the compiler and the flags of the tree, into a shared library in the
# working directory, loads it before libscotch and runs the test program
# against it.
#
# With "nodebug", the library of the tree is used as it is: the method then
# does not check the graph it leaves, and the test program fails on every
# release. It is there to show that the check comes from the macro.
#
# Exit: that of the test program; 77 when the file cannot be compiled here.

tree=$1
test=$2
graf=$3
mode=$4

if [ ! -f "$tree/src/Makefile.inc" ] || [ ! -f "$tree/src/libscotch/bgraph_bipart_gg.c" ]; then
  echo "check.sh: no $tree/src/Makefile.inc or no $tree/src/libscotch/bgraph_bipart_gg.c"
  exit 77
fi

# The value of a variable of the Makefile.inc of the tree, as make sees it.
makevar () {
  printf 'include %s\n$(info $(%s))\nwitnessvar: ;\n' "$tree/src/Makefile.inc" "$1" | make -s -f - witnessvar
}

preload="$WITNESS_PRELOAD"

if [ "$mode" != "nodebug" ]; then
  ccs=$(makevar CCS)
  cflags=$(makevar CFLAGS)
  ldflags=$(makevar LDFLAGS)

  # As src/libscotch/Makefile compiles it, with the macro.
  if ! $ccs $cflags -DSCOTCH_DEBUG_BGRAPH2 -I"$tree/src/libscotch" -I"$tree/include" -shared -fPIC \
       "$tree/src/libscotch/bgraph_bipart_gg.c" -o ./bgraph_bipart_gg_debug.so $ldflags > cc.log 2>&1; then
    cat cc.log
    echo "check.sh: cannot compile bgraph_bipart_gg.c with SCOTCH_DEBUG_BGRAPH2"
    exit 77
  fi
  preload="${preload:+$preload:}$PWD/bgraph_bipart_gg_debug.so"
  if grep -q -e '-fsanitize=[a-z,]*address' "$tree/src/Makefile.inc"; then # Its run-time library must come first
    preload=$($ccs -print-file-name=libasan.so):$preload
  fi
fi

# A sanitized tree gives a sanitized library: let it define again the global
# variables of the file.
ASAN_OPTIONS="${ASAN_OPTIONS:+$ASAN_OPTIONS:}detect_odr_violation=0"
export ASAN_OPTIONS

LD_PRELOAD="$preload" "$test" "$graf"
