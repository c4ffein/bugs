#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> compiles|ratio      (run in a scratch directory)
#
# src/check/test_libparmetis.c has code for two versions of the MeTiS
# interface, chosen by SCOTCH_METIS_VERSION as in test_libmetis.c. The
# Makefile only builds it for version 3 (test_libparmetis_v3). Whatever the
# file holds for version 5 must be valid too:
#
#   compiles : the file compiles with -DSCOTCH_METIS_VERSION=5, with the
#              tree's MPI compiler and flags, as it does with 3;
#   ratio    : the imbalance ratios it declares for version 5 ("kbaltab",
#              what the MeTiS v5 interface calls ubvec) are above 1.
#
# exit 0: so it is, or the file has nothing for version 5 any more; 1: it is
# not; 77: the file does not compile for version 3 either, or the tree has
# no MPI compiler.

tree=${1:?usage: check.sh <scotch tree> compiles|ratio}
what=${2:?usage: check.sh <scotch tree> compiles|ratio}
file=$tree/src/check/test_libparmetis.c

var () {
  sed -n "s/^$1[ 	]*=[ 	]*//p" "$tree/src/Makefile.inc" | head -n 1
}
cc=$(var CCP)
[ -n "$cc" ] && [ -f "$file" ] || { echo "check.sh: no MPI compiler (CCP) or no $file" >&2; exit 77; }

compile () {                                      # compile <version> <option>: as the "%_v3 : %.c" rule does, without output file
  $cc $(var CFLAGS) -DSCOTCH_PTSCOTCH -DSCOTCH_METIS_VERSION="$1" -I"$tree/include" "$2" "$file"
}

if ! compile 3 -fsyntax-only > v3.log 2>&1; then
  echo "check.sh: the file does not compile for version 3:" >&2
  cat v3.log >&2
  exit 77
fi

# The file as the compiler sees it for each version, without comments nor
# line markers: when both are the same, there is nothing for version 5.
compile 3 -E 2> /dev/null | grep -v '^#' > v3.i
compile 5 -E 2> /dev/null | grep -v '^#' > v5.i
if cmp -s v3.i v5.i; then
  echo "test_libparmetis.c has no code for version 5"
  exit 0
fi

case $what in
  compiles)
    compile 5 -fsyntax-only > v5.log 2>&1 && exit 0
    grep 'error' v5.log
    echo "test_libparmetis.c does not compile with -DSCOTCH_METIS_VERSION=5"
    exit 1 ;;
  ratio)
    # The initializer of kbaltab, one value per line.
    values=$(tr '\n' ' ' < v5.i | sed -n 's/.*kbaltab *\[[^]]*\] *= *{\([^}]*\)}.*/\1/p' | tr ',' '\n' | tr -d ' ')
    [ -n "$values" ] || { echo "test_libparmetis.c declares no kbaltab for version 5"; exit 0; }
    for value in $values; do
      if ! awk -v v="$value" 'BEGIN { sub (/[fFlL]$/, "", v); exit ((v + 0) > 1.0) ? 0 : 1 }'; then
        echo "test_libparmetis.c declares, for version 5, an imbalance ratio (kbaltab) of $value: a MeTiS ratio is above 1"
        exit 1
      fi
    done
    exit 0 ;;
  *)
    echo "check.sh: compiles or ratio" >&2
    exit 2 ;;
esac
