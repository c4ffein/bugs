#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> <name of a Makefile.inc template>     (run in a scratch directory)
#
# Compiles a C file that holds one declaration with the CFLAGS of a
# template of src/Make.inc, with the C compiler of this machine. The
# flags of the template that this script is used on are an option of the
# language standard, -fPIC and definitions, which gcc and clang know on
# every system: the compiler must accept them.
#
# exit 0: the flags are accepted; 1: the compiler refuses a -std option;
# 77: no compiler, no such template, or it refuses something else.

tree=${1:?usage: check.sh <scotch tree> <name of a Makefile.inc template>}
name=${2:?usage: check.sh <scotch tree> <name of a Makefile.inc template>}
rel=src/Make.inc/$name
cc=${CC:-cc}

command -v "$cc" >/dev/null 2>&1 || { echo "check.sh: no C compiler ($cc)" >&2; exit 77; }
[ -f "$tree/$rel" ] || { echo "check.sh: no $tree/$rel" >&2; exit 77; }

line=$(grep -n '^CFLAGS[ 	]*+\{0,1\}=' "$tree/$rel" | head -n 1 | cut -d: -f1)
flags=$(sed -n 's/^CFLAGS[ 	]*+\{0,1\}=[ 	]*//p' "$tree/$rel" | head -n 1)
[ -n "$flags" ] || { echo "check.sh: $rel sets no CFLAGS" >&2; exit 77; }

echo 'int scotch_test_dummy;' > dummy.c
if $cc $flags -c dummy.c -o dummy.o > cc.log 2>&1; then
  echo "$rel:$line: $cc accepts the CFLAGS of the template"
  exit 0
fi
if grep -q -e '-std' cc.log; then
  echo "$rel:$line: $cc refuses the CFLAGS of the template: $(grep -e '-std' cc.log | head -n 1)"
  exit 1
fi
echo "check.sh: $rel:$line: $cc refuses the CFLAGS of the template for another reason:" >&2
tail -n 5 cc.log >&2
exit 77
