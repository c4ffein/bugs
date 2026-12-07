#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree>      (run in a scratch directory)
#
# Compiles test_scotch_arch_ltleaf.c, which calls SCOTCH_archLtleaf() and
# declares nothing itself, as src/check/Makefile compiles a test: the
# compiler and flags of the tree's Makefile.inc, its include/scotch.h.
# Then runs it. An undeclared function is made an error whatever the
# compiler's default.
#
# exit 0: the program compiles and passes; 1: "scotch.h" does not declare
# SCOTCH_archLtleaf(), or the program fails; 77: the tree cannot compile
# a program at all.

tree=${1:?usage: check.sh <scotch tree>}
dir=$(dirname "$0")

var () {
  sed -n "s/^$1[ 	]*=[ 	]*//p" "$tree/src/Makefile.inc" | head -n 1
}
cc=$(var CCS)
[ -n "$cc" ] && [ -f "$tree/include/scotch.h" ] ||
  { echo "check.sh: no compiler or no include/scotch.h in $tree" >&2; exit 77; }

if ! $cc $(var CFLAGS) -Werror=implicit-function-declaration -I"$tree/include" -L"$tree/lib" -Wl,-rpath,"$tree/lib" \
     "$dir/test_scotch_arch_ltleaf.c" -o test_scotch_arch_ltleaf -lscotch -lscotcherr $(var LDFLAGS) > compile.log 2>&1; then
  if grep "implicit declaration of function .SCOTCH_archLtleaf" compile.log; then
    echo "scotch.h does not declare SCOTCH_archLtleaf()"
    exit 1
  fi
  echo "check.sh: the test program does not compile, for another reason:" >&2
  cat compile.log >&2
  exit 77
fi

./test_scotch_arch_ltleaf
