#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# check.sh <tree>
#
# Builds test_arch_sub_size.c with a copy of the library interface of the
# architecture routines, library_arch.c, compiled with internal integers
# that do not have the size of SCOTCH_Num, and runs it.  In such a library
# every SCOTCH_arch* routine reports an internal error; the manual gives 1
# as the error value of SCOTCH_archSub().
#
# Exit: 0 when SCOTCH_archSub returns 1, 1 when it does not, 77 when the
# mismatched library file cannot be built here.

tree=$1
dir=$(cd "$(dirname "$0")" && pwd)
inc=$tree/src/Makefile.inc
src=$tree/src/libscotch/library_arch.c

[ -f "$inc" ] && [ -f "$src" ] && [ -f "$tree/src/libscotch/scotch.h" ] || { echo "check: no built tree at $tree"; exit 77; }

var () { sed -n "s/^$1[[:space:]]*=[[:space:]]*//p" "$inc" | head -n 1; }
cc=$(var CCS)
cflags=$(var CFLAGS)
ldflags=$(var LDFLAGS)

if grep -q '^typedef int64_t SCOTCH_Num;' "$tree/src/libscotch/scotch.h"; then
  intsize="-UINTSIZE64 -ULONG -DINTSIZE32"        # SCOTCH_Num has 64 bits: internal integers of 32
elif grep -q '^typedef int32_t SCOTCH_Num;' "$tree/src/libscotch/scotch.h"; then
  intsize="-UINTSIZE32 -ULONG -DINTSIZE64"        # SCOTCH_Num has 32 bits: internal integers of 64
else
  echo "check: SCOTCH_Num is neither int32_t nor int64_t in this tree"; exit 77
fi

# The file passes SCOTCH_Num arrays as arrays of internal integers without a
# cast, which recent compilers refuse when the two differ, hence the flag.
# shellcheck disable=SC2086
$cc $cflags $intsize -Wno-incompatible-pointer-types -I"$tree/src/libscotch" -c "$src" -o library_arch_mismatch.o ||
  { echo "check: library_arch.c does not compile with a mismatched integer size"; exit 77; }
# shellcheck disable=SC2086
$cc $cflags -I"$tree/include" "$dir/test_arch_sub_size.c" library_arch_mismatch.o -o test_arch_sub_size \
    -L"$tree/lib" -Wl,-rpath,"$tree/lib" -lscotch -lscotcherr $ldflags ||
  { echo "check: test program does not build"; exit 77; }

LD_LIBRARY_PATH="$tree/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" ./test_arch_sub_size
