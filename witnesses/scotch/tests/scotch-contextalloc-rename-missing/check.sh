#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# A library built with -DSCOTCH_NAME_SUFFIX=<suffix> (INSTALL.txt: several
# versions of the library, such as a 32-bit and a 64-bit one, linked in the
# same program) has all its public names end with the suffix: module.h
# renames each of them with SCOTCH_NAME_PUBLIC ().
#
# This script compiles src/libscotch/library_context.c as the tree does,
# with the suffix _64 added, into its working directory, and looks at the
# public symbols (SCOTCH_...) that the object file defines: each of them
# must end with _64. A function that module.h forgot keeps its plain name,
# and clashes with the one of the other library.
#
# usage: check.sh <scotch tree> <working directory>
#        exit 0: every public symbol has the suffix, 1: some have not,
#        77: the file could not be compiled

tree=${1:?usage: check.sh <scotch tree> <working directory>}
work=${2:?usage: check.sh <scotch tree> <working directory>}
src=$tree/src/libscotch/library_context.c
inc=$tree/src/Makefile.inc
for f in "$src" "$inc" "$tree/src/libscotch/module.h"; do
  [ -f "$f" ] || { echo "check.sh: $f: no such file"; exit 77; }
done
command -v nm > /dev/null || { echo "check.sh: no nm"; exit 77; }

ccs=$(sed -n 's/^CCS[[:space:]]*=[[:space:]]*//p' "$inc" | head -n 1)
cflags=$(sed -n 's/^CFLAGS[[:space:]]*=[[:space:]]*//p' "$inc" | head -n 1)
obj=$work/library_context_64.o

# shellcheck disable=SC2086
if ! ${ccs:-cc} $cflags -DSCOTCH_NAME_SUFFIX=_64 -I"$tree/src/libscotch" -c "$src" -o "$obj" > "$work/cc.log" 2>&1; then
  tail -n 5 "$work/cc.log"
  echo "check.sh: cannot compile $src with -DSCOTCH_NAME_SUFFIX=_64"
  exit 77
fi

all=$(nm -g --defined-only "$obj" | awk '$3 ~ /^SCOTCH_/ { print $3 }' | sort)
[ -n "$all" ] || { echo "check.sh: $obj defines no public symbol"; exit 77; }
bad=$(echo "$all" | grep -v '_64$')
[ -z "$bad" ] && exit 0

echo "library_context.c, compiled with -DSCOTCH_NAME_SUFFIX=_64, defines $(echo "$all" | wc -l) public symbols; without the suffix: $(echo $bad)"
exit 1
