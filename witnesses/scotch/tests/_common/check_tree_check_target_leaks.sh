#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check_tree_check_target_leaks.sh <scotch tree built with AddressSanitizer> <check target> <program> <file of src/check>...
#        (run in a scratch directory)
#
# Builds one test program of src/check of the tree with the Makefile of
# that directory, and runs its "check_" target with the detection of
# leaks on, as "make check" does, but in the working directory:
# src/check/Makefile and the given files are copied there, and the rest
# (Makefile.inc, the headers and the dummysizes of src/libscotch, the
# libraries) is read in the tree.
#
# Only LeakSanitizer decides: its report is printed, and nothing else. An
# undefined behaviour that UBSan sees in the library on the way does not
# stop the program (halt_on_error=0) and is not shown: it is another bug.
#
# exit 0: the target succeeds; 1: LeakSanitizer reports leaks; 77: the
# tree is not built with AddressSanitizer, the program cannot be built
# here, or the target fails without a report of leaks.

usage="usage: check_tree_check_target_leaks.sh <scotch tree> <check target> <program> <file of src/check>..."
tree=${1:?$usage}
targ=${2:?$usage}
prog=${3:?$usage}
shift 3

give_up () {
  echo "check_tree_check_target_leaks.sh: $1" >&2
  [ -n "$2" ] && tail -n 15 "$2" >&2
  exit 77
}

command -v make >/dev/null 2>&1 || give_up "no make"
[ -f "$tree/src/Makefile.inc" ] && [ -d "$tree/lib" ] || give_up "no src/Makefile.inc or no lib/ in $tree (the tree must be built)"
grep -q '^CFLAGS.*-fsanitize=[a-z,]*address' "$tree/src/Makefile.inc" || give_up "$tree is not built with -fsanitize=address"

mkdir -p src/check || give_up "cannot write in $(pwd)"
ln -s "$tree/src/Makefile.inc" src/Makefile.inc   # Read, never written
ln -s "$tree/src/libscotch" src/libscotch
for file in Makefile "$@"; do
  cp "$tree/src/check/$file" src/check/ || give_up "no $tree/src/check/$file"
done
chmod -R u+w src/check

LD_LIBRARY_PATH=$tree/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}
ASAN_OPTIONS=${ASAN_OPTIONS:+$ASAN_OPTIONS:}detect_leaks=1
UBSAN_OPTIONS=halt_on_error=0:print_stacktrace=0
export LD_LIBRARY_PATH ASAN_OPTIONS UBSAN_OPTIONS

# The variables that the "check" goal of src/check/Makefile gives.
run_make () {
  make -C src/check 'CC=$(CCS)' 'CCD=$(CCS)' 'FC=$(FCS)' 'SCOTCHLIBS=$(LIBSCOTCH)' 'METISLIB=$(LIBMETIS)' \
       SCOTCHINCLUDEDIR="$tree/include" SCOTCHLIBDIR="$tree/lib" SCOTCHTGTDIR="$tree/tgt" TMPDIR=. "$1"
}

run_make "$prog" > build.log 2>&1 || give_up "src/check/$prog does not build:" build.log
[ -x "src/check/$prog" ] || give_up "make $prog built no src/check/$prog:" build.log

if run_make "$targ" > run.log 2>&1; then
  echo "make $targ succeeds with the detection of leaks on"
  exit 0
fi
grep -q 'ERROR: LeakSanitizer' run.log || give_up "make $targ fails without a report of LeakSanitizer:" run.log
sed -n '/ERROR: LeakSanitizer/,$p' run.log | sed "s#$(pwd)/##g"
exit 1
