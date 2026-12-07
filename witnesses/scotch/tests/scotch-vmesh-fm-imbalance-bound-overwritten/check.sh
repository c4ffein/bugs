#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# check.sh <scotch tree>
#
# vmeshSeparateFm() computes ncmploaddltmat, the largest imbalance it allows,
# at its very beginning, before the test that calls vmeshSeparateGg() on a
# mesh without frontier.  This checks that every value computed for it there
# can reach that test: no unconditional assignment at function level may
# follow another assignment of the same variable, which it would make dead.
# Exit 0: no computation is overwritten; 1: one is; 77: the file or the
# beginning of the routine is not what this check knows.

file=$1/src/libscotch/vmesh_separate_fm.c
[ -r "$file" ] || { echo "check: no $file"; exit 77; }

awk '
  /^vmeshSeparateFm \(/ { infn = 1 }              # Start of the routine
  infn != 1             { next }
  /meshptr->fronnbr == 0/ {                       # The test that first uses the bound
    used = 1
    exit
  }
  /^ *ncmploaddltmat[ \t]*=[^=]/ {                # An assignment of the bound
    if (($0 ~ /^  ncmploaddltmat/) && (setnbr > 0)) { # Unconditional, at function level, after another one
      printf "%s\n%s:%d: ncmploaddltmat is assigned again before any use, the value computed up to line %d is dead\n", $0, FILENAME, FNR, setnum
      dead = 1
    }
    setnbr ++
    setnum = FNR
  }
  END {
    if ((used != 1) || (setnbr == 0)) {
      print "check: the beginning of vmeshSeparateFm() is not as expected"
      exit 77
    }
    exit dead
  }' "$file"
