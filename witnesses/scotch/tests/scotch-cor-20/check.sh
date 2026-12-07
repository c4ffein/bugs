#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# Usage: check.sh <tree> standard-streams|longest-line|debug-main1
#
# dummysizes is the program of src/libscotch/ that makes "scotch.h" out
# of "library.h": it copies its input header file to its output header
# file, replacing some words. It is built and used by the Makefiles, which
# always give it two file names. This script runs the one that was built
# in the tree, in the current directory, on a header file in which there
# is nothing to replace, and checks that the copy is the same.
#
#   standard-streams : file names are optional: without them the input is
#                      the standard input and the output the standard
#                      output
#   longest-line     : a line that fills the line buffer, newline and
#                      end of string included, is not a line too long
#   debug-main1      : dummysizes.c compiles with -DSCOTCH_DEBUG_MAIN1,
#                      and the program then does the same work

tree=$1
prog=$tree/src/libscotch/dummysizes
srcf=$tree/src/libscotch/dummysizes.c

fail () {
  echo "check.sh: $*" >&2
  exit 1
}

makevar () {                                      # Value of a variable of Makefile.inc
  sed -n "s/^$1[[:space:]]*=[[:space:]]*//p" "$tree/src/Makefile.inc" | head -n 1
}

[ -f "$srcf" ] || { echo "check.sh: no $srcf" >&2; exit 77; }

printf '/* A header file without anything to replace. */\n\n#define NOTHING 0\n' > plain.h

case $2 in
  standard-streams)
    [ -x "$prog" ] || { echo "check.sh: no $prog" >&2; exit 77; }
    "$prog" < plain.h > none.h 2> none.err
    rc=$?
    [ $rc -eq 0 ] || { tail -n 3 none.err >&2; fail "dummysizes without file names: exit status $rc"; }
    cmp -s plain.h none.h || fail "dummysizes without file names: the standard output is not the copy of the standard input"
    "$prog" plain.h > one.h 2> one.err
    rc=$?
    [ $rc -eq 0 ] || { tail -n 3 one.err >&2; fail "dummysizes with an input file name only: exit status $rc"; }
    cmp -s plain.h one.h || fail "dummysizes with an input file name only: the standard output is not the copy of the file"
    ;;
  longest-line)
    [ -x "$prog" ] || { echo "check.sh: no $prog" >&2; exit 77; }
    size=$(sed -n 's/^#define[[:space:]]*CHARMAX[[:space:]]*\([0-9][0-9]*\).*/\1/p' "$srcf" | head -n 1)
    [ -n "$size" ] || fail "no CHARMAX in dummysizes.c"
    awk -v n=$((size - 2)) 'BEGIN { for (i = 0; i < n; i ++) printf "x"; printf "\n" }' > long.h
    "$prog" long.h long_out.h 2> long.err
    rc=$?
    [ $rc -eq 0 ] || { tail -n 3 long.err >&2; fail "a line of $((size - 2)) characters, which fits in the buffer of $size with its newline, is refused: exit status $rc"; }
    cmp -s long.h long_out.h || fail "a line of $((size - 2)) characters is not copied as it is"
    ;;
  debug-main1)
    ccs=$(makevar CCS)
    [ -n "$ccs" ] || { echo "check.sh: no CCS in $tree/src/Makefile.inc" >&2; exit 77; }
    $ccs $(makevar CFLAGS) -DSCOTCH_DEBUG_MAIN1 -DSCOTCH_VERSION_NUM=7 -DSCOTCH_RELEASE_NUM=0 -DSCOTCH_PATCHLEVEL_NUM=0 \
      "$srcf" -o dummysizes_debug $(makevar LDFLAGS) > build.log 2>&1 ||
      { grep -m 3 'error' build.log >&2; fail "dummysizes.c does not compile with -DSCOTCH_DEBUG_MAIN1"; }
    ./dummysizes_debug plain.h debug.h 2> debug.err
    rc=$?
    [ $rc -eq 0 ] || { tail -n 3 debug.err >&2; fail "dummysizes built with -DSCOTCH_DEBUG_MAIN1: exit status $rc"; }
    cmp -s plain.h debug.h || fail "dummysizes built with -DSCOTCH_DEBUG_MAIN1: the output file is not the copy of the input file"
    ;;
  *)
    echo "usage: check.sh <tree> standard-streams|longest-line|debug-main1" >&2
    exit 2
    ;;
esac

exit 0
