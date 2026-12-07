#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# The types of the arguments of the Fortran synopses of the user's guides
# are Fortran types, and they are the types of the parameters of the
# wrappers of src/libscotch/library_*_f.c.
#
# check.sh <tree> form
#   Every type cell of every Fortran synopsis of the two guides is written
#   as the guides write a type: a word, then possibly "*" and a kind (a
#   number, or "{\it num}", "{\it idx}"), then possibly "(*)".
#
# check.sh <tree> kind scotch|ptscotch <routine, lower case, without "scotchf">
#   Each argument of the synopsis of the routine in that guide has the type
#   of the parameter of the wrapper at the same position:
#     SCOTCH_Num  integer*{\it num}       int, MPI_Fint  integer
#     SCOTCH_Idx  integer*{\it idx}       double         doubleprecision
#     char        character               SCOTCH_GraphPart2  integer*1 or character
#     any other SCOTCH_ type (an opaque structure)       doubleprecision
#   and is an array, "(*)", when the wrapper takes a pointer to constant
#   data that it hands over without ever reading "*parameter": the C routine
#   takes its input scalars by value, so that this can only be an array.
#
# exit 0: they agree, 1: they do not, 77: nothing to compare

tree=${1:?usage: check.sh <scotch tree> form | kind scotch|ptscotch <routine>}

# The rows of the Fortran synopses of manual $1 (of routine $2 only, when
# given), one "routine<TAB>line<TAB>argument<TAB>type" a line. A Fortran
# synopsis is a table that begins with "name ( &", the name in lower case.
docrows () {
  awk -v want="$2" '
    /^[a-z][a-z0-9\\_]* \([ \t]*&/ {
      name = $1; gsub (/\\_/, "_", name)
      on = (want == "" || name == "scotchf" want)
    }
    on && /\\end\{tabular\}/ { on = 0 }
    on {
      n = split ($0, cell, "&")
      if (n < 3) next
      arg = cell[n]; type = cell[n - 1]
      gsub (/\\\\|[,)]|[ \t]/, "", arg)
      gsub (/^[ \t]+|[ \t]+$/, "", type)
      if (arg != "") print name "\t" NR "\t" arg "\t" type
    }' "$1"
}

if [ "$2" = form ]; then
  for tex in "$tree/doc/src/scotch/s_l.tex" "$tree/doc/src/ptscotch/p_l.tex"; do
    [ -f "$tex" ] || { echo "check.sh: $tex: no such file"; exit 77; }
    docrows "$tex" | awk -F '\t' -v file="${tex#"$tree"/}" '
      {
        type = $4
        sub (/[ \t]*\(\*+\)$/, "", type)          # an array
        if (type !~ /^[a-z]+(\*([0-9]+|\{\\it [a-z]+\}))?$/)
          printf "%s:%d: %s: \"%s\" is not a type, for argument \"%s\"\n", file, $2, $1, $4, $3
      }'
  done > bad.txt
  [ -s bad.txt ] || exit 0
  cat bad.txt
  echo "$(wc -l < bad.txt | tr -d ' ') type cells of the Fortran synopses are not types"
  exit 1
fi

[ "$2" = kind ] || { echo "usage: check.sh <scotch tree> form | kind scotch|ptscotch <routine>"; exit 2; }
name=${4:?usage: check.sh <scotch tree> kind scotch|ptscotch <routine>}
case "$3" in
  scotch)   tex=$tree/doc/src/scotch/s_l.tex ;;
  ptscotch) tex=$tree/doc/src/ptscotch/p_l.tex ;;
  *)        echo "check.sh: $3: scotch or ptscotch"; exit 2 ;;
esac
[ -f "$tex" ] || { echo "check.sh: $tex: no such file"; exit 77; }
src=$(grep -l "^[A-Z0-9_]*, *$name, *(" "$tree"/src/libscotch/library_*_f.c 2>/dev/null | head -n 1)
[ -n "$src" ] || { echo "check.sh: no SCOTCH_FORTRAN wrapper $name in $tree/src/libscotch/library_*_f.c"; exit 77; }

