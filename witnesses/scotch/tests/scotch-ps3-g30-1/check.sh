#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <built scotch tree> <goal of src/check/Makefile>
#
# Asks make for the commands of one goal of src/check/Makefile ("make
# -n": nothing is run) and reads its gmap commands: graph file, target
# architecture file, output mapping file. A mapping file is named
# "<graph>_<target>.map": when it carries the name of a target file that
# the goal uses (bump_h3.map and h3.tgt), it must be the mapping onto that
# target.
#
# exit 0: the names agree; 1: a mapping file carries the name of another
# target than its own; 77: make cannot list the commands of the goal.

tree=${1:?usage: check.sh <scotch tree> <goal of src/check/Makefile>}
goal=${2:?usage: check.sh <scotch tree> <goal of src/check/Makefile>}
rel=src/check/Makefile

command -v make >/dev/null 2>&1 || { echo "check.sh: no make" >&2; exit 77; }
[ -f "$tree/$rel" ] && [ -f "$tree/src/Makefile.inc" ] || { echo "check.sh: no $rel or no src/Makefile.inc in $tree" >&2; exit 77; }

make -n -C "$tree/src/check" TMPDIR=tmp "$goal" > commands.log 2>&1 ||
  { echo "check.sh: make -n $goal fails:" >&2; tail -n 5 commands.log >&2; exit 77; }

# "<target stem> <map stem> <target file> <map file>" for each gmap command.
awk '
  { prog = 0; npos = 0
    for (i = 1; i <= NF; i ++) {
      if (! prog) { if ($i ~ /(^|\/)gmap$/) prog = 1; continue }
      if ($i ~ /^-/ || $i ~ /^\047/) continue
      pos[++ npos] = $i
    }
    if (prog && npos >= 3) {
      targ = pos[2]; sub (/^.*\//, "", targ); sub (/\.tgt$/, "", targ)
      mapn = pos[3]; sub (/^.*\//, "", mapn); sub (/\.map$/, "", mapn)
      print targ, mapn, pos[2], pos[3]
    }
  }' commands.log > gmap.lst
[ -s gmap.lst ] || { echo "check.sh: the goal $goal runs no gmap" >&2; exit 77; }

awk -v rel="$rel" -v goal="$goal" '
  { targ[NR] = $1; mapn[NR] = $2; tfile[NR] = $3; mfile[NR] = $4 }
  END {
    for (i = 1; i <= NR; i ++)                    # The mapping file of command i ...
      for (j = 1; j <= NR; j ++) {                # ... carries the name of the target of command j
        suffix = "_" targ[j]
        if (j != i && targ[j] != targ[i] && length (mapn[i]) > length (suffix) &&
            substr (mapn[i], length (mapn[i]) - length (suffix) + 1) == suffix) {
          sub (/^.*\//, "", mfile[i])
          print rel ": " goal " writes " mfile[i] ", which carries the name of " targ[j] ".tgt, with the mapping onto " tfile[i]
          status = 1
        }
      }
    if (! status) print rel ": the " NR " mapping files of " goal " carry the name of no other target than their own"
    exit status
  }' gmap.lst
