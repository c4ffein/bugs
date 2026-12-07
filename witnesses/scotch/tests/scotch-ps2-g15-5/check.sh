#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> <test_graph_order_load program> <test directory>
#
# The user's manual and SCOTCH_graphOrderLoad() must agree on whether the
# lines of an ordering file may come in any order.
#
# Loads the ordering file shuffled.ord, the lines of which are valid but
# not sorted by vertex, with the program. If it is loaded as the ordering
# it holds, fine: the library does what the manual says, or more. If it is
# refused, the section "Ordering files" of the manual
# (doc/src/scotch/s_f.tex) must not say that ordering pairs can be stored
# "in any order".
#
# exit 0: the library and the manual agree; 1: the manual allows what the
# library refuses; 77: cannot tell (the same lines, sorted, do not load, or
# the manual has no such section).

tree=${1:?usage: check.sh <scotch tree> <test program> <test directory>}
prog=${2:?usage: check.sh <scotch tree> <test program> <test directory>}
dir=${3:?usage: check.sh <scotch tree> <test program> <test directory>}
man=doc/src/scotch/s_f.tex

load () {                                         # A fix to try is loaded into the program only
  if [ -n "$WITNESS_PRELOAD" ]; then
    LD_PRELOAD=$WITNESS_PRELOAD "$prog" "$dir/p4.grf" "$1" accept
  else
    "$prog" "$dir/p4.grf" "$1" accept
  fi
}

load "$dir/sorted.ord" || { echo "check.sh: the sorted ordering file does not load" >&2; exit 77; }

if load "$dir/shuffled.ord"; then
  echo "an ordering file whose lines are not sorted by vertex is loaded"
  exit 0
fi

[ -f "$tree/$man" ] || { echo "check.sh: no $tree/$man" >&2; exit 77; }

# The text of the section, without TeX comments, on one line.
text=$(awk '
  /^\\subsection\{/ { on = ($0 ~ /^\\subsection\{Ordering files\}/) }
  on {
    line = $0
    gsub (/\\%/, "", line)
    sub (/%.*$/, "", line)
    printf "%s ", line
  }' "$tree/$man" | tr -s ' \t' ' ')
[ -n "$text" ] || { echo "check.sh: no section \"Ordering files\" in $tree/$man" >&2; exit 77; }

case $text in
  *"in any order"*)
    line=$(awk '/^\\subsection\{/ { on = ($0 ~ /^\\subsection\{Ordering files\}/) } on && /in any order/ { print ":" NR; exit }' "$tree/$man")
    echo "$man$line says that ordering pairs can be stored in any order in the file, and SCOTCH_graphOrderLoad() refuses a file whose lines are not sorted by vertex"
    exit 1
    ;;
esac

echo "the manual does not say that the lines of an ordering file can come in any order"
exit 0
