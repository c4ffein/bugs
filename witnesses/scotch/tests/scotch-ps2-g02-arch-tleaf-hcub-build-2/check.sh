#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree>      (run in a scratch directory)
#
# The user's manual (doc/src/scotch/s_l.tex) gives a Fortran synopsis,
# "scotchfarchltleaf (", for SCOTCH_archLtleaf(). While it does, the
# library must have the routine: test_scotch_arch_ltleaf_f.c, which calls
# it, is compiled and linked as src/check/Makefile does a test, and run.
#
# exit 0: the program links and passes, or the manual no longer documents
# the routine; 1: the library does not define it, or the program fails;
# 77: the tree has no manual source, or cannot compile a program at all.

tree=${1:?usage: check.sh <scotch tree>}
dir=$(dirname "$0")
manual=$tree/doc/src/scotch/s_l.tex

[ -f "$manual" ] || { echo "check.sh: no $manual" >&2; exit 77; }
grep -q '^scotchfarchltleaf (' "$manual" || exit 0

var () {
  sed -n "s/^$1[ 	]*=[ 	]*//p" "$tree/src/Makefile.inc" | head -n 1
}
cc=$(var CCS)
[ -n "$cc" ] && [ -f "$tree/include/scotch.h" ] ||
  { echo "check.sh: no compiler or no include/scotch.h in $tree" >&2; exit 77; }

if ! $cc $(var CFLAGS) -I"$tree/include" -L"$tree/lib" -Wl,-rpath,"$tree/lib" \
     "$dir/test_scotch_arch_ltleaf_f.c" -o test_scotch_arch_ltleaf_f -lscotch -lscotcherr $(var LDFLAGS) > link.log 2>&1; then
  if grep "undefined reference to .scotchfarchltleaf_" link.log; then
    echo "the manual documents scotchfarchltleaf (s_l.tex:$(grep -n '^scotchfarchltleaf (' "$manual" | cut -d: -f1)), and libscotch does not define it"
    exit 1
  fi
  echo "check.sh: the test program does not build, for another reason:" >&2
  cat link.log >&2
  exit 77
fi

./test_scotch_arch_ltleaf_f
