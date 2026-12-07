#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree>      (run in a scratch directory)
#
# The usage text of gscat ("gscat -h") has a line for its "-i" option,
# which makes the parts of the scattered graph imbalanced. This script
# writes the option as that line does, with 2 in place of a "<…>"
# parameter if the line has one, and scatters a graph of 16 vertices in 3
# parts with it: gscat must take the option that its usage text shows.
#
# exit 0: gscat takes the option as its usage text writes it; 1: it refuses
# it; 77: gscat is not built, or its usage text has no "-i" line.

tree=${1:?usage: check.sh <scotch tree>}
graf=$tree/src/check/data/m4x4.grf

[ -x "$tree/bin/gscat" ] || { echo "check.sh: $tree/bin/gscat: not built"; exit 77; }
[ -f "$graf" ]           || { echo "check.sh: $graf: no such file"; exit 77; }

"$tree/bin/gscat" -h > usage.txt 2>&1
line=$(grep -m 1 -E '^[[:space:]]+-i[^[:space:]]*[[:space:]]*:' usage.txt)
if [ -z "$line" ]; then
  cat usage.txt
  echo "check.sh: \"gscat -h\" has no line for the -i option"
  exit 77
fi
shown=$(printf '%s\n' "$line" | sed -e 's/^[[:space:]]*//' -e 's/[[:space:]]*:.*$//')
optn=$(printf '%s\n' "$shown" | sed 's/<[^>]*>/2/g')

# Without the option: the three files must come out, or the check says nothing.
if ! "$tree/bin/gscat" 3 "$graf" 'plain-%r.grf' > plain.log 2>&1 ||
   [ ! -s plain-0.grf ] || [ ! -s plain-1.grf ] || [ ! -s plain-2.grf ]; then
  tail -n 3 plain.log
  echo "check.sh: gscat cannot scatter $graf in 3 parts, even without -i"
  exit 77
fi

"$tree/bin/gscat" 3 "$graf" 'out-%r.grf' "$optn" > run.log 2>&1
rc=$?
if [ $rc -ne 0 ] || [ ! -s out-0.grf ] || [ ! -s out-1.grf ] || [ ! -s out-2.grf ]; then
  sed 's/^[^ ]*\/\(gscat: ERROR:\)/\1/' run.log | tail -n 3
  echo "gscat -h shows \"$shown\", and \"gscat 3 m4x4.grf out-%r.grf $optn\" fails (status $rc)"
  exit 1
fi
echo "gscat -h shows \"$shown\", and \"gscat 3 m4x4.grf out-%r.grf $optn\" writes the 3 parts"
exit 0
