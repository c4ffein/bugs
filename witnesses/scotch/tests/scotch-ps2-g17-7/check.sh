#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree>      (run in a scratch directory)
#
# src/check/test_scotch_mesh_build_f.f90.in is upstream's Fortran test of
# SCOTCH_meshBuild(). Like every test of src/check/, it must pass in a build
# that is checked for memory leaks. It is generated and built here as
# src/check/Makefile does (dummysizes, sed, the Fortran compiler, the tree's
# LDFLAGS), with AddressSanitizer whatever the tree, and run with
# LeakSanitizer on (ASAN_OPTIONS=detect_leaks=1, which the runner sets for a
# test that has "leaks = true").
#
# exit 0: the test program passes; 1: LeakSanitizer reports memory that the
# program itself allocated and never freed; 77: no Fortran compiler, or the
# program cannot be built, or it fails for another reason.

tree=${1:?usage: check.sh <scotch tree>}
template=$tree/src/check/test_scotch_mesh_build_f.f90.in
dummysizes=$tree/src/libscotch/dummysizes

var () {
  sed -n "s/^$1[ 	]*=[ 	]*//p" "$tree/src/Makefile.inc" | head -n 1
}
fc=$(var FCS)
[ -n "$fc" ] && command -v "$fc" > /dev/null || { echo "check.sh: no Fortran compiler (FCS) for $tree" >&2; exit 77; }
[ -f "$template" ] && [ -x "$dummysizes" ] || { echo "check.sh: no $template or no $dummysizes" >&2; exit 77; }

# The two steps of the "%.f90 : %.f90.in" rule, then the "%$(EXE) : %.f90" one.
if ! "$dummysizes" -s "$template" test_scotch_mesh_build_f.f90.tmp > build.log 2>&1 ||
   ! sed -e 's/SCOTCHMETISNAMEFU[[:space:]]*(\([A-Za-z0-9_]*\))/\1/g' test_scotch_mesh_build_f.f90.tmp > test_scotch_mesh_build_f.f90 ||
   ! $fc $(var FFLAGS) -g -fsanitize=address -I"$tree/include" -L"$tree/lib" -Wl,-rpath,"$tree/lib" test_scotch_mesh_build_f.f90 \
         -o test_scotch_mesh_build_f -lscotch -lscotcherr $(var LDFLAGS) >> build.log 2>&1; then
  echo "check.sh: cannot build the test program:" >&2
  cat build.log >&2
  exit 77
fi

./test_scotch_mesh_build_f > run.log 2>&1
status=$?
[ $status -eq 0 ] && exit 0

# A leak of the program itself has a line of the program as the caller of
# the allocation (frame #1, just above malloc).
if grep -q 'ERROR: LeakSanitizer' run.log && grep -q '#1 .*test_scotch_mesh_build_f\.f90:[0-9]' run.log; then
  grep -v '^$' run.log
  exit 1
fi
echo "check.sh: the test program fails (status $status) for another reason:" >&2
sed 's/ERROR: \(.*Sanitizer\)/error: \1/' run.log >&2
exit 77
