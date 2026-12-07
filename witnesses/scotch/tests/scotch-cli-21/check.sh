#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> <program> <argument>      (run in a scratch directory)
#
# <program> is a parallel program of PT-Scotch (dgmap, dgord, dgscat,
# dggath, dgtst) and <argument> one that makes it print its usage or its
# version and stop: "-h", "-V", or "?". The script runs it on 2 processes.
# A program that has called MPI_Init() must call MPI_Finalize() before it
# ends, also when it has nothing to compute: else the launcher reports
# that the job failed, and a script that asks for the version of the
# program gets an error status.
#
# exit 0: the job ends with status 0; 1: it does not; 77: the program is
# not built, or there is no mpirun.

tree=${1:?usage: check.sh <scotch tree> <program> <argument>}
prog=${2:?usage: check.sh <scotch tree> <program> <argument>}
optn=${3:?usage: check.sh <scotch tree> <program> <argument>}

[ -x "$tree/bin/$prog" ]          || { echo "check.sh: $tree/bin/$prog: not built"; exit 77; }
command -v mpirun >/dev/null 2>&1 || { echo "check.sh: no mpirun"; exit 77; }

mpirun --oversubscribe -np 2 "$tree/bin/$prog" "$optn" > run.log 2>&1
rc=$?

# The program did what was asked: its usage or its version is there.
if ! grep -q -i -e 'usage' -e 'version' run.log; then
  tail -n 5 run.log
  echo "check.sh: \"$prog $optn\" prints neither a usage nor a version"
  exit 77
fi
if [ $rc -eq 0 ]; then
  echo "mpirun -np 2 $prog $optn: status 0"
  exit 0
fi
why=$(grep -a -m 1 -o -e 'exited without calling "finalize"' -e 'exiting without calling "finalize"' -e 'without calling "finalize"' run.log | head -n 1)
echo "mpirun -np 2 $prog $optn: status $rc${why:+, a process $why}"
exit 1
