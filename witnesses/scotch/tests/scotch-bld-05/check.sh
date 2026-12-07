#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree>
#
# Reads the add_test() commands of src/check/CMakeLists.txt. A test that
# computes a partition with overlap ("gpart -o", which writes -1 for the
# vertices of the separator) and then gives the file to gmtst must call
# "gmtst -o": without the option gmtst reads the file as a plain mapping,
# prints figures that mean nothing and succeeds.
#
# exit 0: every such gmtst has -o; 1: one has not; 77: the file has no
# such test.

tree=${1:?usage: check.sh <scotch tree>}
rel=src/check/CMakeLists.txt

[ -f "$tree/$rel" ] || { echo "check.sh: no $tree/$rel" >&2; exit 77; }

awk -v rel="$rel" '
  /^[ \t]*#/ { next }
  /^[ \t]*add_test[ \t]*\(/ {                     # A new test: forget the files of the previous one
    name = $0
    sub (/^[ \t]*add_test[ \t]*\([ \t]*NAME[ \t]+/, "", name); sub (/[ \t].*$/, "", name)
    split ("", ovl)
  }
  name == "" { next }
  {
    line = $0
    sub (/\\[ \t]*$/, "", line)                   # Continuation of the quoted command
    ncmd = split (line, cmd, /&&|;/)
    for (c = 1; c <= ncmd; c ++) {
      prog = ""; opto = 0; map = ""
      ntok = split (cmd[c], tok, /[ \t]+/)
      for (t = 1; t <= ntok; t ++) {
        word = tok[t]
        gsub (/["\047()]/, "", word)
        if (word ~ /TARGET_FILE:gpart>$/) prog = "gpart"
        else if (word ~ /TARGET_FILE:gmtst>$/) prog = "gmtst"
        else if (prog != "" && word == "-o") opto = 1
        else if (prog != "" && word ~ /\.map$/) map = word
      }
      if (prog == "gpart" && opto && map != "") ovl[map] = 1
      if (prog == "gmtst" && (map in ovl)) {
        found ++
        if (! opto) {
          print rel ":" NR ": test " name ": gmtst is given " map ", which \"gpart -o\" wrote, without -o: it reads the partition with overlap as a plain mapping"
          status = 1
        }
      }
    }
  }
  END {
    if (! found) { print "check.sh: " rel ": no test gives gmtst a file written by gpart -o" > "/dev/stderr"; exit 77 }
    if (! status) print rel ": the " found " gmtst commands that read a file written by gpart -o have -o"
    exit status
  }' "$tree/$rel"
