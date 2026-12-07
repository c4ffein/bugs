#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> <generated Fortran source>   (run in a scratch directory)
#
# <generated Fortran source> is test_scotch_mesh_build_f.f90 or
# test_libmetis_dual_f.f90, which src/check/CMakeLists.txt makes from a
# ".in" template with two custom commands.
#
# Configures the tree with CMake's "Unix Makefiles" generator, tests
# included, and counts the targets of src/check whose build.make holds the
# rule that makes the file. The generator copies the rule of a custom
# command into every target that lists its output: with more than one,
# "make -j" may run the same command twice at the same time on the same
# file. Nothing is built.
#
# exit 0: one target has the rule; 1: several have it; 77: no cmake, the
# tree does not configure (no Fortran compiler...), or no rule is found.

tree=${1:?usage: check.sh <scotch tree> <generated Fortran source>}
file=${2:?usage: check.sh <scotch tree> <generated Fortran source>}

command -v cmake >/dev/null 2>&1 || exit 77
[ -f "$tree/CMakeLists.txt" ] || { echo "check.sh: no $tree/CMakeLists.txt" >&2; exit 77; }

if ! cmake -S "$tree" -B build -G "Unix Makefiles" -DBUILD_PTSCOTCH=OFF -DBUILD_LIBESMUMPS=OFF > configure.log 2>&1; then
  echo "check.sh: cmake does not configure the tree:" >&2
  tail -n 25 configure.log >&2
  exit 77
fi

# A rule "<path>/<file>: <dependencies>" of a build.make.
regex="(^|/)$(printf '%s' "$file" | sed 's/\./\\./g'):"
owners=$(grep -l -E -e "$regex" build/src/check/CMakeFiles/*/build.make 2>/dev/null)
count=$(printf '%s\n' "$owners" | grep -c .)

if [ "$count" -eq 0 ]; then
  echo "check.sh: no build.make of build/src/check has a rule for $file" >&2
  exit 77
fi
if [ "$count" -gt 1 ]; then
  echo "the rule that makes $file is in $count targets of src/check:" $(printf '%s\n' "$owners" | sed -e 's|/build\.make$||' -e 's|.*/||' -e 's|\.dir$||')
  exit 1
fi
exit 0
