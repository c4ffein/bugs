#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree>      (run in a scratch directory)
#
# libscotch exports SCOTCH_graphMapViewRaw(), next to SCOTCH_graphMapView(),
# SCOTCH_graphRemapView() and SCOTCH_graphRemapViewRaw(). A routine of the
# public interface is declared in "scotch.h": decl_graph_map_view_raw.c,
# which calls it with no declaration of its own, must compile when implicit
# declarations of functions are errors.
#
# exit 0: it compiles; 1: the header does not declare the routine; 77: the
# same file does not compile with SCOTCH_graphMapView() either, or does not
# compile for another reason.

tree=${1:?usage: check.sh <scotch tree>}
dir=$(dirname "$0")

var () {
  sed -n "s/^$1[ 	]*=[ 	]*//p" "$tree/src/Makefile.inc" | head -n 1
}
cc=$(var CCS)
[ -n "$cc" ] && [ -f "$tree/include/scotch.h" ] ||
  { echo "check.sh: no compiler or no include/scotch.h in $tree" >&2; exit 77; }

compile () {                                      # compile <routine>
  $cc $(var CFLAGS) -Werror=implicit-function-declaration -I"$tree/include" -DVIEWROUTINE="$1" \
      -c "$dir/decl_graph_map_view_raw.c" -o "decl_$1.o" > "decl_$1.log" 2>&1
}

if ! compile SCOTCH_graphMapView; then
  echo "check.sh: a caller of SCOTCH_graphMapView() does not compile:" >&2
  cat decl_SCOTCH_graphMapView.log >&2
  exit 77
fi
if ! compile SCOTCH_graphMapViewRaw; then
  if grep "implicit declaration of function .SCOTCH_graphMapViewRaw" decl_SCOTCH_graphMapViewRaw.log; then
    echo "scotch.h does not declare SCOTCH_graphMapViewRaw(), which libscotch exports"
    exit 1
  fi
  echo "check.sh: a caller of SCOTCH_graphMapViewRaw() does not compile, for another reason:" >&2
  cat decl_SCOTCH_graphMapViewRaw.log >&2
  exit 77
fi
exit 0
