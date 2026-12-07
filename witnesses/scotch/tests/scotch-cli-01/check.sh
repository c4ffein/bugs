#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# dgpart (and dgmap, which is the same program) takes a mapping strategy
# with its "-m" option, and with "-vs" prints the strategy that it ran.
# This script gives dgpart a complete strategy which is not the default one
# (a sequential greedy bipartitioning of 7 passes at every level, where the
# default strategy is multilevel), on 3 processes, and checks that the
# strategy printed back is the one that was given.
#
# usage: check.sh <scotch tree>
#   exit 0 when the strategy given is the one that was run, 1 when it is not,
#   77 when dgpart is not built

tree=${1:?usage: check.sh <scotch tree>}
graf=$tree/src/check/data/bump.grf
strat='r{sep=q{strat=h{pass=7}},seq=r{sep=h{pass=7}}}'
given='q{strat=h{pass=7}}'                        # What only the strategy given holds

[ -x "$tree/bin/dgpart" ] || { echo "check.sh: $tree/bin/dgpart: not built"; exit 77; }
[ -f "$graf" ]            || { echo "check.sh: $graf: no such file"; exit 77; }

mpirun --oversubscribe -np 3 "$tree/bin/dgpart" 9 "$graf" /dev/null "-m$strat" -vs > run.log 2>&1
rc=$?
cut -c1-300 run.log
if [ $rc -ne 0 ]; then
  echo "check.sh: dgpart exited with status $rc"
  exit 1
fi

line=$(grep '^S[[:space:]]Strat=' run.log)
if [ -z "$line" ]; then
  echo "check.sh: dgpart -vs printed no strategy"
  exit 1
fi
case $line in
  *"$given"*) exit 0 ;;
esac
echo "check.sh: dgpart -m'$strat' ran another strategy than the one given"
exit 1
