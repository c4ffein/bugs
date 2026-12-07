#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> <generator>      (run in a scratch directory)
#
# Runs one of the generators that take a dimension (amk_ccc, amk_fft2,
# amk_hy, gmk_hy, gmk_ub2) with a dimension of as many bits as a
# SCOTCH_Num has, less one: 31, or 63 on a 64-bit build. No SCOTCH_Num can
# number the 2^dimension vertices of such a hypercube, butterfly or
# de Bruijn graph, so the generator must refuse the dimension: an error
# message, a failure status, and nothing computed from it.
#
# exit 0: the dimension is refused; 1: it is not; 77: the generator does
# not run here, even on dimension 2.

tree=${1:?usage: check.sh <scotch tree> <generator>}
tool=${2:?usage: check.sh <scotch tree> <generator>}

[ -x "$tree/bin/$tool" ] || { echo "check.sh: no $tree/bin/$tool" >&2; exit 77; }
"$tree/bin/$tool" 2 small.txt > small.log 2>&1 && [ -s small.txt ] ||
  { echo "check.sh: $tool does not run on dimension 2:" >&2; cat small.log >&2; exit 77; }

if grep -q 'typedef  *int64_t  *SCOTCH_Num;' "$tree/include/scotch.h"; then
  dim=63
else
  dim=31
fi

ulimit -c 0                                       # Without the check, some of them crash, or write for hours
ulimit -f 4096
timeout 10 "$tree/bin/$tool" $dim large.txt > large.log 2>&1
status=$?

if grep 'runtime error:' large.log; then          # On a sanitized build: the line of the shift
  exit 1
fi
if [ $status -ne 1 ] || ! grep -q "$tool: ERROR: " large.log; then
  echo "$tool does not refuse dimension $dim: it ends with status $status, after writing: $(head -n 3 large.txt | tr '\n\t' '  ')"
  exit 1
fi
exit 0
