#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# The fixed random seed option of a context says that "the same, fixed random
# seed [is] used at each launch". This script checks it on a library that
# does not have the seed fixed at compile time: with the option set, a
# partition computed at two different times of the system clock is the same.
#
# The libraries of a tree are usually compiled with -DCOMMON_RANDOM_FIXED_SEED,
# which fixes the seed whatever the option says. The script therefore compiles
# the two source files of the tree that use this flag, common_integer.c and
# context.c, without it, together with a time() that returns the value of the
# TEST_TIME environment variable, and loads the result over the library of the
# tree (LD_PRELOAD) into the test program.
#
# Usage: check_context_fixed_seed.sh tree program graph_file [seed|deterministic]
#   program : test_scotch_context_fixed_seed, built against the tree; the last
#             argument is given to it. Without it, the option is the one of
#             the environment (SCOTCH_RANDOM_FIXED_SEED, SCOTCH_DETERMINISTIC).
# Exit status: 0 when the partitions are the same, 1 when they differ, 77
# when the check cannot be made here.

tree=$1
prog=$2
graf=$3
optn=$4

makevar () {                                      # Value of a variable of Makefile.inc
  sed -n "s/^$1[[:space:]]*=[[:space:]]*//p" "$tree/src/Makefile.inc" | tail -1
}

cc=$(makevar CCS)
cflags=$(makevar CFLAGS | sed -e 's/-DCOMMON_RANDOM_FIXED_SEED//g')
case "$cflags" in
  *-DCOMMON_DEBUG*|*-DSCOTCH_DETERMINISTIC*)      # These fix the seed at compile time as well
    echo "check_context_fixed_seed.sh: the tree is compiled with a flag that fixes the random seed"
    exit 77
    ;;
esac

cat > test_time.c << 'EOT'
#include <stdlib.h>
#include <time.h>

time_t
time (
time_t *            timeptr)
{
  const char *        timestr;
  time_t              timeval;

  timestr = getenv ("TEST_TIME");
  timeval = (time_t) ((timestr != NULL) ? atol (timestr) : 0);
  if (timeptr != NULL)
    *timeptr = timeval;
  return (timeval);
}
EOT
if ! $cc $cflags -I"$tree/src/libscotch" -shared -fPIC -o libvariableseed.so \
     "$tree/src/libscotch/common_integer.c" "$tree/src/libscotch/context.c" test_time.c > build.log 2>&1; then
  cat build.log
  echo "check_context_fixed_seed.sh: cannot compile the library files without -DCOMMON_RANDOM_FIXED_SEED"
  exit 77
fi

# What the runner was told to load over the library (a fix to try) comes first.
# On a tree built with AddressSanitizer, the latter must accept a library
# loaded before it, which defines objects that the library of the tree has.
preload=${WITNESS_PRELOAD:+$WITNESS_PRELOAD:}$PWD/libvariableseed.so
ASAN_OPTIONS=${ASAN_OPTIONS:+$ASAN_OPTIONS:}verify_asan_link_order=0:detect_odr_violation=0
export ASAN_OPTIONS

run () {                                          # run time_value output_file [program argument]
  timeval=$1
  outfile=$2
  shift 2
  if ! env TEST_TIME="$timeval" LD_PRELOAD="$preload" "$prog" "$graf" "$@" > "$outfile"; then
    echo "check_context_fixed_seed.sh: the test program failed"
    exit 1
  fi
}

# Without the option, the seed must follow the clock: else the library that
# was loaded does not behave as one compiled without the flag, and equal
# partitions with the option would prove nothing.
(unset SCOTCH_RANDOM_FIXED_SEED SCOTCH_DETERMINISTIC; run 1000000000 free.1; run 1500000001 free.2) || exit 1
if cmp -s free.1 free.2; then
  echo "check_context_fixed_seed.sh: without the option, the partition does not depend on the time of the launch: cannot check anything"
  exit 77
fi

run 1000000000 fixed.1 $optn
run 1500000001 fixed.2 $optn
if ! cmp -s fixed.1 fixed.2; then
  echo "check_context_fixed_seed.sh: with the fixed random seed option set (${optn:-by the environment}), the partitions computed at two different times differ for $(diff fixed.1 fixed.2 | grep -c '^<') vertices out of $(wc -l < fixed.1)"
  exit 1
fi
exit 0