# The parameters of the SCOTCH_FORTRAN wrapper $2 in file $1 that a Fortran
# caller writes (not the string lengths, which come by value), one
# "name<TAB>C type<TAB>Fortran type<TAB>array|" a line.
wrapargs () {
  awk -v name="$2" '
    { sub (/\\$/, ""); text = text $0 "\n" }
    END {
      gsub (/\/\*[^*]*\*+([^\/*][^*]*\*+)*\//, "", text)
      if (! match (text, "SCOTCH_FORTRAN *\\([ \t\n]*[A-Z0-9_]+[ \t\n]*,[ \t\n]*" name "[ \t\n]*,[ \t\n]*\\(")) exit
      text = substr (text, RSTART + RLENGTH)
      list = substr (text, 1, index (text, ")") - 1)
      body = substr (text, index (text, "\n{") + 1)
      body = substr (body, 1, index (body, "\n}"))
      gsub (/\n/, " ", list)
      n = split (list, par, ",")
      for (i = 1; i <= n; i ++) {
        gsub (/^[ \t]+|[ \t]+$/, "", par[i])
        gsub (/[ \t]+/, " ", par[i])
        if (par[i] !~ /[*\]]/) continue
        sub (/ *\[[0-9]*\]$/, "", par[i])
        arg = par[i]; sub (/^.*[ *]/, "", arg)
        type = substr (par[i], 1, length (par[i]) - length (arg)); sub (/ $/, "", type)
        base = type; gsub (/const|restrict|[* ]/, "", base)
        if      (base == "SCOTCH_Num")                 kind = "integer*{\\it num}"
        else if (base == "SCOTCH_Idx")                 kind = "integer*{\\it idx}"
        else if (base == "int" || base == "MPI_Fint")  kind = "integer"
        else if (base == "double")                     kind = "doubleprecision"
        else if (base == "char")                       kind = "character"
        else if (base == "SCOTCH_GraphPart2")          kind = "integer*1|character"
        else if (base ~ /^SCOTCH_[A-Z][A-Za-z0-9]*$/)  kind = "doubleprecision"
        else                                           kind = "?"
        tabl = (type ~ /^const / && body !~ ("\\*[ \t]*" arg "[^A-Za-z0-9_]")) ? "array" : ""
        print arg "\t" type "\t" kind "\t" tabl
      }
    }' "$1"
}

docrows  "$tex" "$name" > doc.txt
wrapargs "$src" "$name" > wrap.txt
[ -s doc.txt ]  || { echo "check.sh: no Fortran synopsis of scotchf$name in $tex"; exit 77; }
[ -s wrap.txt ] || { echo "check.sh: the parameters of $name could not be read in $src"; exit 77; }

awk -F '\t' -v name="scotchf$name" '
  NR == FNR { docnbr ++; doc[FNR] = $3; doctype[FNR] = $4; next }
  {
    i = FNR
    if (i > docnbr || $3 == "?")
      next
    type = doctype[i]
    tabl = sub (/[ \t]*\(\*+\)$/, "", type) ? "array" : ""
    same = 0
    n = split ($3, kind, "|")
    for (k = 1; k <= n; k ++)
      if (kind[k] == type) same = 1
    if (! same) {
      printf "%s: argument %d: \"%s %s\" in the manual, \"%s %s\" in the wrapper, which is %s\n", name, i, doctype[i], doc[i], $2, $1, $3
      bad = 1
    }
    else if ($4 == "array" && tabl == "") {
      printf "%s: argument %d: scalar \"%s %s\" in the manual, array in the wrapper (\"%s %s\", \"*%s\" never read)\n", name, i, doctype[i], doc[i], $2, $1, $1
      bad = 1
    }
  }
  END { exit bad }' doc.txt wrap.txt
