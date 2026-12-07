#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> <test_graph_dump program> <test directory> <graph file>
#
# The C code that the internal graphDump() routine writes for a graph must
# compile, and build that graph.
#
# Dumps the graph with the program, pastes the code after
# test_graph_dump_built.c, compiles the whole in the working directory with
# the compiler and the flags of the tree, and runs it.
#
# exit 0: the code compiles and builds the graph of the file; 1: it does
# not; 77: the graph cannot be dumped at all, or the tree has no
# src/Makefile.inc.

tree=${1:?usage: check.sh <scotch tree> <test program> <test directory> <graph file>}
prog=${2:?usage: check.sh <scotch tree> <test program> <test directory> <graph file>}
dir=${3:?usage: check.sh <scotch tree> <test program> <test directory> <graph file>}
graf=${4:?usage: check.sh <scotch tree> <test program> <test directory> <graph file>}
inc=$tree/src/Makefile.inc

[ -f "$inc" ] || { echo "check.sh: no $inc" >&2; exit 77; }
var () { sed -n "s/^$1[[:space:]]*=[[:space:]]*//p" "$inc" | head -n 1; }
cc=$(var CCS)
cflags=$(var CFLAGS)
ldflags=$(var LDFLAGS)
[ -n "$cc" ] || { echo "check.sh: $inc names no CCS" >&2; exit 77; }

if [ -n "$WITNESS_PRELOAD" ]; then                # A fix to try is loaded into the program that dumps
  LD_PRELOAD=$WITNESS_PRELOAD "$prog" "$graf" dumped.c
else
  "$prog" "$graf" dumped.c
fi || { echo "check.sh: cannot dump $graf" >&2; exit 77; }

cat "$dir/test_graph_dump_built.c" dumped.c > built.c

# shellcheck disable=SC2086
if ! $cc $cflags "-I$tree/include" "-I$tree/src/check" "-L$tree/lib" "-Wl,-rpath,$tree/lib" \
     built.c -o built -lscotch -lscotcherr $ldflags 2> built.log; then
  echo "the code that graphDump() wrote does not compile: $(grep -m 1 'error' built.log | sed 's/^[^:]*built\.c:[0-9:]* *//')"
  exit 1
fi

./built "$graf" || exit 1
echo "the code that graphDump() wrote compiles and builds the graph"
exit 0
