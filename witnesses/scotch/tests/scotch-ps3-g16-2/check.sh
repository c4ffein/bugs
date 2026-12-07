#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# The section of SCOTCH_graphPartOvlView in the Scotch user's guide.
#
# check.sh <tree> label
#   The label of the section of SCOTCH_graphPartOvl (the \label that follows
#   its heading in doc/src/scotch/s_l.tex) is defined once in the files of
#   the guide, doc/src/scotch/*.tex: a second \label of the same name makes
#   every \ref to it point to the wrong place.
#
# check.sh <tree> synopsis
#   The C synopsis of SCOTCH_graphPartOvlView has the arguments of the
#   prototype of src/libscotch/library.h: as many, and of the same types.
#   The "const" of a parameter itself (of a value, or after the last "*")
#   says nothing to the caller and is not compared; the "const" of what a
#   pointer points to is.
#
# exit 0: right, 1: wrong, 77: nothing to compare

tree=${1:?usage: check.sh <scotch tree> label|synopsis}
dir=$tree/doc/src/scotch
tex=$dir/s_l.tex
[ -f "$tex" ] || { echo "check.sh: $tex: no such file"; exit 77; }

case "$2" in
label)
  label=$(awk '
    on && /\\(sub)*section/ { exit }
    on && /\\label\{/       { sub (/^.*\\label\{/, ""); sub (/\}.*$/, ""); print; exit }
    /\\subsubsection\{.*SCOTCH\\_graphPartOvl\}/ { on = 1 }' "$tex")
  [ -n "$label" ] || { echo "check.sh: the section of SCOTCH_graphPartOvl has no label in $tex"; exit 77; }
  (cd "$dir" && grep -n -F "\\label{$label}" *.tex) > places.txt
  [ "$(wc -l < places.txt)" -eq 1 ] && exit 0
  sed 's/^/  /' places.txt
  printf '%s\n' "\\label{$label} is defined $(wc -l < places.txt | tr -d ' ') times in doc/src/scotch: $(cut -d: -f1,2 places.txt | tr '\n' ' ')"
  exit 1 ;;

synopsis)
  hdr=$tree/src/libscotch/library.h
  [ -f "$hdr" ] || { echo "check.sh: $hdr: no such file"; exit 77; }
  # The synopsis: one "type<TAB>name" a line.
  awk '
    ! on { row = $0; gsub (/\\_/, "_", row); if (row ~ /(^|[ \t])SCOTCH_graphPartOvlView[ \t]*\([ \t]*&/) on = 1 }
    on {
      row = $0
      if (row ~ /\\end\{tabular\}/) exit
      gsub (/\\_/, "_", row)
      n = split (row, cell, "&")
      if (n < 3) next
      arg = cell[n]; type = cell[n - 1]
      gsub (/\\\\|[,)]|[ \t]/, "", arg)
      gsub (/^[ \t]+|[ \t]+$/, "", type); gsub (/[ \t]+/, " ", type)
      print type "\t" arg
    }' "$tex" > doc.txt
  # The prototype: one type a line.
  awk '
    /[ \t]SCOTCH_graphPartOvlView[ \t]*\(/ {
      sub (/^[^(]*\(/, ""); sub (/\).*$/, "")
      n = split ($0, par, ",")
      for (i = 1; i <= n; i ++) {
        gsub (/^[ \t]+|[ \t]+$/, "", par[i]); gsub (/[ \t]+/, " ", par[i])
        print par[i]
      }
      exit
    }' "$hdr" > code.txt
  [ -s doc.txt ]  || { echo "check.sh: no C synopsis of SCOTCH_graphPartOvlView in $tex"; exit 77; }
  [ -s code.txt ] || { echo "check.sh: no prototype of SCOTCH_graphPartOvlView in $hdr"; exit 77; }
  awk -F '\t' '
    # What the type says to the caller: without the "const" of the parameter itself.
    function told (type) {
      if (type ~ /\*/) sub (/\* *const$/, "*", type)
      else             sub (/^const /, "", type)
      return type
    }
    NR == FNR { docnbr ++; doctype[FNR] = $1; doc[FNR] = $2; next }
              { codenbr ++; code[FNR] = $1 }
    END {
      if (docnbr != codenbr) {
        printf "SCOTCH_graphPartOvlView: the manual lists %d arguments, library.h has %d\n", docnbr, codenbr
        exit 1
      }
      for (i = 1; i <= docnbr; i ++)
        if (told(doctype[i]) != told(code[i])) {
          printf "SCOTCH_graphPartOvlView: argument %d, \"%s\", is \"%s\" in the manual, \"%s\" in library.h\n", i, doc[i], doctype[i], code[i]
          bad = 1
        }
      exit bad
    }' doc.txt code.txt ;;

*) echo "usage: check.sh <scotch tree> label|synopsis"; exit 2 ;;
esac
