#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> gmap|dgmap      (run in a scratch directory)
#
# With "-q<pwght>", gmap and dgmap compute a clustering, <pwght> being the
# maximum load of a cluster. Their source file has an error message for a
# "-q" which is not followed by this number ("missing parameter after '-q'
# for gmap"). This script takes that message from src/scotch/<program>.c
# and runs the program with a bare "-q": the message that the source file
# has for this case must be the one that comes out.
#
# exit 0: it is; 1: the program says something else; 77: the program is not
# built, or its source file has no such message any more.

tree=${1:?usage: check.sh <scotch tree> gmap|dgmap}
prog=${2:?usage: check.sh <scotch tree> gmap|dgmap}
rel=src/scotch/$prog.c
graf=$tree/src/check/data/bump.grf

[ -x "$tree/bin/$prog" ] || { echo "check.sh: $tree/bin/$prog: not built"; exit 77; }
[ -f "$tree/$rel" ]      || { echo "check.sh: no $tree/$rel"; exit 77; }
[ -f "$graf" ]           || { echo "check.sh: $graf: no such file"; exit 77; }

found=$(grep -n "errorPrint (\"main: missing parameter after '-q'" "$tree/$rel" | head -n 1)
if [ -z "$found" ]; then
  echo "check.sh: $rel has no message for a missing parameter after '-q'"
  exit 77
fi
line=${found%%:*}
mesg=$(printf '%s\n' "$found" | sed 's/^.*errorPrint ("\([^"]*\)".*$/\1/')

echo "cmplt 3" > cmplt3.tgt
case $prog in
  dgmap)
    command -v mpirun >/dev/null 2>&1 || { echo "check.sh: no mpirun"; exit 77; }
    mpirun --oversubscribe -np 1 "$tree/bin/$prog" "$graf" cmplt3.tgt /dev/null -q > run.log 2>&1 ;;
  *)
    "$tree/bin/$prog" "$graf" cmplt3.tgt /dev/null -q > run.log 2>&1 ;;
esac
rc=$?
said=$(tr -d '\000' < run.log | grep -a -m 1 'ERROR: ' | sed 's/^.*ERROR: //')   # MPI_Abort() may leave a NUL in the log
if [ $rc -eq 0 ] || [ -z "$said" ]; then
  tail -n 3 run.log
  echo "check.sh: \"$prog … -q\" is not refused (status $rc)"
  exit 77
fi
if [ "$said" = "$mesg" ]; then
  echo "\"$prog … -q\" says \"$said\""
  exit 0
fi
echo "\"$prog … -q\" says \"$said\", not the \"$mesg\" of $rel:$line"
exit 1
