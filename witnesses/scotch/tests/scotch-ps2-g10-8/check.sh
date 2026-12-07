#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# Usage: check.sh <tree>
#
# Checks that every error message of the routine hmeshMesh(), in
# src/libscotch/hmesh_mesh.c, names hmeshMesh, as the messages of Scotch
# start with the name of the routine that prints them. Exits with 1 and
# shows the lines when one names another routine.

file="$1/src/libscotch/hmesh_mesh.c"

if [ ! -f "$file" ]; then
  echo "check.sh: $file not found"
  exit 2
fi

awk '
  /^hmeshMesh \(/ { inside = 1 }
  inside && /errorPrint[ ]*\("/ {
    msgnbr ++
    if ($0 !~ /errorPrint[ ]*\("hmeshMesh: /) {
      printf ("hmesh_mesh.c:%d: message of hmeshMesh() names another routine: %s\n", FNR, $0)
      badnbr ++
    }
  }
  inside && /^}/ { inside = 0 }
  END {
    if (msgnbr == 0) {
      print "check.sh: no error message found in hmeshMesh()"
      exit 2
    }
    exit ((badnbr > 0) ? 1 : 0)
  }' "$file"
