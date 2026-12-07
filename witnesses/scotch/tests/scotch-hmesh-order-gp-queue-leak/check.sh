#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# hmeshOrderGp() checks the numbers it writes in the inverse permutation
# only when it is compiled with SCOTCH_DEBUG_ORDER2, which the trees are
# not. This script compiles src/libscotch/hmesh_order_gp.c of the tree with
# that macro and the flags of src/Makefile.inc into a shared object,
# preloads it over libscotch and runs the test program against it.
#
# usage: check.sh <scotch tree> <test program> valid|invalid
#   exit code of the test program (with a leak checker: non-zero on a
#   leak), or 77 when the debug object cannot be built

tree=${1:?usage: check.sh <scotch tree> <test program> valid|invalid}
test=${2:?usage: check.sh <scotch tree> <test program> valid|invalid}
mode=${3:?usage: check.sh <scotch tree> <test program> valid|invalid}
src=$tree/src/libscotch/hmesh_order_gp.c

for f in "$src" "$tree/src/Makefile.inc"; do
  [ -f "$f" ] || { echo "check.sh: $f: no such file"; exit 77; }
done

cat > build.mk <<'END'
include $(TREE)/src/Makefile.inc

hmesh_order_gp_debug.so : $(TREE)/src/libscotch/hmesh_order_gp.c
	$(CCS) $(CFLAGS) -DSCOTCH_DEBUG_ORDER2 -I$(TREE)/include -I$(TREE)/src/libscotch -fPIC -shared $(<) -o $(@)
END
if ! make -s -f build.mk TREE="$tree" hmesh_order_gp_debug.so > build.log 2>&1; then
  cat build.log
  echo "check.sh: hmesh_order_gp.c does not build with SCOTCH_DEBUG_ORDER2"
  exit 77
fi

preload=$PWD/hmesh_order_gp_debug.so
if grep -q -e '-fsanitize=[a-z,]*address' "$tree/src/Makefile.inc"; then # Its run-time library must come first
  preload=$(${CC:-gcc} -print-file-name=libasan.so):$preload
fi

LD_PRELOAD=$preload "$test" "$mode"
