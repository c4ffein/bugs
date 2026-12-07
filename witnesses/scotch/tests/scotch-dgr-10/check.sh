#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# check.sh <tree> <test program> <graph file>
#
# Runs the test program on 2 processes with, loaded over the library, the
# tree's dgraph_gather_all.c compiled with -ftrivial-auto-var-init=pattern:
# a local variable that the routine reads before it gave it a value then
# holds a pattern that is neither null nor a valid pointer, whatever the
# previous calls left on the stack.  The allocation that fails is the one of
# FI_FROM, FI_NTH and FI_RANK; the shim comes from the runner
# ($WITNESS_PRELOAD).  Exits 77 when the file cannot be built this way
# here, and with the status of mpirun otherwise.

tree=$1
test=$2
graf=$3

var () {
  sed -n "s/^$1[ 	]*=[ 	]*//p" "$tree/src/Makefile.inc"
}
CCP=$(var CCP)
CFLAGS=$(var CFLAGS)

[ -n "$WITNESS_PRELOAD" ] || { echo "check.sh: no allocation shim to preload"; exit 77; }
$CCP $CFLAGS -ftrivial-auto-var-init=pattern -DSCOTCH_PTSCOTCH -I"$tree/src/libscotch" -shared -fPIC \
  -o dgraph_gather_all.so "$tree/src/libscotch/dgraph_gather_all.c" || exit 77

mpirun --oversubscribe -np 2 \
  env LD_PRELOAD="$PWD/dgraph_gather_all.so:$WITNESS_PRELOAD" FI_FROM="$FI_FROM" FI_NTH="$FI_NTH" FI_RANK="$FI_RANK" \
  "$test" "$graf"
