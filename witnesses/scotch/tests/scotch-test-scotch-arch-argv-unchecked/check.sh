#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# src/check/test_scotch_arch.c takes one argument, the name of the file it
# writes its architectures to and reads them back from. Run without it, a
# test program says how it is used and fails; it does not hand argv[1],
# which is then null, to fopen().
#
# This script builds test_scotch_arch from the sources of the tree, as
# src/check/Makefile does, and runs it twice under fopennull.c, a preloaded
# fopen() that ends the program with exit code 99 when the file name is
# null: once with a file name, where it must succeed, once without.
#
# usage: check.sh <scotch tree>
#   exit 0: without argument, the program ends without calling fopen (NULL)
#   exit 1: it calls fopen (NULL, ...)
#   exit 77: the program cannot be built, or fails with its argument

tree=${1:?usage: check.sh <scotch tree>}
dir=$(dirname "$0")
src=$tree/src/check/test_scotch_arch.c

for f in "$src" "$tree/src/Makefile.inc"; do
  [ -f "$f" ] || { echo "check.sh: $f: no such file"; exit 77; }
done

cat > build.mk <<'END'
include $(TREE)/src/Makefile.inc

test_scotch_arch : $(TREE)/src/check/test_scotch_arch.c
	$(CCS) $(CFLAGS) -I$(TREE)/include -L$(TREE)/lib $(<) -o $(@) -lscotch -lscotcherr $(LDFLAGS)
END
if ! make -s -f build.mk TREE="$tree" test_scotch_arch > build.log 2>&1; then
  cat build.log
  echo "check.sh: test_scotch_arch does not build"
  exit 77
fi
${CC:-gcc} -O0 -g -fPIC -shared -o fopennull.so "$dir/fopennull.c" -ldl ||
  { echo "check.sh: fopennull.c does not build"; exit 77; }

LD_LIBRARY_PATH=$tree/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}
export LD_LIBRARY_PATH

preload=$PWD/fopennull.so
if grep -q -e '-fsanitize=[a-z,]*address' "$tree/src/Makefile.inc"; then # Its run-time library must come first
  preload=$(${CC:-gcc} -print-file-name=libasan.so):$preload
fi

LD_PRELOAD=$preload ./test_scotch_arch arch.tgt
o=$?
if [ $o != 0 ] || [ ! -s arch.tgt ]; then
  echo "check.sh: test_scotch_arch fails with a file name (exit $o)"
  exit 77
fi

LD_PRELOAD=$preload ./test_scotch_arch
o=$?
if [ $o = 99 ]; then
  echo "check.sh: test_scotch_arch, run without argument, passes argv[1] (null) to fopen()"
  exit 1
fi
echo "check.sh: test_scotch_arch, run without argument, ends (exit $o) without any fopen (NULL)"
exit 0
