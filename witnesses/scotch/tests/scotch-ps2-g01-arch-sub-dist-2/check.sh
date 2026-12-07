#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# check.sh <tree>
#
# archDistArchBuild() is the only routine that builds a "dist" architecture
# in memory.  The script looks for its definition in arch_dist.c, then for
# a call to it in any C file of the tree (library, tools, tests, esmumps,
# MeTiS compatibility), comments left out.
#
# Exit: 0 when the routine has a caller or is not defined any more, 1 when
# it is defined and nothing calls it, 77 when the sources are not there.

tree=$1
src=$tree/src
def=$src/libscotch/arch_dist.c

[ -d "$src/libscotch" ] || { echo "check: no sources at $src"; exit 77; }

if [ ! -f "$def" ] || ! grep -q '^archDistArchBuild[[:space:]]*(' "$def"; then
  echo "check: archDistArchBuild is not defined any more"
  exit 0
fi

# A call is the name followed by "(" anywhere but at the beginning of a
# line, which is where upstream's style puts the name of a definition.
# The awk program takes the comments out of every line first.
calls=$(find -L "$src" -name '*.c' -exec awk '
  FNR == 1 { incomment = 0 }
  {
    line = $0; code = ""
    while (length (line) > 0) {
      if (incomment) {
        i = index (line, "*/")
        if (i == 0) line = ""
        else { line = substr (line, i + 2); incomment = 0 }
      }
      else {
        i = index (line, "/*")
        if (i == 0) { code = code line; line = "" }
        else { code = code substr (line, 1, i - 1) " "; line = substr (line, i + 2); incomment = 1 }
      }
    }
    if (code ~ /[^A-Za-z0-9_]archDistArchBuild[ \t]*\(/)
      print FILENAME ":" FNR ":" code
  }' {} +)

if [ -z "$calls" ]; then
  echo "check: archDistArchBuild is defined at $(grep -n '^archDistArchBuild[[:space:]]*(' "$def" | cut -d: -f1 | sed 's/^/arch_dist.c:/') and no C file of src/ calls it"
  exit 1
fi

echo "$calls"
exit 0
