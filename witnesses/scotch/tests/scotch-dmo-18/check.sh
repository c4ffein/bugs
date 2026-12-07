#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# bdgraphBipartMlCoarsen() turns the "fold" parameter of the multilevel
# method (0, 1 or 2) into a flag for dgraphCoarsen() with a switch.  Every
# value must be handled: for any other value the routine must not go on
# with an uninitialized flag.  The compiler sees it: with optimization it
# warns that 'foldval' may be used uninitialized as long as the switch has
# no default case in the build at hand.
#
# usage: check.sh <tree> release|debug
#   release : the file compiled with the flags of the tree
#   debug   : the same with -DSCOTCH_DEBUG_BDGRAPH2, the debug macro of the module
# Exits 1 if the compiler warns about foldval, 77 if it cannot tell.

tree=$1
mode=$2
file=$tree/src/libscotch/bdgraph_bipart_ml.c

[ -f "$file" ] && [ -f "$tree/src/Makefile.inc" ] || { echo "check.sh: no $file or no Makefile.inc"; exit 77; }

var () {                                          # Value of a variable of Makefile.inc
  sed -n "s/^$1[ 	]*=[ 	]*//p" "$tree/src/Makefile.inc" | head -n 1
}
ccp=$(var CCP)
cflags=$(var CFLAGS)
[ -n "$ccp" ] || { echo "check.sh: no CCP in Makefile.inc"; exit 77; }

case $mode in
  release) macro= ;;
  debug)   macro=-DSCOTCH_DEBUG_BDGRAPH2 ;;
  *)       echo "usage: check.sh <tree> release|debug"; exit 2 ;;
esac

# The analysis needs optimization, and no sanitizer instrumentation in the way.
if ! $ccp $cflags -O2 -fno-sanitize=all -Wmaybe-uninitialized -DSCOTCH_PTSCOTCH $macro \
     -I"$tree/include" -I"$tree/src/libscotch" -c "$file" -o bdgraph_bipart_ml.o 2> warnings.txt; then
  cat warnings.txt
  echo "check.sh: cannot compile bdgraph_bipart_ml.c ($mode)"
  exit 77
fi
if ! grep -q "bdgraphBipartMlCoarsen" "$file"; then
  echo "check.sh: no bdgraphBipartMlCoarsen() in bdgraph_bipart_ml.c"
  exit 77
fi

if grep "'foldval' may be used uninitialized" warnings.txt; then
  echo "check.sh: bdgraphBipartMlCoarsen() can use the folding flag uninitialized in a $mode build: its switch has no default case there"
  exit 1
fi
exit 0
