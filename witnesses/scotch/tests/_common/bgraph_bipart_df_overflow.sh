#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# bgraph_bipart_df_overflow.sh <tree> <test program> <graph> <thread_nbr> <external_gain> <late_who> <late_ms>
#
# Runs test_bgraph_bipart_df_overflow against a diffusion method in which
# the diffusion values overflow in thread 0, at the first vertex of the
# first pass, and in which some threads leave every barrier <late_ms>
# milliseconds late: thread 0 when <late_who> is "main", all the others
# when it is "others". For that, it compiles the bgraph_bipart_df.c of the
# tree, with the flags of the tree and "-include bgraph_bipart_df_overflow.h",
# together with thread_barrier_late.c, into a shared object of its working
# directory, and loads it before the library of the tree.
#
# Exit: 0 when the method stops with all its threads, 1 when it does not
# (the threads wait for one another for more than 8 s, or the test program
# fails), 77 when this tree cannot be instrumented.

tree=$1; test=$2; graf=$3; thrdnbr=$4; veexval=$5; latewho=$6; latenbr=$7
dir=$(dirname "$0")

inc=$tree/src/Makefile.inc
src=$tree/src/libscotch/bgraph_bipart_df.c
[ -f "$inc" ] && [ -f "$src" ] || { echo "$0: no $inc or no $src"; exit 77; }

ccs=$(sed -n 's/^CCS[ \t]*=[ \t]*//p' "$inc")
cflags=$(sed -n 's/^CFLAGS[ \t]*=[ \t]*//p' "$inc")

# shellcheck disable=SC2086
if ! ${ccs:-cc} $cflags -I"$tree/src/libscotch" -I"$tree/include" -include "$dir/bgraph_bipart_df_overflow.h" \
     -shared -fPIC -o df_overflow.so "$src" "$dir/thread_barrier_late.c" -ldl -lpthread 2> build.log; then
  cat build.log
  echo "$0: cannot instrument the bgraph_bipart_df.c of this tree"
  exit 77
fi

case "$cflags" in
  *-fsanitize=address*) ASAN_OPTIONS="${ASAN_OPTIONS:+$ASAN_OPTIONS:}verify_asan_link_order=0"; export ASAN_OPTIONS ;;
esac

LATE_WHO=$latewho LATE_MS=$latenbr LD_PRELOAD="$PWD/df_overflow.so${WITNESS_PRELOAD:+:$WITNESS_PRELOAD}" \
  timeout -k 2 8 "$test" "$graf" "$thrdnbr" "$veexval"
o=$?
if [ $o -eq 124 ] || [ $o -eq 137 ]; then
  echo "the threads of the diffusion method never ended (8 s), after an overflow in thread 0 of $thrdnbr ($latewho late by $latenbr ms)"
  exit 1
fi
[ $o -eq 0 ] || exit 1
exit 0
