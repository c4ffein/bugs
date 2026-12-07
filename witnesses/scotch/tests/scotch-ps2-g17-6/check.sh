#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# The MeTiS compatibility library exports a Fortran routine under one name
# with two argument lists: src/libscotchmetis/metis_graph_part_f.c defines
# it once for the MeTiS v3 interface and once for the v5 one, and the build
# makes a library of each (libscotchmetisv3, libscotchmetisv5). The Scotch
# user's guide has a Fortran synopsis for each of these argument lists.
#
# Every definition of the wrapper is read from the source file, every
# synopsis of the routine from doc/src/scotch/s_l.tex. A synopsis fits a
# definition when it has as many arguments and no argument of the same name
# at another position; each definition must have a synopsis that fits.
#
# usage: check.sh <scotch tree> <routine, lower case: metis_partgraphkway>
#        exit 0: every definition has its synopsis, 1: one has none,
#        77: nothing to compare

tree=${1:?usage: check.sh <scotch tree> <routine>}
name=${2:?usage: check.sh <scotch tree> <routine>}
tex=$tree/doc/src/scotch/s_l.tex
src=$tree/src/libscotchmetis/metis_graph_part_f.c
for f in "$tex" "$src"; do
  [ -f "$f" ] || { echo "check.sh: $f: no such file"; exit 77; }
done

# One line per synopsis of the routine: the names of its arguments.
awk -v name="$name" '
  {
    row = $0
    gsub (/\\_/, "_", row)
  }
  index (row, name " (") == 1 { on = 1; list = "" }
  on && /\\end\{tabular\}/    { on = 0; print list }
  on {
    n = split (row, cell, "&")
    arg = cell[n]
    gsub (/\\\\|[,)]|[ \t]/, "", arg)
    if (n >= 3 && arg != "") list = list (list == "" ? "" : " ") arg
  }' "$tex" > doc.txt

# One line per definition of the wrapper: the MeTiS version of the "#if" it
# is under ("any" outside of one), its line, the names of its parameters.
awk -v name="$name" '
  /^#if.*SCOTCH_METIS_VERSION *== *[0-9]/ { vers = $0; sub (/^.*== */, "", vers); sub (/[^0-9].*$/, "", vers) }
  /^#endif/                               { vers = "" }
  on {
    par = $0
    gsub (/\/\*[^*]*\*+([^\/*][^*]*\*+)*\//, "", par)
    last = (par ~ /\)/)
    sub (/[,)].*$/, "", par); sub (/[ \t]+$/, "", par); sub (/^.*[ \t*]/, "", par)
    if (par != "") list = list (list == "" ? "" : " ") par
    if (last) { on = 0; print (vers == "" ? "any" : "v" vers) "\t" line "\t" list }
  }
  $0 ~ ("SCOTCHMETISNAMEFL *\\( *" name " *\\) *, *\\(") { on = 1; list = ""; line = NR }' "$src" > wrap.txt

[ -s wrap.txt ] || { echo "check.sh: no Fortran wrapper $name in $src"; exit 77; }

awk -F '\t' -v name="$name" '
  NR == FNR { docnbr ++; doc[docnbr] = $0; next }
  {
    wrapnbr = split ($3, wrap, " ")
    for (i = 1; i <= wrapnbr; i ++) pos[wrap[i]] = i
    fits = 0; have = ""
    for (d = 1; d <= docnbr && ! fits; d ++) {
      argnbr = split (doc[d], arg, " ")
      have = have (have == "" ? "" : " and ") argnbr
      fits = (argnbr == wrapnbr)
      for (i = 1; i <= argnbr; i ++)
        if ((arg[i] in pos) && pos[arg[i]] != i) fits = 0
    }
    for (i = 1; i <= wrapnbr; i ++) delete pos[wrap[i]]
    if (! fits) {
      printf "  %s wrapper, line %d: %s\n", $1, $2, $3
      printf "%s: the %s wrapper takes %d arguments, %s\n", name, $1, wrapnbr, (docnbr ? "no synopsis of the manual does (it has: " have ")" : "the manual has no synopsis")
      bad = 1
    }
  }
  END { exit bad }' doc.txt wrap.txt
