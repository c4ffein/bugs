#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# check.sh <tree>
#
# Checks that the error messages of SCOTCH_dgraphOrderInit() name
# SCOTCH_dgraphOrderInit.  Its only message is for a library built with a
# SCOTCH_Dordering smaller than the internal ordering structure, which no
# build of the tree is: the message cannot be made to appear, so the check
# reads it in the body of the routine, in src/libscotch/library_dgraph_order.c.
#
# Exit: 0 all messages name the routine (or it has none), 1 one names
# another routine, 77 the routine is not in the file.

tree=$1
file="$tree/src/libscotch/library_dgraph_order.c"
rout=SCOTCH_dgraphOrderInit

if [ ! -f "$file" ] || ! grep -q "^$rout (" "$file"; then
  echo "check.sh: no $rout() in $file"
  exit 77
fi

# The calls to errorPrint() between the line "SCOTCH_dgraphOrderInit (" and
# the closing brace of the routine, as "line name", name being the routine
# that the message names: STRINGIFY (name) ": ..." or "name: ...".
awk -v rout="$rout" '
  $0 ~ ("^" rout " \\(") { infunc = 1 }
  infunc && /errorPrint/ {
    name = "?"
    if (match ($0, /STRINGIFY *\([A-Za-z_0-9]+\)/)) {
      name = substr ($0, RSTART, RLENGTH)
      sub (/^STRINGIFY *\(/, "", name)
      sub (/\)$/, "", name)
    }
    else if (match ($0, /errorPrint *\("[A-Za-z_0-9]+:/)) {
      name = substr ($0, RSTART, RLENGTH)
      sub (/^errorPrint *\("/, "", name)
      sub (/:$/, "", name)
    }
    print NR, name
  }
  infunc && /^}/ { exit }
' "$file" > names.txt

o=0
while read line name; do
  if [ "$name" != "$rout" ]; then
    echo "library_dgraph_order.c:$line: $rout() reports its error as \"$name: ...\""
    if ! grep -q "$name *(" "$tree/include/ptscotch.h" "$tree/include/scotch.h"; then
      echo "library_dgraph_order.c:$line: and the library has no routine $name()"
    fi
    o=1
  fi
done < names.txt
exit $o
