#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> <dimX> <dimY>      (run in a scratch directory)
#
# "gmk_m2 -e -t <dimX> <dimY>" writes the source graph of a torus in which
# every vertex is linked to its eight neighbours. In a dimension smaller
# than 3 the neighbours of both sides are the same vertices, or the vertex
# itself, and gmk_m2 writes these arcs once, or not at all. This script
# checks that the graph written is a valid source graph file: the number
# of arcs of its header is the number of arcs of its vertex lines, and
# gtst, which loads and checks a graph, accepts it.
#
# exit 0: the file is valid; 1: it is not; 77: gmk_m2 and gtst do not run
# here, even on the plain grid of the same size.

tree=${1:?usage: check.sh <scotch tree> <dimX> <dimY>}
dimx=${2:?usage: check.sh <scotch tree> <dimX> <dimY>}
dimy=${3:?usage: check.sh <scotch tree> <dimX> <dimY>}

for tool in gmk_m2 gtst; do
  [ -x "$tree/bin/$tool" ] || { echo "check.sh: no $tree/bin/$tool" >&2; exit 77; }
done

ulimit -c 0

"$tree/bin/gmk_m2" "$dimx" "$dimy" grid.grf > grid.log 2>&1 &&
  "$tree/bin/gtst" grid.grf >> grid.log 2>&1 ||
  { echo "check.sh: gmk_m2 $dimx $dimy and gtst do not run:" >&2; cat grid.log >&2; exit 77; }

"$tree/bin/gmk_m2" "$dimx" "$dimy" -e -t torus.grf > torus.log 2>&1
status=$?
cat torus.log
if grep -q 'runtime error:\|ERROR: AddressSanitizer' torus.log; then
  exit 1
fi
if [ $status -ne 0 ]; then
  echo "gmk_m2 -e -t $dimx $dimy: ends with status $status"
  exit 1
fi

vertnbr=$(sed -n 2p torus.grf | cut -f1)          # Second line: vertices, arcs
edgenbr=$(sed -n 2p torus.grf | cut -f2)
vertcnt=$(tail -n +4 torus.grf | wc -l)           # From the fourth line on: one vertex a line, its degree first
edgecnt=$(tail -n +4 torus.grf | awk '{ s += $1; if (NF != $1 + 1) bad = 1 } END { print (bad ? -1 : s + 0) }')

if [ "$vertnbr" != $((dimx * dimy)) ] || [ "$vertcnt" != "$vertnbr" ] || [ "$edgecnt" = -1 ]; then
  echo "gmk_m2 -e -t $dimx $dimy: $vertnbr vertices in the header, $vertcnt vertex lines, for $((dimx * dimy)) vertices"
  exit 1
fi
if [ "$edgenbr" != "$edgecnt" ]; then
  echo "gmk_m2 -e -t $dimx $dimy: the header says $edgenbr arcs, the $vertcnt vertex lines hold $edgecnt"
  exit 1
fi

"$tree/bin/gtst" torus.grf > gtst.log 2>&1
status=$?
if [ $status -ne 0 ]; then
  cat gtst.log
  echo "gmk_m2 -e -t $dimx $dimy: gtst refuses the graph written (status $status)"
  exit 1
fi
echo "gmk_m2 -e -t $dimx $dimy: $vertnbr vertices, $edgenbr arcs, accepted by gtst"
exit 0
