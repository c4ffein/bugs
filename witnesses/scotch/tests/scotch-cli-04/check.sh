#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# check.sh <tree> <invalid mesh file>
#
# Builds adm2dgr, in the current directory, from the tree's adm2dgr.c and
# with the libraries that src/libscotchmetis/CMakeLists.txt gives to the
# adm2dgr target (the Makefile has a link line of its own), and runs it on a
# mesh file that SCOTCH_dmeshLoad() refuses.  Exits 0 when adm2dgr stops at
# the error with a failure status, 1 when it goes on (and crashes, or ends
# as if all were well), 77 when the program cannot be built here or the
# mesh is not refused.

tree=$1
mesh=$2
cmake="$tree/src/libscotchmetis/CMakeLists.txt"

var () {
  sed -n "s/^$1[ 	]*=[ 	]*//p" "$tree/src/Makefile.inc"
}
CCP=$(var CCP)
CFLAGS=$(var CFLAGS)
LDFLAGS=$(var LDFLAGS)

# The libraries of "target_link_libraries(adm2dgr PRIVATE ...)", in which
# ${version} is the 3 of the enclosing "foreach(version 3)".
words=$(grep -E '^[[:space:]]*target_link_libraries[[:space:]]*\([[:space:]]*adm2dgr[[:space:]]' "$cmake" |
        sed -e 's/^[^(]*([[:space:]]*adm2dgr//' -e 's/).*$//' -e 's/\${version}/3/g')
libs=
for word in $words; do
  case $word in
    PRIVATE|PUBLIC|INTERFACE) ;;
    *)
      if [ ! -e "$tree/lib/lib$word.so" ] && [ ! -e "$tree/lib/lib$word.a" ]; then
        echo "check.sh: no library $word in $tree/lib"
        exit 77
      fi
      libs="$libs -l$word" ;;
  esac
done
if [ -z "$libs" ]; then
  echo "check.sh: no link line for adm2dgr in $cmake"
  exit 77
fi
echo "check.sh: CMake links adm2dgr with:$libs"

$CCP $CFLAGS -DSCOTCH_PTSCOTCH -I"$tree/include" -I"$tree/src/libscotch" "$tree/src/libscotchmetis/adm2dgr.c" -o adm2dgr \
  -L"$tree/lib" -Wl,-rpath,"$tree/lib" $libs $LDFLAGS || exit 77

# What a tool leaves allocated when it exits on an error is not the matter here.
ASAN_OPTIONS="detect_leaks=0" mpirun --oversubscribe -np 1 ./adm2dgr "$mesh" dual.dgr > adm2dgr.log 2>&1
status=$?
cat adm2dgr.log

if ! grep -a -q 'ERROR: ' adm2dgr.log; then
  echo "check.sh: the mesh file was not refused"
  exit 77
fi
if [ $status -eq 0 ] || [ $status -ge 128 ] ||
   grep -a -q -e 'runtime error:' -e 'AddressSanitizer' -e 'Segmentation fault' -e 'on signal' adm2dgr.log; then
  echo "check.sh: adm2dgr went on after the error of SCOTCH_dmeshLoad() (status $status)"
  exit 1
fi
echo "check.sh: adm2dgr stopped at the error (status $status)"
exit 0
