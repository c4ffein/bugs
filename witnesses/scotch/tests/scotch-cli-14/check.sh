#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> gcv|mcv            (run in a scratch directory)
#
# The file converters gcv (graphs) and mcv (meshes) take the format of
# their output file as the letter that follows "-o", as they take the one
# of their input file after "-i". This script gives the converter a
# letter that is no output format, 'Z', and checks that the option is
# refused as "-iZ" is: an error message that names it, a failure status.
#
# exit 0: "-oZ" is refused; 1: it is not; 77: the converter does not run
# here, even with the output format of its manual.

tree=${1:?usage: check.sh <scotch tree> gcv|mcv}
tool=${2:?usage: check.sh <scotch tree> gcv|mcv}

case $tool in
  gcv) file=$tree/src/check/data/m4x4.grf ;;
  mcv) file=$tree/src/check/data/small2.msh ;;
  *)   echo "check.sh: $tool: gcv or mcv" >&2; exit 77 ;;
esac

[ -x "$tree/bin/$tool" ] || { echo "check.sh: no $tree/bin/$tool" >&2; exit 77; }
[ -f "$file" ]           || { echo "check.sh: no $file" >&2; exit 77; }

ulimit -c 0

"$tree/bin/$tool" -is -os "$file" valid.out > valid.log 2>&1 && [ -s valid.out ] ||
  { echo "check.sh: $tool -is -os does not convert $file:" >&2; cat valid.log >&2; exit 77; }

"$tree/bin/$tool" -is -iZ "$file" input.out > input.log 2>&1
if [ $? -ne 1 ] || ! grep -q "$tool: ERROR: main: unprocessed option '-iZ'" input.log; then
  echo "check.sh: $tool does not refuse the input format 'Z' either:" >&2; cat input.log >&2
  exit 77
fi

"$tree/bin/$tool" -is -oZ "$file" unknown.out > unknown.log 2>&1
status=$?
cat unknown.log

if grep -q 'runtime error:\|ERROR: AddressSanitizer' unknown.log; then
  exit 1
fi
if [ $status -eq 0 ]; then
  if [ -s unknown.out ]; then
    echo "$tool -oZ: the unknown output format 'Z' is accepted (status 0), and a file of $(wc -c < unknown.out) bytes written in another format"
  else
    echo "$tool -oZ: the unknown output format 'Z' is accepted (status 0)"
  fi
  exit 1
fi
if ! grep -q "$tool: ERROR: main: unprocessed option '-oZ'" unknown.log; then
  echo "$tool -oZ: ends with status $status, without the message that refuses the option"
  exit 1
fi
exit 0
