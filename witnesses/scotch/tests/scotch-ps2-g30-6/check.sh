#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <built scotch tree> <test program of src/check> <name suffix>     (run in a scratch directory)
#
# In a build with a name suffix (SCOTCH_NAME_SUFFIX), every public name of
# scotch.h carries the suffix, types included, and the test programs of
# src/check get the plain names back from ../libscotch/module.h. This
# script generates the scotch.h of such a build with the dummysizes of the
# tree and checks that the compiler accepts the test program with the
# definitions that src/CMakeLists.txt gives then (-DSCOTCH_RENAME
# -DSCOTCH_RENAME_ALL -DSCOTCH_NAME_SUFFIX=<suffix>). Nothing is linked.
# test_scotch_arch.c, which is written for it, is compiled first in the
# same way and must be accepted.
#
# exit 0: the program compiles; 1: it does not; 77: the tree is not
# built, or test_scotch_arch.c does not compile either.

usage="usage: check.sh <scotch tree> <test program of src/check> <name suffix>"
tree=${1:?$usage}
prog=${2:?$usage}
suff=${3:?$usage}
rel=src/check/$prog.c
dummy=$tree/src/libscotch/dummysizes
cc=${CC:-cc}

give_up () {
  echo "check.sh: $1" >&2
  [ -n "$2" ] && tail -n 10 "$2" >&2
  exit 77
}

command -v "$cc" >/dev/null 2>&1 || give_up "no C compiler ($cc)"
[ -f "$tree/$rel" ] || give_up "no $tree/$rel"
[ -x "$dummy" ] || give_up "no $dummy (the tree must be built)"

mkdir include || give_up "cannot write in $(pwd)"
"$dummy" "-s$suff" "$tree/src/libscotch/library.h" include/scotch.h > dummysizes.log 2>&1 ||
  give_up "dummysizes -s$suff fails:" dummysizes.log

compile () {                                      # The file is read where it is: its "../libscotch/" is the one of the tree
  $cc -Drestrict=__restrict -DSCOTCH_RENAME -DSCOTCH_RENAME_ALL "-DSCOTCH_NAME_SUFFIX=$suff" -Iinclude -fsyntax-only "$tree/src/check/$1.c"
}

compile test_scotch_arch > control.log 2>&1 ||
  give_up "src/check/test_scotch_arch.c does not compile with the suffix $suff either:" control.log

if compile "$prog" > cc.log 2>&1; then
  echo "$rel compiles with -DSCOTCH_RENAME_ALL -DSCOTCH_NAME_SUFFIX=$suff"
  exit 0
fi
errs=$(grep -c ' error: ' cc.log)
echo "$(grep ' error: ' cc.log | head -n 1 | sed "s#^$tree/##") ($errs errors with -DSCOTCH_RENAME_ALL -DSCOTCH_NAME_SUFFIX=$suff; test_scotch_arch.c, which includes ../libscotch/module.h, compiles)"
exit 1
