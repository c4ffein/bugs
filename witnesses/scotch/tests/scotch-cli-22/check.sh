#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# src/esmumps/test_esmumps.c is the test program of libesmumps: it is there
# to fail when ESMUMPSF() returns an error. This script checks that it does:
# it builds the program of the tree, unmodified and as src/esmumps/Makefile
# builds it, with ESMUMPSF() replaced by a routine that only returns the
# status it is told to return (esmumpsf_status.c), and runs it.
#
# usage: check.sh <scotch tree> error|print     (run in a scratch directory)
#   error : ESMUMPSF() returns 1, the value that esmumps() returns on error
#           and that MUMPS takes for one (it tests NCMPA .NE. 0). The
#           program must exit with a failure status.
#   print : ESMUMPSF() returns a negative status that does not fit in an
#           int. The program must fail and its message must show that
#           status. Decides only in a tree with 64-bit integers.
#
# exit 0: the program does it; 1: it does not; 77: it cannot be decided
# here (the program does not build, or fails on status 0).

usage='usage: check.sh <scotch tree> error|print'
tree=${1:?$usage}
mode=${2:?$usage}
dir=$(dirname "$0")

makevar () {                                      # Value of a variable of Makefile.inc
  sed -n "s/^$1[[:space:]]*=[[:space:]]*//p" "$tree/src/Makefile.inc" | tail -1
}

src=$tree/src/esmumps/test_esmumps.c
[ -f "$src" ]                   || { echo "check.sh: no $src"; exit 77; }
[ -f "$tree/src/Makefile.inc" ] || { echo "check.sh: no $tree/src/Makefile.inc"; exit 77; }
cc=$(makevar CCS)
cflags=$(makevar CFLAGS)
ldflags=$(makevar LDFLAGS)

# The program is compiled where it is (it includes the "module.h" of its
# directory); what is written goes here.
if ! { $cc $cflags -I"$tree/src/libscotch" -I"$tree/include" -c "$src" -o test_esmumps.o &&
       $cc $cflags -I"$tree/include" -c "$dir/esmumpsf_status.c" -o esmumpsf_status.o &&
       $cc $cflags test_esmumps.o esmumpsf_status.o -o test_esmumps -L"$tree/lib" -Wl,-rpath,"$tree/lib" -lesmumps -lscotch -lscotcherrexit $ldflags; } > build.log 2>&1; then
  tail -n 20 build.log
  echo "check.sh: cannot build test_esmumps"
  exit 77
fi
graph=$tree/src/check/data/m4x4.grf

run () {                                          # run <status>: sets rc, leaves the output in run.log
  ESMUMPSF_STATUS=$1 ./test_esmumps "$graph" > run.log 2>&1
  rc=$?
  if ! grep -q '^STATUS: ' run.log; then
    tail -n 5 run.log
    echo "check.sh: test_esmumps never called ESMUMPSF (status $rc)"
    exit 77
  fi
}

run 0
if [ $rc -ne 0 ]; then
  tail -n 5 run.log
  echo "check.sh: test_esmumps exits with status $rc when ESMUMPSF returns 0"
  exit 77
fi

case $mode in
  error)
    run 1
    if [ $rc -eq 0 ]; then
      echo "check.sh: test_esmumps exits with status 0 although ESMUMPSF returned the error status 1"
      exit 1
    fi
    ;;
  print)
    status=-4294967295                            # Its 32 lower bits are those of 1
    run $status
    if grep -q '^STATUS: .* of 32 bits$' run.log; then
      echo "check.sh: integers are of 32 bits in this tree: every status fits in an int"
      exit 77
    fi
    if [ $rc -eq 0 ]; then
      echo "check.sh: test_esmumps exits with status 0 although ESMUMPSF returned the error status $status"
      exit 1
    fi
    told=$(grep 'ESMUMPSF' run.log | grep -v '^STATUS: ' | sed 's/^[^ ]*: ERROR: //' | head -n 1)
    case $told in
      *"$status"*) ;;
      *) echo "check.sh: ESMUMPSF returned $status and test_esmumps reports: $told"
         exit 1 ;;
    esac
    ;;
  *)
    echo "$usage"
    exit 77
    ;;
esac
if [ $rc -ge 128 ]; then
  tail -n 5 run.log
  echo "check.sh: test_esmumps was killed by signal $((rc - 128))"
  exit 77
fi
grep -v '^STATUS: ' run.log | sed 's/^[^ ]*: ERROR: //' | tail -n 1
exit 0
