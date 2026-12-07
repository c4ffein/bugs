#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <built scotch tree>
#
# Every routine that the internal header src/libscotch/mesh_io.h declares
# must be defined by the library.  The check takes the names of the
# prototypes of the header and looks each of them up in the symbols of the
# built libscotch (global or static, with or without the "_SCOTCH" prefix
# of SCOTCH_RENAME).  It fails on a prototype that nothing defines, such
# as the one of meshLoad2().  A tree without the header declares nothing
# and passes.

tree=$1
head=$tree/src/libscotch/mesh_io.h

if [ ! -f "$head" ]; then                         # Header removed: nothing is declared
  exit 0
fi

if   [ -f "$tree/lib/libscotch.so" ]; then
  libr=$tree/lib/libscotch.so
elif [ -f "$tree/lib/libscotch.a" ]; then
  libr=$tree/lib/libscotch.a
else
  echo "check: no built libscotch in $tree/lib"
  exit 77
fi
command -v nm > /dev/null || exit 77

syms=$(nm "$libr" 2> /dev/null | sed -n 's/^.* [TtWw] \(_SCOTCH\)\{0,1\}\([A-Za-z_][A-Za-z0-9_]*\)$/\2/p' | sort -u)
if [ -z "$syms" ]; then
  echo "check: cannot read the symbols of $libr"
  exit 77
fi

names=$(sed -n 's/^[A-Za-z_][A-Za-z0-9_ 	*]*[ 	*]\([A-Za-z_][A-Za-z0-9_]*\)[ 	]*(.*)[ 	]*;.*$/\1/p' "$head")

o=0
for name in $names; do
  if ! echo "$syms" | grep -qx "$name"; then
    echo "check: mesh_io.h declares $name(), which libscotch does not define"
    o=1
  fi
done

exit $o
