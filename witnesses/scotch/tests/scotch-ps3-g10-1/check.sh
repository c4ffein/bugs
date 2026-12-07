#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <built scotch tree> <test program>
#
# Runs the test program on a mesh that makes vmeshSeparateFm() grow its
# hash tables while it computes the initial gains of the frontier.
#
# In a tree in which vmeshSeparateFmResize() is finished, the library is
# tested as it is.  In 7.0.18 the routine ends with exit (1), so that what
# follows a resize never runs: the script then completes the routine in a
# copy of vmesh_separate_fm.c (resize-completed.patch), compiles the copy
# with the flags of the tree into a shared object, and preloads it over
# the library.  Nothing is written outside of the working directory.

tree=$1
test=$2
srcd=$tree/src/libscotch
here=$(dirname "$0")

if [ ! -f "$srcd/vmesh_separate_fm.c" ] || [ ! -f "$tree/src/Makefile.inc" ]; then
  echo "check: $tree is not a built Scotch tree"
  exit 77
fi

if ! grep -q 'hertnum no longer valid' "$srcd/vmesh_separate_fm.c"; then # Resize routine is finished
  exec "$test" star 1100 separate 10
fi

if ! command -v patch > /dev/null; then
  echo "check: patch(1) is needed to complete the resize routine"
  exit 77
fi
cp "$srcd/vmesh_separate_fm.c" "$srcd/vmesh_separate_fm.h" . || exit 77
chmod u+w vmesh_separate_fm.c vmesh_separate_fm.h
if ! patch -s -p3 < "$here/resize-completed.patch"; then
  echo "check: cannot complete the resize routine of this tree"
  exit 77
fi

ccs=$(sed -n 's/^CCS[[:space:]]*=[[:space:]]*//p' "$tree/src/Makefile.inc")
cfl=$(sed -n 's/^CFLAGS[[:space:]]*=[[:space:]]*//p' "$tree/src/Makefile.inc")
if ! ${ccs:-cc} $cfl -I. -I"$srcd" -shared -fPIC vmesh_separate_fm.c -o vmesh_separate_fm.so; then
  echo "check: cannot compile the completed routine"
  exit 77
fi

ASAN_OPTIONS=${ASAN_OPTIONS:+$ASAN_OPTIONS:}verify_asan_link_order=0 \
LD_PRELOAD=$PWD/vmesh_separate_fm.so "$test" star 1100 separate 10
