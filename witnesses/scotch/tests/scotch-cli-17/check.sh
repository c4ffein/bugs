#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> <output option>    (run in a scratch directory)
#
# The "-O" option of gout takes the letter of an output format and,
# between braces, arguments for it: "-Oi{c}" asks for an Inventor file in
# color. This script gives gout an option the braces of which are not
# closed, and checks that gout refuses it as it refuses any other
# malformed option: "main: error in output option string", and a failure
# status.
#
# exit 0: the option is refused; 1: it is not; the status of gout when a
# signal killed it; 77: gout does not accept "-Oi{c}" here.

tree=${1:?usage: check.sh <scotch tree> <output option>}
optn=${2:?usage: check.sh <scotch tree> <output option>}
here=$(dirname "$0")

[ -x "$tree/bin/gout" ] || { echo "check.sh: no $tree/bin/gout" >&2; exit 77; }

ulimit -c 0

"$tree/bin/gout" "$here/grid.grf" "$here/grid.xyz" /dev/null closed.out -mn '-Oi{c}' > closed.log 2>&1 && [ -s closed.out ] ||
  { echo "check.sh: gout -Oi{c} does not draw the grid:" >&2; cat closed.log >&2; exit 77; }

"$tree/bin/gout" "$here/grid.grf" "$here/grid.xyz" /dev/null open.out -mn "$optn" > open.log 2>&1
status=$?
head -n 40 open.log

if grep -q 'runtime error:\|ERROR: AddressSanitizer' open.log; then
  exit 1
fi
if [ $status -gt 128 ]; then
  echo "gout $optn: killed by signal $((status - 128))"
  exit $status
fi
if [ $status -ne 1 ] || ! grep -q 'gout: ERROR: main: error in output option string' open.log; then
  echo "gout $optn: ends with status $status, not on \"main: error in output option string\""
  exit 1
fi
exit 0
