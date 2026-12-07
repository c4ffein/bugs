#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# The Fortran synopsis of scotchfdgraphmapstat in the PT-Scotch user's guide
# lists its arguments in the order in which the wrapper of
# library_dgraph_map_stat_f.c takes them.
#
# Both lists are read from the tree. An argument that the manual names like
# a parameter of the wrapper (the wrapper adds "ptr" to scalars) must be at
# the same position on both sides, and the two lists must be as long.
#
# usage: check.sh <scotch tree>      exit 0: they agree, 1: they do not,
#                                    77: one of the two lists was not found

tree=${1:?usage: check.sh <scotch tree>}
name=dgraphmapstat
tex=$tree/doc/src/ptscotch/p_l.tex
src=$tree/src/libscotch/library_dgraph_map_stat_f.c

for f in "$tex" "$src"; do
  [ -f "$f" ] || { echo "check.sh: $f: no such file"; exit 77; }
done

# The names of the arguments of the Fortran synopsis of scotchf<name>, one a
# line: the last cell of each row of its table.
docargs () {
  awk -v name="scotchf$2" '
    index ($0, name " (") == 1 { on = 1 }
    on {
      row = $0
      if (row ~ /\\end\{tabular\}/) exit
      n = split (row, cell, "&")
      arg = cell[n]
      gsub (/\\\\|[,)]|[ \t]/, "", arg)
      if (n >= 3 && arg != "") print arg
    }' "$1"
}

# The names of the parameters of the SCOTCH_FORTRAN wrapper <name>, one a
# line: the first parenthesized list after "NAME, name,".
wrapargs () {
  awk -v name="$2" '
    { sub (/\\$/, ""); text = text " " $0 }
    END {
      if (! match (text, "SCOTCH_FORTRAN *\\([ \t]*[A-Z0-9_]+[ \t]*,[ \t]*" name "[ \t]*,[ \t]*\\(")) exit
      text = substr (text, RSTART + RLENGTH)
      text = substr (text, 1, index (text, ")") - 1)
      n = split (text, par, ",")
      for (i = 1; i <= n; i ++) {
        sub (/\[[0-9]*\][ \t]*$/, "", par[i])
        sub (/[ \t]+$/, "", par[i])
        sub (/^.*[ \t*]/, "", par[i])
        if (par[i] != "" && par[i] != "void") print par[i]
      }
    }' "$1"
}

doc=$(docargs "$tex" "$name")
wrap=$(wrapargs "$src" "$name")
[ -n "$doc" ]  || { echo "check.sh: no Fortran synopsis of scotchf$name in $tex"; exit 77; }
[ -n "$wrap" ] || { echo "check.sh: no SCOTCH_FORTRAN wrapper $name in $src"; exit 77; }

printf '%s\n' "$doc" > doc.txt
printf '%s\n' "$wrap" > wrap.txt

awk -v name="scotchf$name" '
  NR == FNR { docnbr ++; doc[FNR] = $1; next }
            { wrapnbr ++; wrap[FNR] = $1; key = $1; sub (/ptr$/, "", key); pos[key] = FNR; pos[$1] = FNR }
  END {
    if (docnbr != wrapnbr) {
      printf "%s: the manual lists %d arguments, the wrapper takes %d\n", name, docnbr, wrapnbr
      bad = 1
    }
    for (i = 1; i <= docnbr; i ++) {
      j = pos[doc[i]]
      if (j == "")
        continue
      same ++
      if (j != i) {
        printf "%s: the manual has \"%s\" as argument %d, the wrapper takes \"%s\" as argument %d\n", name, doc[i], i, wrap[j], j
        bad = 1
      }
    }
    if (same == 0) {
      printf "%s: no argument of the manual has the name of a parameter of the wrapper: nothing to compare\n", name
      exit 77
    }
    exit bad
  }' doc.txt wrap.txt
