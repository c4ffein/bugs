#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> <program>      (run in a scratch directory)
#
# <program> is a sequential program of Scotch which is built (bin/) and
# has a manual page (man/man1/<program>.1.txt). The chapter of the Scotch
# user's manual on the programs, doc/src/scotch/s_p.tex, has one section
# per program or family of programs ("\subsubsection{\texttt{gcv}}",
# "\subsubsection{\texttt{gmap} / \texttt{gpart}}"): one of these headings
# must name the program.
#
# exit 0: the manual has a section for the program; 1: it has none;
# 77: the program is not built, has no manual page, or the chapter is not
# there.

tree=${1:?usage: check.sh <scotch tree> <program>}
prog=${2:?usage: check.sh <scotch tree> <program>}
rel=doc/src/scotch/s_p.tex

[ -f "$tree/$rel" ]                  || { echo "check.sh: no $tree/$rel"; exit 77; }
[ -x "$tree/bin/$prog" ]             || { echo "check.sh: $tree/bin/$prog: not built"; exit 77; }
[ -f "$tree/man/man1/$prog.1.txt" ]  || { echo "check.sh: no $tree/man/man1/$prog.1.txt"; exit 77; }

# The headings of the program sections, the "\_" of LaTeX as "_".
grep -n '^\\subsubsection{' "$tree/$rel" | sed 's/\\_/_/g' > headings.txt
nbr=$(grep -c -e '\\texttt{' -e '{\\tt ' headings.txt)
if [ "$nbr" -lt 5 ]; then
  echo "check.sh: $rel: no program sections found"
  exit 77
fi

found=$(grep -m 1 -F -e "\\texttt{$prog}" -e "{\\tt $prog}" headings.txt)
if [ -n "$found" ]; then
  echo "$rel:${found%%:*}: the section of $prog"
  exit 0
fi
echo "$rel: none of the $nbr program sections is that of $prog, which has a manual page, man/man1/$prog.1.txt"
exit 1
