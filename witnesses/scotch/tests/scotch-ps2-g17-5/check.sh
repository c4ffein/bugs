#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# A Fortran routine that the library exports (a SCOTCH_FORTRAN wrapper of
# src/libscotch/library_*_f.c) has its synopsis in the Scotch or in the
# PT-Scotch user's guide, as the other wrappers have: a table that begins
# with "scotchf<name> (".
#
# The wrapper is looked up in the sources, then its name in the two guides
# (Fortran does not tell upper case from lower case, so neither does the
# search). A wrapper that is no longer in the sources has nothing to
# document.
#
# usage: check.sh <scotch tree> <routine, lower case, without "scotchf">
#        exit 0: documented (or no such wrapper), 1: no synopsis,
#        77: the sources or the guides were not found

tree=${1:?usage: check.sh <scotch tree> <routine>}
name=${2:?usage: check.sh <scotch tree> <routine>}
scotch=$tree/doc/src/scotch/s_l.tex
ptscotch=$tree/doc/src/ptscotch/p_l.tex

ls "$tree"/src/libscotch/library_*_f.c > /dev/null 2>&1 || { echo "check.sh: no $tree/src/libscotch/library_*_f.c"; exit 77; }
for f in "$scotch" "$ptscotch"; do
  [ -f "$f" ] || { echo "check.sh: $f: no such file"; exit 77; }
done

# "file:line" of the wrapper: the line "NAME, name, (" that follows
# "SCOTCH_FORTRAN (".
where=$(cd "$tree" && grep -n "^[A-Z0-9_]*, *$name, *(" src/libscotch/library_*_f.c | head -n 1 | cut -d: -f1,2)
[ -n "$where" ] || { echo "scotchf$name: no such wrapper in src/libscotch/library_*_f.c, nothing to document"; exit 0; }

grep -i -q "^scotchf$name *(" "$scotch" "$ptscotch" && exit 0

echo "scotchf$name: wrapper at $where, no synopsis in s_l.tex nor p_l.tex of doc/src"
exit 1
