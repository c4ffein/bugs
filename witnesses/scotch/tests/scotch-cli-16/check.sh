#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> i|p|t|v            (run in a scratch directory)
#
# The mesh writers of gout (Inventor, PostScript, Tulip, VTK) place the
# vertices at the coordinates of the geometry file. With "-gn" no geometry
# is read, and a mesh cannot be drawn: the writer says "geometry not
# provided" and gout fails. This script asks for a mesh without geometry,
# of a graph numbered from 1, and checks that this is what happens, as it
# does for the same graph numbered from 0.
#
# exit 0: the writer refuses to draw; 1: it does anything else, or it
# refuses after a report of the sanitizers; 77: gout does not refuse the
# graph numbered from 0 either.

tree=${1:?usage: check.sh <scotch tree> i|p|t|v}
form=${2:?usage: check.sh <scotch tree> i|p|t|v}

case $form in
  i) name=outDrawInvMesh ;;
  p) name=outDrawPosMesh ;;
  t) name=outDrawTulMesh ;;
  v) name=outDrawVtkMesh ;;
  *) echo "check.sh: $form: i, p, t or v" >&2; exit 77 ;;
esac
mesg="gout: ERROR: $name: geometry not provided"

[ -x "$tree/bin/gout" ] || { echo "check.sh: no $tree/bin/gout" >&2; exit 77; }
for base in 0 1; do
  [ -f "$tree/src/check/data/m4x4$( [ $base -eq 1 ] && echo _b1 ).grf" ] || { echo "check.sh: no 4 x 4 grid of base $base in $tree/src/check/data" >&2; exit 77; }
done

ulimit -c 0

"$tree/bin/gout" "$tree/src/check/data/m4x4.grf" /dev/null /dev/null base0.out -mn -gn "-O$form" > base0.log 2>&1
if [ $? -ne 1 ] || ! grep -q "$mesg" base0.log; then
  echo "check.sh: gout -gn -O$form does not refuse the graph numbered from 0:" >&2; cat base0.log >&2
  exit 77
fi

"$tree/bin/gout" "$tree/src/check/data/m4x4_b1.grf" /dev/null /dev/null base1.out -mn -gn "-O$form" > base1.log 2>&1
status=$?
head -n 40 base1.log

if grep -q 'runtime error:\|ERROR: AddressSanitizer' base1.log; then
  exit 1
fi
if [ $status -gt 128 ]; then
  echo "gout -gn -O$form, graph numbered from 1: killed by signal $((status - 128))"
  exit $status
fi
if [ $status -ne 1 ] || ! grep -q "$mesg" base1.log; then
  echo "gout -gn -O$form, graph numbered from 1: ends with status $status, not on \"$name: geometry not provided\""
  exit 1
fi
exit 0
