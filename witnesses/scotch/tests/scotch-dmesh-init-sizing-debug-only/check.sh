#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# The size checks of SCOTCH_dmeshInit() compare types of the library with
# one another: they can only fail in a library that was not built
# consistently. This script makes such a library: it compiles
# src/libscotch/library_dmesh.c of the tree, with the MPI compiler and the
# flags of src/Makefile.inc and without any debug macro, against a copy of
# ptscotch.h in which SCOTCH_Dmesh is of one double only, into a shared
# object that is preloaded over libptscotch. The test program is then run
# on one process against it.
#
# usage: check.sh <scotch tree> <test program>
#   exit code of the test program, or 77 when the object cannot be built

tree=${1:?usage: check.sh <scotch tree> <test program>}
test=${2:?usage: check.sh <scotch tree> <test program>}
src=$tree/src/libscotch/library_dmesh.c
hdr=$tree/include/ptscotch.h

for f in "$src" "$hdr" "$tree/src/Makefile.inc"; do
  [ -f "$f" ] || { echo "check.sh: $f: no such file"; exit 77; }
done

# library_dmesh.c includes "ptscotch.h": the one of its own directory first.
cp "$src" library_dmesh.c
awk '
  /^} SCOTCH_Dmesh;/ { found = sub (/dummy\[[0-9]+\]/, "dummy[1]", prev) }
  NR > 1             { print prev }
                     { prev = $0 }
  END                { print prev; exit (found ? 0 : 1) }' "$hdr" > ptscotch.h ||
  { echo "check.sh: no SCOTCH_Dmesh structure in $hdr"; exit 77; }

cat > build.mk <<'END'
include $(TREE)/src/Makefile.inc

library_dmesh_small.so : library_dmesh.c ptscotch.h
	$(CCP) $(CFLAGS) -DSCOTCH_PTSCOTCH -I. -I$(TREE)/src/libscotch -I$(TREE)/include -fPIC -shared library_dmesh.c -o $(@)
END
if ! make -s -f build.mk TREE="$tree" library_dmesh_small.so > build.log 2>&1; then
  cat build.log
  echo "check.sh: library_dmesh.c does not build against the smaller SCOTCH_Dmesh"
  exit 77
fi

preload=$PWD/library_dmesh_small.so
if grep -q -e '-fsanitize=[a-z,]*address' "$tree/src/Makefile.inc"; then # Its run-time library must come first
  preload=$(${CC:-gcc} -print-file-name=libasan.so):$preload
fi

mpirun --oversubscribe -np 1 env LD_PRELOAD="$preload" "$test"
