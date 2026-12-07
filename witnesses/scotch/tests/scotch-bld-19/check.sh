#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# libesmumps has two entry points, esmumps() and esmumpsv(), the latter for
# graphs with vertex weights, and one test, "make escheck" in src/check,
# which runs test_libesmumps on a graph without weights and on one with
# weights. This script checks that this test calls esmumpsv(): it runs
# "make escheck" with the Makefile and the test program of the tree, in a
# scratch copy of src/check, the test program being linked with a wrapper
# that says when esmumpsv() is called (esmumpsv_called.c).
#
# usage: check.sh <scotch tree>     (run in a scratch directory)
#
# exit 0: the test calls esmumpsv(); 1: it passes without calling it; 77: it
# cannot be decided here (the test does not build, or fails).

tree=${1:?usage: check.sh <scotch tree>}
dir=$(dirname "$0")
here=$(pwd)

makevar () {                                      # Value of a variable of Makefile.inc
  sed -n "s/^$1[[:space:]]*=[[:space:]]*//p" "$tree/src/Makefile.inc" | tail -1
}

for f in src/Makefile.inc src/check/Makefile src/check/test_libesmumps.c src/check/data/bump_imbal_32.grf lib include; do
  [ -e "$tree/$f" ] || { echo "check.sh: no $tree/$f"; exit 77; }
done
cc=$(makevar CCS)
cflags=$(makevar CFLAGS)
ldflags=$(makevar LDFLAGS)

# What src/check/Makefile reaches: the libraries and the headers of the tree
# by links, its own directory by a copy, in which the test is built.
mkdir -p t/src/check/data || exit 77
ln -s "$tree/include" t/include
ln -s "$tree/lib" t/lib
ln -s "$tree/src/Makefile.inc" t/src/Makefile.inc
cp "$tree/src/check/Makefile" "$tree/src/check/test_libesmumps.c" t/src/check/
cp "$tree/src/check/data/bump.grf" "$tree/src/check/data/bump_imbal_32.grf" t/src/check/data/
chmod -R u+w t/src/check

if ! $cc $cflags -I"$tree/include" -c "$dir/esmumpsv_called.c" -o esmumpsv_called.o > build.log 2>&1; then
  tail -n 20 build.log
  echo "check.sh: cannot build the wrapper of esmumpsv()"
  exit 77
fi

(cd t/src/check &&
 LD_LIBRARY_PATH="$tree/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
 make escheck LDFLAGS="$here/esmumpsv_called.o -Wl,--wrap=esmumpsv -lesmumps $ldflags") > make.log 2>&1
rc=$?
if [ $rc -ne 0 ]; then
  tail -n 20 make.log
  echo "check.sh: \"make escheck\" fails (status $rc)"
  exit 77
fi
if ! grep -q 'test_libesmumps data/bump_imbal_32.grf' make.log; then
  tail -n 20 make.log
  echo "check.sh: \"make escheck\" no longer runs test_libesmumps on data/bump_imbal_32.grf"
  exit 77
fi

grep 'test_libesmumps data/' make.log
calls=$(grep -c '^CALLED: esmumpsv' make.log)
if [ "$calls" -eq 0 ]; then
  echo "check.sh: \"make escheck\" passes without a single call to esmumpsv()"
  exit 1
fi
echo "check.sh: \"make escheck\" calls esmumpsv() $calls time(s)"
exit 0
