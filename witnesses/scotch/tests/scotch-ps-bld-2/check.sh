#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> text|cmake      (run in a scratch directory)
#
# src/CMakeLists.txt looks for the MPI vendor in
# MPI_C_LIBRARY_VERSION_STRING, which is empty when CMake could not run a
# program to get it (cross-compilation). An empty string must not stop the
# configuration.
#
#   text   reads the CMake file: no string(REGEX ...) command takes the
#          version string as an unquoted ${...}, which expands to no
#          argument at all when it is empty.
#   cmake  runs the MPI vendor lines of the file with "cmake -P" and an
#          empty version string.
#
# exit 0: fine; 1: the defect; 77: cannot be decided here.

tree=${1:?usage: check.sh <scotch tree> text|cmake}
mode=${2:?usage: check.sh <scotch tree> text|cmake}
rel=src/CMakeLists.txt
cml=$tree/$rel

[ -f "$cml" ] || { echo "check.sh: no $cml" >&2; exit 77; }
grep -q 'MPI_C_LIBRARY_VERSION_STRING' "$cml" ||
  { echo "check.sh: $rel does not use MPI_C_LIBRARY_VERSION_STRING" >&2; exit 77; }

case $mode in
text)
  # Lines of a string(REGEX ...) command where the variable reference is
  # left once the quoted arguments are taken out.
  bad=$(awk '
    /^[ \t]*string[ \t]*\([ \t]*REGEX/ {
      line = $0
      gsub (/"([^"\\]|\\.)*"/, "\"\"", line)
      if (index (line, "${MPI_C_LIBRARY_VERSION_STRING}") > 0) {
        sub (/^[ \t]*/, "")
        print NR ": " $0
      }
    }' "$cml")
  [ -z "$bad" ] && exit 0
  printf '%s\n' "$bad" | sed "s|^|$rel:|"
  echo "$rel: \${MPI_C_LIBRARY_VERSION_STRING} is given unquoted to string(REGEX ...): when it is empty the command has no input argument, which is a fatal error"
  exit 1
  ;;
cmake)
  command -v cmake >/dev/null 2>&1 || exit 77
  # The block "if(NOT MPI_C_FOUND) ... endif()" that holds the vendor tests.
  awk '
    !depth && /^[ \t]*if[ \t]*\([ \t]*NOT[ \t]+MPI_C_FOUND[ \t]*\)/ { depth = 1; print; next }
    depth {
      print
      if ($0 ~ /^[ \t]*if[ \t]*\(/)    depth ++
      if ($0 ~ /^[ \t]*endif[ \t]*\(/) depth --
      if (! depth) exit
    }' "$cml" > block.cmake
  grep -q 'MPI_C_LIBRARY_VERSION_STRING' block.cmake ||
    { echo "check.sh: $rel: no 'if(NOT MPI_C_FOUND)' block that uses MPI_C_LIBRARY_VERSION_STRING" >&2; exit 77; }
  {
    echo 'set(MPI_C_FOUND TRUE)'
    echo 'set(MPI_C_LIBRARY_VERSION_STRING "")'
    echo 'set(MPIEXEC_PREFLAGS "")'
    cat block.cmake
  } > probe.cmake
  if cmake -P probe.cmake > probe.log 2>&1; then
    exit 0
  fi
  if grep -q 'string sub-command REGEX' probe.log; then
    grep -v '^[ \t]*$' probe.log | head -n 6
    echo "$rel: with an empty MPI_C_LIBRARY_VERSION_STRING the MPI vendor test is a fatal error of CMake"
    exit 1
  fi
  echo "check.sh: the MPI vendor lines of $rel do not run alone under cmake -P:" >&2
  cat probe.log >&2
  exit 77
  ;;
*)
  echo "usage: check.sh <scotch tree> text|cmake" >&2
  exit 77
  ;;
esac
