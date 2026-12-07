#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> objval|epart|npart    (run in a scratch directory)
#
# src/check/test_libmetis_dual_f.f90.in is upstream's Fortran test of
# METIS_MeshToDual() and METIS_PartMeshDual(). A test of a partitioning
# routine must fail when the routine yields something that is not a
# partition. The test program is generated and built here as
# src/check/Makefile does (dummysizes, sed, the Fortran compiler, the MeTiS
# v5 library), with spoil_part_mesh_dual.c linked in: the program then calls
# that module in place of the library's METIS_PartMeshDual, and gets the
# library's result with one value spoiled.
#
# exit 0: the test program fails on the spoiled result; 1: it passes, so it
# does not look at that result; 77: no Fortran compiler, or the test program
# cannot be built, or it fails on the result of the library itself.

tree=${1:?usage: check.sh <scotch tree> objval|epart|npart}
what=${2:?usage: check.sh <scotch tree> objval|epart|npart}
dir=$(dirname "$0")
template=$tree/src/check/test_libmetis_dual_f.f90.in
dummysizes=$tree/src/libscotch/dummysizes

var () {
  sed -n "s/^$1[ 	]*=[ 	]*//p" "$tree/src/Makefile.inc" | head -n 1
}
cc=$(var CCS)
fc=$(var FCS)
[ -n "$fc" ] && command -v "$fc" > /dev/null || { echo "check.sh: no Fortran compiler (FCS) for $tree" >&2; exit 77; }
[ -f "$template" ] && [ -x "$dummysizes" ] || { echo "check.sh: no $template or no $dummysizes" >&2; exit 77; }

# The two steps of the "%.f90 : %.f90.in" rule, without name suffix nor MeTiS prefix.
if ! "$dummysizes" -s "$template" test_libmetis_dual_f.f90.tmp > build.log 2>&1 ||
   ! sed -e 's/SCOTCHMETISNAMEFU[[:space:]]*(\([A-Za-z0-9_]*\))/\1/g' test_libmetis_dual_f.f90.tmp > test_libmetis_dual_f.f90 ||
   ! $cc $(var CFLAGS) -I"$tree/include" -c "$dir/spoil_part_mesh_dual.c" -o spoil_part_mesh_dual.o >> build.log 2>&1 ||
   ! $fc $(var FFLAGS) -I"$tree/include" -L"$tree/lib" -Wl,-rpath,"$tree/lib" test_libmetis_dual_f.f90 spoil_part_mesh_dual.o \
         -o test_libmetis_dual_f_v5 -lscotchmetisv5 -lscotch -lscotcherr $(var LDFLAGS) >> build.log 2>&1; then
  echo "check.sh: cannot build the test program:" >&2
  cat build.log >&2
  exit 77
fi
grep -q 'call METIS_PartMeshDual *(' test_libmetis_dual_f.f90 ||
  { echo "check.sh: the test program no longer calls METIS_PartMeshDual" >&2; exit 77; }

# What a sanitizer of the tree may say of the library is the business of
# other tests: it must not stop the program, and is kept out of the output.
UBSAN_OPTIONS=halt_on_error=0
export UBSAN_OPTIONS

if ! ./test_libmetis_dual_f_v5 > plain.log 2> plain.err; then
  echo "check.sh: the test program fails on what the library yields:" >&2
  cat plain.log >&2
  sed 's/ERROR: \(.*Sanitizer\)/error: \1/; s/runtime error:/runtime-error:/' plain.err >&2
  exit 77
fi

SPOIL=$what ./test_libmetis_dual_f_v5 > spoiled.log 2> spoiled.err
status=$?
cat spoiled.log
if [ $status -eq 0 ]; then
  echo "test_libmetis_dual_f passes when METIS_PartMeshDual yields an invalid $what: it does not look at it"
  exit 1
fi
if [ $status -ge 126 ]; then
  echo "check.sh: the test program ends abnormally (status $status) on an invalid $what" >&2
  exit 77
fi
echo "test_libmetis_dual_f fails (status $status) when METIS_PartMeshDual yields an invalid $what"
exit 0
