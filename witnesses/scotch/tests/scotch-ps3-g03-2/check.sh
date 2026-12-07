#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# Usage: check.sh <tree>
#
# dummysizes is the program of src/libscotch/ that makes "scotch.h" out
# of "library.h": it copies its input header file to its output header
# file, replacing some words. The file name "-" stands for the standard
# input or output; any other name is a file, also when it is one
# character long. This script runs the dummysizes that was built in the
# tree, in the current directory, on an input file "h" in which there is
# nothing to replace and an output file "o", with an empty standard
# input, and checks that "o" is the copy of "h".

tree=$1
prog=$tree/src/libscotch/dummysizes

fail () {
  echo "check.sh: $*" >&2
  exit 1
}

[ -x "$prog" ] || { echo "check.sh: no $prog" >&2; exit 77; }

printf '/* A header file without anything to replace. */\n\n#define NOTHING 0\n' > h

"$prog" h o < /dev/null > stdout.txt 2> stderr.txt
rc=$?
[ $rc -eq 0 ] || { tail -n 3 stderr.txt >&2; fail "dummysizes h o: exit status $rc"; }
[ -f o ] || fail "dummysizes h o: output file \"o\" not created: the standard input was copied to the standard output"
cmp -s h o || fail "dummysizes h o: \"o\" is not the copy of \"h\""
[ -s stdout.txt ] && fail "dummysizes h o: something written to the standard output"

exit 0
