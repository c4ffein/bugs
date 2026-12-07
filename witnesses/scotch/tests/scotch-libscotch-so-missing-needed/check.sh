#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# A shared library names the libraries it needs (its DT_NEEDED entries), so
# that a program which loads it alone, with dlopen () or through the
# foreign function interface of another language, gets them too. A symbol
# that the library uses and that none of the libraries it names provides
# makes dlopen (..., RTLD_NOW) fail with "undefined symbol".
#
# This script asks the dynamic loader (ldd -r) which symbols of
# lib/libscotch.so stay undefined once the library and the libraries it
# names are loaded. The error routines, SCOTCH_errorPrint () and
# SCOTCH_errorPrintW (), are left out: they are not in libscotch on purpose,
# the user chooses between libscotcherr, libscotcherrexit and routines of
# their own.
#
# usage: check.sh <scotch tree>
#        exit 0: nothing else is undefined, 1: some symbols are,
#        77: the tree has no shared libscotch, or there is no ldd

tree=${1:?usage: check.sh <scotch tree>}
lib=$tree/lib/libscotch.so
[ -f "$lib" ] || { echo "check.sh: $lib: no such file (not a shared build)"; exit 77; }
command -v ldd > /dev/null || { echo "check.sh: no ldd"; exit 77; }

out=$(ldd -r "$lib" 2>&1)
echo "$out" | grep -q 'libc\.so' || { echo "$out" | tail -n 3; echo "check.sh: ldd cannot load $lib"; exit 77; }

needed=$(echo "$out" | sed -n 's/^[[:space:]]*\(lib[^[:space:]]*\) =>.*/\1/p' | tr '\n' ' ')
missing=$(echo "$out" | sed -n 's/^undefined symbol: \([^[:space:]]*\).*/\1/p' | grep -v '^SCOTCH_errorPrintW\{0,1\}$' | sort -u | tr '\n' ' ')
[ -z "$missing" ] && exit 0

echo "libscotch.so loads ${needed}and uses symbols that none of them provides: $missing"
exit 1
