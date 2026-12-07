#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# A Fortran routine that the Scotch user's guide documents exists: the
# routine of a Fortran synopsis of doc/src/scotch/s_l.tex has its
# SCOTCH_FORTRAN wrapper in src/libscotch/library_*_f.c.
#
# The synopsis is looked up in the guide (a table that begins with
# "scotchf<name> ("), then the wrapper in the sources (the line
# "NAME, name, (" that follows "SCOTCH_FORTRAN ("). A routine that the guide
# does not document has nothing to exist for.
#
# usage: check.sh <scotch tree> <routine, lower case, without "scotchf">
#        exit 0: it exists (or is not documented), 1: documented, no wrapper,
#        77: the guide or the sources were not found

tree=${1:?usage: check.sh <scotch tree> <routine>}
name=${2:?usage: check.sh <scotch tree> <routine>}
tex=$tree/doc/src/scotch/s_l.tex

[ -f "$tex" ] || { echo "check.sh: $tex: no such file"; exit 77; }
ls "$tree"/src/libscotch/library_*_f.c > /dev/null 2>&1 || { echo "check.sh: no $tree/src/libscotch/library_*_f.c"; exit 77; }

line=$(grep -i -n "^scotchf$name *(" "$tex" | head -n 1 | cut -d: -f1)
[ -n "$line" ] || { echo "scotchf$name: no synopsis in doc/src/scotch/s_l.tex, nothing to look for"; exit 0; }

upper=$(echo "$name" | tr '[:lower:]' '[:upper:]')
grep -q "^$upper, *$name, *(" "$tree"/src/libscotch/library_*_f.c && exit 0

echo "scotchf$name: synopsis at doc/src/scotch/s_l.tex:$line, no wrapper \"$upper, $name\" in src/libscotch/library_*_f.c"
exit 1
