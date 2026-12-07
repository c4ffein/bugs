#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree>      (run in a scratch directory)
#
# src/CMakeLists.txt adds "--oversubscribe" to MPIEXEC_PREFLAGS when the
# version string of the MPI library says it is Open MPI. This script takes
# the regular expression of that test from the CMake file and tries it on
# the version string of the MPI library of this machine, which is what
# CMake has in MPI_C_LIBRARY_VERSION_STRING.
#
# exit 0: the test recognizes Open MPI; 1: it does not; 77: no Open MPI
# here, or the CMake file no longer has a test this script can read.

tree=${1:?usage: check.sh <scotch tree>}
dir=$(dirname "$0")
rel=src/CMakeLists.txt
cml=$tree/$rel

[ -f "$cml" ] || { echo "check.sh: no $cml" >&2; exit 77; }

# The MPI C compiler of the tree, mpicc by default.
ccp=$(sed -n 's/^CCP[ 	]*=[ 	]*//p' "$tree/src/Makefile.inc" 2>/dev/null | head -n 1)
ccp=${ccp:-mpicc}
command -v ${ccp%% *} >/dev/null 2>&1 || { echo "check.sh: no MPI compiler ($ccp)" >&2; exit 77; }

$ccp "$dir/mpi_library_version.c" -o mpi_library_version > build.log 2>&1 ||
  { echo "check.sh: cannot build mpi_library_version.c with $ccp" >&2; cat build.log >&2; exit 77; }
vers=$(./mpi_library_version 2>/dev/null | head -n 1)
case $vers in
  *"Open MPI"*) ;;
  *) echo "check.sh: the MPI library is not Open MPI ($vers)" >&2; exit 77 ;;
esac

# The line that adds --oversubscribe, then the last regular expression
# written before it, after find_package(MPI): either
#   string(REGEX MATCH[ALL] "<regex>" <variable> <input>)
# or
#   if(<variable> MATCHES "<regex>")
last=$(grep -n -- '--oversubscribe' "$cml" | grep MPIEXEC_PREFLAGS | head -n 1 | cut -d: -f1)
first=$(grep -n 'find_package *( *MPI' "$cml" | head -n 1 | cut -d: -f1)
if [ -z "$last" ] || [ -z "$first" ] || [ "$first" -ge "$last" ]; then
  echo "check.sh: $rel: no line adds --oversubscribe to MPIEXEC_PREFLAGS after find_package(MPI)" >&2
  exit 77
fi
found=$(sed -n "${first},${last}p" "$cml" | awk -v first="$first" '
  {
    line = $0
    if (match (line, /REGEX[ \t]+MATCH(ALL)?[ \t]+"([^"\\]|\\.)*"/) ||
        match (line, /MATCHES[ \t]+"([^"\\]|\\.)*"/)) {
      s = substr (line, RSTART, RLENGTH)
      sub (/^[^"]*"/, "", s)
      sub (/"$/, "", s)
      num = NR + first - 1
      reg = s
    }
  }
  END { if (num) print num ":" reg }')
if [ -z "$found" ]; then
  echo "check.sh: $rel:$first-$last: no regular expression found before the --oversubscribe line" >&2
  exit 77
fi
line=${found%%:*}
quoted=${found#*:}

# A CMake quoted argument: backslash followed by a non-alphanumeric
# character is that character. What is left is the regular expression;
# CMake's syntax and POSIX extended syntax agree unless it holds a
# backslash.
regex=$(printf '%s\n' "$quoted" | sed 's/\\\([^A-Za-z0-9]\)/\1/g')
case $regex in
  *\\*) echo "check.sh: $rel:$line: cannot translate the regular expression \"$quoted\" for grep" >&2; exit 77 ;;
esac

if printf '%s\n' "$vers" | grep -E -q -e "$regex"; then
  echo "$rel:$line: \"$regex\" matches \"$vers\""
  exit 0
fi
echo "$rel:$line: the Open MPI test \"$regex\" does not match the version string of this Open MPI library, \"$vers\": --oversubscribe is not added to MPIEXEC_PREFLAGS"
exit 1
