#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# check.sh <tree> <source file, from src/>
#
# Checks that the file does not pass a SCOTCH_Num (an Anum, a Gnum) to the
# abs() of the C library, which takes an int: in a 64-bit build the value is
# truncated.  The file is compiled, not run, with the compiler and the flags
# of the tree and GCC's -Wabsolute-value; the check fails when the compiler
# reports such a call.
#
# Exit: 0 no such call, 1 at least one, 77 the check cannot be made here
# (the tree is not a 64-bit build, the compiler does not know the warning,
# or the file does not compile for another reason).

tree=$1
file=$2

if [ ! -f "$tree/src/Makefile.inc" ] || [ ! -f "$tree/src/$file" ]; then
  echo "check.sh: no $tree/src/Makefile.inc or no $tree/src/$file"
  exit 77
fi

# The value of a variable of the Makefile.inc of the tree, as make sees it.
makevar () {
  printf 'include %s\n$(info $(%s))\nwitnessvar: ;\n' "$tree/src/Makefile.inc" "$1" | make -s -f - witnessvar
}

ccs=$(makevar CCS)
cflags=$(makevar CFLAGS)

case " $cflags " in
  *" -DINTSIZE64 "*) ;;
  *) echo "check.sh: SCOTCH_Num is not wider than int in this tree"
     exit 77 ;;
esac

echo 'int main (void) { return (0); }' > probe.c
if ! $ccs -fsyntax-only -Werror -Wabsolute-value probe.c 2> /dev/null; then
  echo "check.sh: $ccs does not know -Wabsolute-value"
  exit 77
fi

# As src/check/Makefile and src/scotch/Makefile compile it.
$ccs $cflags -I"$tree/include" -I"$tree/src/libscotch" -fsyntax-only -Wabsolute-value "$tree/src/$file" 2> cc.log
if [ $? -ne 0 ]; then
  cat cc.log
  echo "check.sh: $file does not compile"
  exit 77
fi

if grep -F -e '[-Wabsolute-value]' cc.log; then
  exit 1
fi
exit 0
