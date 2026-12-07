#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# A function that scotch.h or ptscotch.h declares (their sources are
# src/libscotch/library.h and library_pt.h) is documented in the Scotch or
# in the PT-Scotch user's guide: doc/src/scotch/s_l.tex or
# doc/src/ptscotch/p_l.tex has its section, "\subsubsection{... name ...}",
# or its C synopsis, a table that begins with "type name ( &".
#
# The declaration is looked up in the two headers, then the name in the two
# guides, read without the line-breaking hints (\lbt, \lbo) and the
# backslash of "\_" that TeX wants in a name. A function that the headers
# do not declare has nothing to document.
#
# usage: check.sh <scotch tree> <function>     e.g. SCOTCH_archVar
#        exit 0: documented (or not declared), 1: declared and not
#        documented, 77: the headers or the guides were not found

tree=${1:?usage: check.sh <scotch tree> <function>}
name=${2:?usage: check.sh <scotch tree> <function>}
cd "$tree" 2> /dev/null || { echo "check.sh: $tree: no such directory"; exit 77; }
for f in src/libscotch/library.h src/libscotch/library_pt.h doc/src/scotch/s_l.tex doc/src/ptscotch/p_l.tex; do
  [ -f "$f" ] || { echo "check.sh: $tree/$f: no such file"; exit 77; }
done

where=$(grep -n "[[:space:]*]$name[[:space:]]*(" src/libscotch/library.h src/libscotch/library_pt.h | head -n 1 | cut -d: -f1,2)
[ -n "$where" ] || { echo "$name: not declared in library.h nor in library_pt.h, nothing to document"; exit 0; }

for tex in doc/src/scotch/s_l.tex doc/src/ptscotch/p_l.tex; do
  sed -e 's/\\lb[to] *//g' -e 's/\\_/_/g' "$tex" |
  awk -v name="$name" '
    $0 ~ ("(^|[^A-Za-z0-9_])" name "[ \t]*\\([ \t]*&")                     { found = 1 }
    /\\(sub)*section/ && $0 ~ ("(^|[^A-Za-z0-9_])" name "([^A-Za-z0-9_]|$)") { found = 1 }
    END { exit ! found }' && exit 0
done

echo "$name: declared at $where, no section and no synopsis in s_l.tex nor p_l.tex of doc/src"
exit 1
