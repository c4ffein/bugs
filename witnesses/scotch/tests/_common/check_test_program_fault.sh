#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# A test program of src/check/ is there to fail when the library returns a
# wrong result. This script checks that one does: it builds the program of
# the tree, unmodified, with a few library routines replaced by wrappers
# that call the real routine and then, when asked to by the FAULT
# environment variable, spoil its result. The program must then exit with a
# failure status.
#
# Usage: check_test_program_fault.sh tree program wrappers.c fault [arguments of the program…]
#   program    : name of a test program of the tree, src/check/<program>.c
#   wrappers.c : for every routine to replace, a function __wrap_<routine>
#                which calls __real_<routine> (see "--wrap" in ld(1)). With
#                FAULT=<fault> in the environment it spoils the result and
#                writes a line that begins with "FAULT:" on its standard
#                error stream; with FAULT=none it changes nothing. A
#                wrapper that is called after the fault may write a line
#                that begins with "PASSED:": the program went on.
#   fault      : the name of the fault, as wrappers.c knows it
# (run in a scratch directory: the program is built there)
#
# Exit status: 0 when the program fails on the fault; 1 when it exits with
# status 0, or goes on (to a memory error, or to a failure of what it does
# next with the wrong result); 77 when the check cannot be made
# (the program does not build, fails without any fault, or never calls the
# routine in which the fault is).

tree=${1:?usage: check_test_program_fault.sh tree program wrappers.c fault [arguments…]}
prog=${2:?usage: check_test_program_fault.sh tree program wrappers.c fault [arguments…]}
wrap=${3:?usage: check_test_program_fault.sh tree program wrappers.c fault [arguments…]}
fault=${4:?usage: check_test_program_fault.sh tree program wrappers.c fault [arguments…]}
shift 4
me=check_test_program_fault.sh

makevar () {                                      # Value of a variable of Makefile.inc
  sed -n "s/^$1[[:space:]]*=[[:space:]]*//p" "$tree/src/Makefile.inc" | tail -1
}

src=$tree/src/check/$prog.c
[ -f "$src" ]                   || { echo "$me: no $src"; exit 77; }
[ -f "$tree/src/Makefile.inc" ] || { echo "$me: no $tree/src/Makefile.inc"; exit 77; }
cc=$(makevar CCS)
cflags=$(makevar CFLAGS)
ldflags=$(makevar LDFLAGS)

# The program is compiled where it is, as src/check/Makefile does (it
# includes "../libscotch/module.h"); what is written goes here.
wrapopts=$(grep -o '__wrap_[A-Za-z0-9_]*' "$wrap" | sort -u | sed 's/^__wrap_/-Wl,--wrap=/')
if ! { $cc $cflags -I"$tree/include" -c "$src" -o "$prog.o" &&
       $cc $cflags -I"$tree/include" -c "$wrap" -o wrappers.o &&
       $cc $cflags "$prog.o" wrappers.o $wrapopts -L"$tree/lib" -Wl,-rpath,"$tree/lib" -o "$prog" -lscotch -lscotcherr $ldflags; } > build.log 2>&1; then
  tail -n 20 build.log
  echo "$me: cannot build $prog with the wrappers of $(basename "$wrap")"
  exit 77
fi

FAULT=none "./$prog" "$@" > none.log 2>&1
rc=$?
if [ $rc -ne 0 ]; then
  tail -n 5 none.log
  echo "$me: $prog exits with status $rc without any fault"
  exit 77
fi

FAULT=$fault "./$prog" "$@" > fault.log 2>&1
rc=$?
told=$(grep -m 1 '^FAULT:' fault.log)
if [ -z "$told" ]; then
  tail -n 5 fault.log
  echo "$me: $prog never reached the fault \"$fault\" (status $rc)"
  exit 77
fi
echo "$told"
grep ': ERROR: ' fault.log | grep -v 'Sanitizer' | sed 's/^[^ ]*\/\([^\/ ]*: ERROR:\)/\1/' | head -n 4
# A report of the sanitizer, when the tree is built with one: its summary
# line only, the test stands on the exit status.
memory=$(grep -m 1 '^SUMMARY: .*Sanitizer' fault.log | sed -e 's/^SUMMARY: //' -e 's|[^ ]*/||g' | cut -c1-120)
if [ -n "$memory" ]; then
  echo "$me: $prog goes on to a memory error: $memory"
  exit 1
fi
passed=$(grep -m 1 '^PASSED:' fault.log)
if [ -n "$passed" ]; then
  echo "$passed"
  echo "$me: $prog goes on (final status $rc) although ${told#FAULT: }"
  exit 1
fi
if [ $rc -ge 128 ]; then
  echo "$me: $prog goes on and is killed by signal $((rc - 128))"
  exit 1
fi
if [ $rc -eq 0 ]; then
  echo "$me: $prog exits with status 0 although ${told#FAULT: }"
  exit 1
fi
echo "$me: $prog exits with status $rc on the fault"
exit 0
