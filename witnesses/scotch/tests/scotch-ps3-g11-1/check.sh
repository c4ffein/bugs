#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <built scotch tree> garbage|short
#
# mcv is given a file that SCOTCH_meshGeomLoadScot() cannot load.  It must
# end with a failure status and write no mesh.
#
# The tools are linked with libscotcherrexit, whose SCOTCH_errorPrint()
# ends the process: there, mcv never sees the loader return.  The check
# runs mcv with the other error library of the tree, libscotcherr, loaded
# over it: SCOTCH_errorPrint() then returns, as it does in a program that
# links the library the usual way, and what mcv does with the return value
# of the loader shows.
#
# It runs in its working directory and writes nothing elsewhere.

tree=$1
kind=$2
mcv=$tree/bin/mcv
liberr=$tree/lib/libscotcherr.so
mesh=$tree/src/check/data/small2.msh

if [ ! -x "$mcv" ] || [ ! -f "$liberr" ] || [ ! -f "$mesh" ]; then
  echo "check: no mcv, no libscotcherr.so or no small2.msh in $tree"
  exit 77
fi

case $kind in
  garbage)                                        # Not a mesh file: rejected at its first value
    echo "this is not a mesh" > input.msh ;;
  short)                                          # A mesh file cut in its sixth vertex: rejected once the arrays are allocated
    head -8 "$mesh" > input.msh ;;
  *)
    echo "usage: check.sh tree garbage|short"
    exit 2 ;;
esac

# A sanitized mcv wants its run-time first in the list of libraries.
ASAN_OPTIONS="${ASAN_OPTIONS:+$ASAN_OPTIONS:}verify_asan_link_order=0"
export ASAN_OPTIONS

LD_LIBRARY_PATH="$tree/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" LD_PRELOAD="$liberr" \
  "$mcv" input.msh output.msh -is -os > mcv.log 2>&1
stat=$?
cat mcv.log

if ! grep -q "ERROR: meshLoad: bad input" mcv.log; then # The loader must have refused the file, and said so
  echo "check: the mesh loader did not report the invalid file"
  exit 1
fi
if grep -q -E "AddressSanitizer|runtime error:" mcv.log; then
  echo "check: mcv went on with the mesh that was not loaded (memory error above)"
  exit 1
fi
if [ $stat -eq 0 ]; then
  echo "check: mcv exited with status 0 after the mesh loader failed, and wrote $(wc -c < output.msh) bytes of mesh"
  exit 1
fi
if [ $stat -gt 128 ]; then
  echo "check: mcv was killed by signal $((stat - 128)) after the mesh loader failed"
  exit 1
fi
if [ -s output.msh ]; then
  echo "check: mcv wrote $(wc -c < output.msh) bytes of mesh after the mesh loader failed"
  exit 1
fi

exit 0
