#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> <target architecture file> <minimum distance>
#                                                  (run in a scratch directory)
#
# atst prints the number of terminals of a target architecture and the
# minimum, the maximum and the average of the distances between two of
# them:
#   A	Terminals	nbr=8
#   A	Distance	min=1	max=1	avg=1	dlt=0
# This script runs atst on an architecture the distances of which are
# known, and checks the minimum it prints. For an architecture of one
# terminal there is no distance to take the minimum of: atst prints 0 for
# the maximum and for the average, and 0 is expected for the minimum too.
#
# exit 0: the minimum printed is the one given; 1: it is not; 77: atst
# does not run here.

tree=${1:?usage: check.sh <scotch tree> <target architecture file> <minimum distance>}
file=${2:?usage: check.sh <scotch tree> <target architecture file> <minimum distance>}
want=${3:?usage: check.sh <scotch tree> <target architecture file> <minimum distance>}

[ -x "$tree/bin/atst" ] || { echo "check.sh: no $tree/bin/atst" >&2; exit 77; }
[ -f "$file" ]          || { echo "check.sh: no $file" >&2; exit 77; }

ulimit -c 0

"$tree/bin/atst" "$file" atst.out > atst.log 2>&1
status=$?
cat atst.log
if grep -q 'runtime error:\|ERROR: AddressSanitizer' atst.log; then
  exit 1
fi
if [ $status -ne 0 ]; then
  echo "check.sh: atst ends with status $status on $(cat "$file")"
  exit 1
fi

line=$(grep '^A[[:space:]]Distance[[:space:]]' atst.out)
if [ -z "$line" ]; then
  echo "check.sh: atst printed no line of distances:"; cat atst.out
  exit 1
fi
distmin=$(printf '%s\n' "$line" | sed -n 's/.*[[:space:]]min=\(-\{0,1\}[0-9][0-9]*\)[[:space:]].*/\1/p')
distmax=$(printf '%s\n' "$line" | sed -n 's/.*[[:space:]]max=\(-\{0,1\}[0-9][0-9]*\)[[:space:]].*/\1/p')

printf '%s\n' "$line"
if [ "$distmin" != "$want" ]; then
  echo "atst $(cat "$file"): minimum distance $distmin printed (maximum $distmax), it is $want"
  exit 1
fi
exit 0
