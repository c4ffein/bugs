#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> <library source file>
#
# The library reports its errors through errorPrint(), which the caller
# can redirect.  This check fails while the given source file of
# libscotch still holds the debugging statement
#     fprintf (stderr, "OUCH\n");
# that was left in two routines (the mesh coarsening one was removed in
# 7.0.17, the one of wgraphPartFm() is still there in 7.0.18).

tree=$1
file=$tree/src/libscotch/$2

if [ ! -f "$file" ]; then
  echo "check: cannot find $file"
  exit 77
fi

if grep -n 'fprintf *(stderr, *"OUCH' "$file"; then
  echo "check: $2 still holds its leftover debugging print"
  exit 1
fi

exit 0
