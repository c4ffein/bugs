#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# check.sh <tree> <graph file> <number of processes> <ordering strategy>
#
# Builds, in the current directory, the shared program
# test_dgraph_order_strat.c together with the tree's dorder_perm.c compiled
# under SCOTCH_DEBUG_DORDER2, so that the debug version of dorderPerm()
# takes the place of the one of the library, and runs the program: it orders
# the graph with the strategy and asks every process for its part of the
# permutation.  Exits 0 when the ordering and the permutation are computed
# and right, 77 when the program cannot be built here or when the library
# would not call the debug routine, and with the status of mpirun otherwise.

tree=$1
graf=$2
procnbr=$3
strat=$4
dir=$(cd "$(dirname "$0")" && pwd)

var () {
  sed -n "s/^$1[ 	]*=[ 	]*//p" "$tree/src/Makefile.inc"
}
CCP=$(var CCP)
CFLAGS=$(var CFLAGS)
LDFLAGS=$(var LDFLAGS)

$CCP $CFLAGS -DSCOTCH_PTSCOTCH -DSCOTCH_DEBUG_DORDER2 -I"$tree/src/libscotch" -I"$tree/include" \
  -c "$tree/src/libscotch/dorder_perm.c" -o dorder_perm.o || exit 77
$CCP $CFLAGS -DSCOTCH_PTSCOTCH -I"$tree/include" "$dir/../_common/test_dgraph_order_strat.c" dorder_perm.o \
  -o test_dgraph_order_strat -rdynamic -L"$tree/lib" -Wl,-rpath,"$tree/lib" \
  -lptscotch -lscotch -lptscotcherr $LDFLAGS || exit 77

# The library calls the routine of the program only if the program exports
# it and the library reaches its own through its procedure linkage table.
name=$(nm -g --defined-only dorder_perm.o | sed -n 's/^.* T \(.*dorderPerm.*\)$/\1/p')
if [ -z "$name" ] ||
   ! nm -D --defined-only test_dgraph_order_strat | grep -q " T $name\$" ||
   ! readelf -rW "$tree/lib/libptscotch.so" | grep -q "JUMP_SLOT.* $name "; then
  echo "the library would not call the dorderPerm () compiled here"
  exit 77
fi

mpirun --oversubscribe -np "$procnbr" ./test_dgraph_order_strat "$graf" ordering.txt "$strat" > output.txt 2>&1
o=$?
cat output.txt
if [ $o -ne 0 ]; then                             # What the debug routine said, as the last line
  sed -n 's/^.*ERROR: \(dorderPerm: .*\)$/\1/p' output.txt | sort | uniq -c | sed 's/^ *\([0-9]*\) \(.*\)$/\2, on \1 of '"$procnbr"' processes/'
fi
exit $o
