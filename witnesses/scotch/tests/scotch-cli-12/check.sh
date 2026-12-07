#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> i|v                (run in a scratch directory)
#
# gout draws a graph from its source file and its geometry file. This
# script has it draw a 3 x 3 grid as an Open Inventor file (i) or as a
# VTK file (v), twice: from files numbered from 0 (grid_b0.grf,
# grid_b0.xyz) and from files numbered from 1 (grid_b1.grf, grid_b1.xyz).
# Both file formats refer to a point by its rank, from 0, in the list of
# points of the file, whatever the numbering of the graph. The script
# checks that every reference of the file drawn from base 1 is such a
# rank (or -1, which ends a line in an Inventor file), and that the two
# drawings are the same.
#
# exit 0: they are; 1: they are not; 77: gout does not draw the grid
# numbered from 0 as expected, so that there is nothing to compare with.

tree=${1:?usage: check.sh <scotch tree> i|v}
form=${2:?usage: check.sh <scotch tree> i|v}
here=$(dirname "$0")

[ -x "$tree/bin/gout" ] || { echo "check.sh: no $tree/bin/gout" >&2; exit 77; }

ulimit -c 0

# Prints the first reference to a point that is not valid for the number
# of points of the file, and nothing when all are.

badref () {
  case $form in
    v) awk '
         $1 == "POINTS" { pointnbr = $2 }
         $1 == "CELLS"  { cellnbr = $2; next }
         cellnbr > 0    { cellnbr --
                          for (i = 2; i <= NF; i ++)
                            if (($i < 0) || ($i >= pointnbr)) { printf "point %d in a cell, for %d points numbered from 0", $i, pointnbr; exit }
                          if (NF != $1 + 1) { printf "a cell of %d points announces %d", NF - 1, $1; exit } }' "$1" ;;
    i) awk '
         /^ *point \[/      { inpoint = 1; next }
         inpoint            { pointnbr ++; if ($0 ~ /\]/) inpoint = 0; next }
         /^ *coordIndex \[/ { inindex = 1; next }
         inindex            { if ($0 ~ /\]/) inindex = 0
                              gsub (/[],]/, " ")
                              for (i = 1; i <= NF; i ++) {
                                last = $i
                                if (($i < -1) || ($i >= pointnbr)) { printf "index %d in a line, for %d points numbered from 0", $i, pointnbr; told = 1; exit }
                              } }
         END                { if ((told != 1) && (last != -1)) printf "the last line does not end with -1" }' "$1" ;;
  esac
}

# What does not depend on the names of the input files, nor on the time.

drawing () {
  case $form in
    v) sed '2d' "$1" ;;
    i) grep -v '^#Title: \|^#CreationDate: ' "$1" ;;
  esac
}

for base in 0 1; do
  "$tree/bin/gout" "$here/grid_b$base.grf" "$here/grid_b$base.xyz" /dev/null "base$base.out" -mn "-O$form" > "base$base.log" 2>&1
  status=$?
  cat "base$base.log"
  if grep -q 'runtime error:\|ERROR: AddressSanitizer' "base$base.log"; then
    exit 1
  fi
  if [ $status -ne 0 ] || [ ! -s "base$base.out" ]; then
    echo "gout -O$form, graph numbered from $base: ends with status $status"
    [ $base -eq 0 ] && exit 77
    exit 1
  fi
done

wrong=$(badref base0.out)
if [ -n "$wrong" ] || [ $(drawing base0.out | wc -l) -lt 20 ]; then
  echo "check.sh: gout -O$form, graph numbered from 0: not the file expected ($wrong)" >&2
  exit 77
fi

wrong=$(badref base1.out)
if [ -n "$wrong" ]; then
  echo "gout -O$form, graph numbered from 1: $wrong"
  exit 1
fi
drawing base0.out > base0.txt
drawing base1.out > base1.txt
if ! cmp -s base0.txt base1.txt; then
  echo "gout -O$form: the drawing of the graph numbered from 1 is not the one of the same graph numbered from 0:"
  diff base0.txt base1.txt | head -n 8
  exit 1
fi
echo "gout -O$form: same drawing from base 0 and from base 1, $(wc -l < base1.txt) lines"
exit 0
