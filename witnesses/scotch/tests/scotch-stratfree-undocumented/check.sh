#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# SCOTCH_stratFree() is declared in scotch.h: it frees a strategy and leaves
# it as SCOTCH_stratInit() does, ready to be set again or to stand for the
# default strategy. The user's manual gives every routine of the library its
# synopsis, "void SCOTCH\_stratExit ( & SCOTCH\_Strat * & straptr)" for the
# routine next to this one. This script checks that the manual has the
# synopsis of SCOTCH_stratFree(): the name of the routine followed by its
# parameters, in the section of the routine or in the one of another.
#
# Usage: check.sh tree

tree=$1
header=$tree/include/scotch.h
manual=$tree/doc/src/scotch

if [ ! -r "$header" ] || [ ! -r "$manual/s_l.tex" ]; then
  echo "check.sh: cannot read $header or $manual/s_l.tex"
  exit 77
fi

# Comments removed, the routine must be a declaration of the header.
if ! sed -e 's|/\*.*\*/||g' "$header" | grep -q 'SCOTCH_stratFree *('; then
  echo "check.sh: SCOTCH_stratFree() is not declared in scotch.h: nothing to document"
  exit 0
fi

# TeX comments, line breaking hints and escapes are removed, so that the
# name reads as in C; a synopsis has its opening parenthesis after the name.
if cat "$manual"/*.tex | sed -e 's/\([^\\]\)%.*$/\1/' -e 's/^%.*$//' -e 's/\\lbt//g' -e 's/\\_/_/g' | grep -q 'SCOTCH_stratFree *('; then
  exit 0
fi

echo "check.sh: SCOTCH_stratFree() is declared in scotch.h and has no synopsis in the manual ($(grep -c 'subsubsection{{\\tt SCOTCH\\_strat' "$manual/s_l.tex") sections for the other SCOTCH_strat routines in doc/src/scotch/s_l.tex)"
exit 1
