#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# A Fortran wrapper that hands the return value of its C routine back
# through a last argument ("int * const revaptr") has that argument in the
# Fortran synopsis of the user's guide, as an integer.
#
# The wrapper's parameter list is read from src/libscotch/library_*_f.c, the
# synopsis from doc/src/scotch/s_l.tex or doc/src/ptscotch/p_l.tex. The
# position of "revaptr" among the parameters of the wrapper (the string
# lengths that the compiler adds by value do not count) must be the position
# of an integer argument in the synopsis.
#
# usage: check.sh <scotch tree> <routine, lower case, without "scotchf">
#        exit 0: the synopsis has it, 1: it has not, 77: nothing to compare

tree=${1:?usage: check.sh <scotch tree> <routine>}
name=${2:?usage: check.sh <scotch tree> <routine>}

# The arguments of the Fortran synopsis of scotchf$2 in manual $1, one
# "name<TAB>type" a line: the last two cells of each row of its table.
docargs () {
  awk -v name="scotchf$2" '
    index ($0, name " (") == 1 { on = 1 }
    on {
      row = $0
      if (row ~ /\\end\{tabular\}/) exit
      gsub (/\{\\it num\}/, "num", row)
      n = split (row, cell, "&")
      if (n < 3) next
      arg = cell[n]; type = cell[n - 1]
      gsub (/\\\\|[,)]|[ \t]/, "", arg)
      gsub (/^[ \t]+|[ \t]+$/, "", type)
      if (arg != "") print arg "\t" type
    }' "$1"
}

# The parameters of the SCOTCH_FORTRAN wrapper $2 in file $1 that a Fortran
# caller writes, one "name<TAB>type" a line: the pointers of the first
# parenthesized list after "NAME, name,".
wrapargs () {
  awk -v name="$2" '
    { sub (/\\$/, ""); text = text " " $0 }
    END {
      gsub (/\/\*[^*]*\*+([^\/*][^*]*\*+)*\//, "", text)
      if (! match (text, "SCOTCH_FORTRAN *\\([ \t]*[A-Z0-9_]+[ \t]*,[ \t]*" name "[ \t]*,[ \t]*\\(")) exit
      text = substr (text, RSTART + RLENGTH)
      text = substr (text, 1, index (text, ")") - 1)
      n = split (text, par, ",")
      for (i = 1; i <= n; i ++) {
        gsub (/^[ \t]+|[ \t]+$/, "", par[i])
        gsub (/[ \t]+/, " ", par[i])
        if (par[i] !~ /[*\]]/) continue           # by value: a hidden string length
        arg = par[i]; sub (/\[[0-9]*\]$/, "", arg); sub (/^.*[ *]/, "", arg)
        type = substr (par[i], 1, length (par[i]) - length (arg)); sub (/ $/, "", type)
        print arg "\t" type
      }
    }' "$1"
}

src=$(grep -l "^[A-Z0-9_]*, *$name, *(" "$tree"/src/libscotch/library_*_f.c 2>/dev/null | head -n 1)
tex=$(grep -l "^scotchf$name (" "$tree"/doc/src/scotch/s_l.tex "$tree"/doc/src/ptscotch/p_l.tex 2>/dev/null | head -n 1)
[ -n "$src" ] || { echo "check.sh: no SCOTCH_FORTRAN wrapper $name in $tree/src/libscotch/library_*_f.c"; exit 77; }
[ -n "$tex" ] || { echo "check.sh: no Fortran synopsis of scotchf$name in the user's guides of $tree"; exit 77; }

docargs  "$tex" "$name" > doc.txt
wrapargs "$src" "$name" > wrap.txt
[ -s doc.txt ] && [ -s wrap.txt ] || { echo "check.sh: scotchf$name: an argument list could not be read"; exit 77; }

awk -F '\t' -v name="scotchf$name" '
  NR == FNR { docnbr ++; doc[FNR] = $1; doctype[FNR] = $2; next }
            { wrapnbr ++; if ($1 == "revaptr") { reva = FNR; revatype = $2 } }
  END {
    if (reva == 0) {
      printf "%s: the wrapper has no \"revaptr\" parameter: nothing to compare\n", name
      exit 77
    }
    if (reva > docnbr) {
      printf "%s: no argument %d in the manual for the \"%s revaptr\" of the wrapper: the synopsis ends at \"%s %s\"\n", name, reva, revatype, doctype[docnbr], doc[docnbr]
      exit 1
    }
    if (doctype[reva] !~ /^integer/) {
      printf "%s: argument %d is \"%s revaptr\" in the wrapper, the manual has \"%s %s\" there\n", name, reva, revatype, doctype[reva], doc[reva]
      exit 1
    }
  }' doc.txt wrap.txt
