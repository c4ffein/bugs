#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# A library built with -DSCOTCH_NAME_SUFFIX=<suffix> (INSTALL.txt: several
# versions of the library, such as a 32-bit and a 64-bit one, linked in the
# same program) has all its public names end with the suffix: module.h
# renames each of them with SCOTCH_NAME_PUBLIC (), one "#define" per name,
# while the "scotch.h" of such a build declares them all with the suffix.
# A function that module.h forgot keeps its plain name in the library: the
# programs compiled with that "scotch.h" do not link, and the function
# clashes with the one of the other library.
#
# This script compiles one source file of src/libscotch as the tree does,
# with the suffix _64 added, into its working directory, and looks in the
# object file for the public function that it is given: it must be defined
# under its name with the suffix, and not under its plain name.
#
# usage: check_public_name_suffix.sh <scotch tree> <working directory> <source file of src/libscotch> <function>
#        exit 0: the function has the suffix, 1: it has not,
#        77: the file could not be compiled, or does not define the function

usage='usage: check_public_name_suffix.sh <scotch tree> <working directory> <source file of src/libscotch> <function>'
tree=${1:?$usage}
work=${2:?$usage}
file=${3:?$usage}
func=${4:?$usage}
src=$tree/src/libscotch/$file
inc=$tree/src/Makefile.inc
for f in "$src" "$inc" "$tree/src/libscotch/module.h"; do
  [ -f "$f" ] || { echo "check_public_name_suffix.sh: $f: no such file"; exit 77; }
done
command -v nm > /dev/null || { echo "check_public_name_suffix.sh: no nm"; exit 77; }

ccs=$(sed -n 's/^CCS[[:space:]]*=[[:space:]]*//p' "$inc" | head -n 1)
cflags=$(sed -n 's/^CFLAGS[[:space:]]*=[[:space:]]*//p' "$inc" | head -n 1)
obj=$work/$(basename "$file" .c)_64.o

# shellcheck disable=SC2086
if ! ${ccs:-cc} $cflags -DSCOTCH_NAME_SUFFIX=_64 -I"$tree/src/libscotch" -c "$src" -o "$obj" > "$work/cc.log" 2>&1; then
  tail -n 5 "$work/cc.log"
  echo "check_public_name_suffix.sh: cannot compile $src with -DSCOTCH_NAME_SUFFIX=_64"
  exit 77
fi

all=$(nm -g --defined-only "$obj" | awk '$3 ~ /^SCOTCH_/ { print $3 }' | sort)
if echo "$all" | grep -q -x "${func}_64"; then
  exit 0
fi
if echo "$all" | grep -q -x "$func"; then
  echo "$file, compiled with -DSCOTCH_NAME_SUFFIX=_64, defines $func, not ${func}_64 (its public symbols: $(echo $all))"
  exit 1
fi
echo "check_public_name_suffix.sh: $file defines neither $func nor ${func}_64 (its public symbols: $(echo $all))"
exit 77
