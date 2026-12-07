#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# check.sh bound <tree> <test program>
# check.sh name  <tree>
#
# The checks of SCOTCH_DEBUG_DGRAPH2 in src/libscotch/dgraph_band_grow.c,
# the body of the band and of the growth routines, are not compiled in the
# trees.  This compiles the one file src/libscotch/library_dgraph_grow.c of
# the tree, which includes it to make dgraphGrow2Coll() and
# dgraphGrow2Ptop(), with that macro, the MPI compiler and the flags of the
# tree.
#
# bound : into a shared library that is loaded before libptscotch; the test
#         program then runs against it on two processes, where
#         communication is collective.  The debug check of the send buffer
#         of dgraphGrow2Coll() must let a valid growth pass.
# name  : through the preprocessor only.  Every error message of the two
#         routines must begin with the name of the routine that prints it:
#         "dgraphGrow2Coll: " or "dgraphGrow2Ptop: ".
#
# Exit: 0 when the check passes, 1 when it does not; 77 when the file cannot
# be compiled here or holds no message at all.

mode=$1
tree=$2
test=$3

# The value of a variable of the Makefile.inc of the tree, as make sees it.
makevar () {
  printf 'include %s\n$(info $(%s))\nwitnessvar: ;\n' "$tree/src/Makefile.inc" "$1" | make -s -f - witnessvar
}

ccp=$(makevar CCP)
cflags=$(makevar CFLAGS)
ldflags=$(makevar LDFLAGS)
srcdir="$tree/src/libscotch"

case "$mode" in
  bound)
    if ! $ccp $cflags -DSCOTCH_PTSCOTCH -DSCOTCH_DEBUG_DGRAPH2 -I"$srcdir" -I"$tree/include" -shared -fPIC \
         "$srcdir/library_dgraph_grow.c" -o ./library_dgraph_grow_debug.so $ldflags; then
      echo "check.sh: cannot compile library_dgraph_grow.c with SCOTCH_DEBUG_DGRAPH2"
      exit 77
    fi

    # A sanitized tree gives a sanitized library, loaded before the runtime
    # of the sanitizer and defining again the global variables of the file.
    ASAN_OPTIONS="${ASAN_OPTIONS:+$ASAN_OPTIONS:}verify_asan_link_order=0:detect_odr_violation=0"
    export ASAN_OPTIONS

    mpirun --oversubscribe -np 2 env LD_PRELOAD="$PWD/library_dgraph_grow_debug.so" "$test" || exit 1
    ;;
  name)
    # All the calls of the error routine with a message made of the name of
    # the instance, "dgraphGrow2", and of a second string, one per line.
    if ! $ccp -E -P $cflags -DSCOTCH_PTSCOTCH -DSCOTCH_DEBUG_DGRAPH2 -I"$srcdir" -I"$tree/include" \
         "$srcdir/library_dgraph_grow.c" > ./library_dgraph_grow.i; then
      echo "check.sh: cannot preprocess library_dgraph_grow.c with SCOTCH_DEBUG_DGRAPH2"
      exit 77
    fi
    tr '\n' ' ' < ./library_dgraph_grow.i | grep -o 'errorPrint *( *"dgraphGrow2" *"[^"]*"' > ./messages.txt
    if [ ! -s ./messages.txt ]; then
      echo "check.sh: no error message of dgraphGrow2Coll() and dgraphGrow2Ptop() found"
      exit 77
    fi
    if grep -v -E '"dgraphGrow2" *"(Coll|Ptop): ' ./messages.txt > ./misnamed.txt; then
      sed -e 's/^.*"dgraphGrow2" *"\([^"]*\)"$/check.sh: message "dgraphGrow2\1" does not begin with the name of its routine/' ./misnamed.txt
      exit 1
    fi
    ;;
  *)
    echo "usage: check.sh bound <tree> <test program> | name <tree>"
    exit 77
    ;;
esac

exit 0
