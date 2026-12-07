#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# check_wide_integer_cut.sh <tree> abs|int <source file, from src/> [compiler option ...]
#
# Checks that a source file of the library does not cut a 64-bit integer to
# the width of an int:
#   abs : by passing it to the abs() of the C library, which takes an int
#         (GCC's -Wabsolute-value);
#   int : by storing a Gnum into an int (GCC's -Wconversion).
# In a build with 64-bit SCOTCH_Num, a load, a load difference or a vertex
# count above 2^31 is then truncated.  A difference of pointers is 64-bit
# wide whatever the size of SCOTCH_Num.
#
# The file is compiled, not run, with the compiler and the flags of the
# tree, -DINTSIZE64 in place of the integer size of the tree, and the given
# options (a debug macro, -DSCOTCH_PTSCOTCH: the file is then compiled with
# the MPI compiler of the tree).
#
# Exit: 0 no such place, 1 at least one, 77 the check cannot be made here
# (the compiler does not know the warning, or the file does not compile
# for another reason).

tree=$1
mode=$2
file=$3
shift 3

if [ ! -f "$tree/src/Makefile.inc" ] || [ ! -f "$tree/src/$file" ]; then
  echo "check_wide_integer_cut.sh: no $tree/src/Makefile.inc or no $tree/src/$file"
  exit 77
fi

case "$mode" in
  abs) warn="-Wabsolute-value"
       mark="[-Wabsolute-value]"
       what="passes a 64-bit integer to abs()" ;;
  int) warn="-Wconversion -Wno-sign-conversion -Wno-float-conversion"
       mark="to 'int' may change value [-Wconversion]"
       what="stores a 64-bit integer into an int" ;;
  *)   echo "usage: check_wide_integer_cut.sh <tree> abs|int <source file, from src/> [compiler option ...]"
       exit 77 ;;
esac

# The value of a variable of the Makefile.inc of the tree, as make sees it.
makevar () {
  printf 'include %s\n$(info $(%s))\nwitnessvar: ;\n' "$tree/src/Makefile.inc" "$1" | make -s -f - witnessvar
}

cc=$(makevar CCS)
for o in "$@"; do
  if [ "$o" = "-DSCOTCH_PTSCOTCH" ]; then
    cc=$(makevar CCP)
  fi
done

cflags=
for o in $(makevar CFLAGS); do                    # 64-bit SCOTCH_Num, whatever the tree has
  case "$o" in
    -DINTSIZE32|-DINTSIZE64) ;;
    *) cflags="$cflags $o" ;;
  esac
done
cflags="$cflags -DINTSIZE64"

echo 'int main (void) { return (0); }' > probe.c
if ! $cc -fsyntax-only -Werror $warn probe.c 2> /dev/null; then
  echo "check_wide_integer_cut.sh: $cc does not know $warn"
  exit 77
fi

# As src/libscotch/Makefile compiles it.
$cc $cflags "$@" -I"$tree/src/libscotch" -fsyntax-only $warn "$tree/src/$file" 2> cc.log
if [ $? -ne 0 ]; then
  cat cc.log
  echo "check_wide_integer_cut.sh: $file does not compile"
  exit 77
fi

if grep -F -e "$mark" cc.log > found.log; then
  cat found.log
  echo "check_wide_integer_cut.sh: $file $what at line(s)" $(sed -n 's/^[^ ]*:\([0-9][0-9]*\):[0-9][0-9]*: warning:.*/\1/p' found.log | sort -un)
  exit 1
fi
exit 0
