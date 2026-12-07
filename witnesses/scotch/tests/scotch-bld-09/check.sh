#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> <generated header>
#
# Reads, in src/libscotch/CMakeLists.txt, the add_custom_command() whose
# OUTPUT is the given header, and checks that every file of the source
# directory that its COMMAND reads (an argument of the form
# ${CMAKE_CURRENT_SOURCE_DIR}/<file>) is also listed after DEPENDS, as
# <file> or as ${CMAKE_CURRENT_SOURCE_DIR}/<file>. Otherwise the header is
# not made again when that file changes.
#
# exit 0: fine; 1: an input of the command is not a dependency;
# 77: no such custom command.

tree=${1:?usage: check.sh <scotch tree> <generated header>}
head=${2:?usage: check.sh <scotch tree> <generated header>}
rel=src/libscotch/CMakeLists.txt

[ -f "$tree/$rel" ] || { echo "check.sh: no $tree/$rel" >&2; exit 77; }

awk -v head="$head" -v rel="$rel" '
  function keyword (t) {
    return (t ~ /^(OUTPUT|COMMAND|ARGS|DEPENDS|MAIN_DEPENDENCY|BYPRODUCTS|IMPLICIT_DEPENDS|WORKING_DIRECTORY|COMMENT|DEPFILE|JOB_POOL|VERBATIM|APPEND|USES_TERMINAL|COMMAND_EXPAND_LISTS)$/)
  }
  function check (  n, i, t, tok, state, isout, nin, ndep, in_, innum, dep, j, ok, bad) {
    n = split (text, tok, /[ \t\n()]+/)
    state = ""
    for (i = 1; i <= n; i ++) {
      t = tok[i]
      if (t == "") continue
      if (keyword (t)) { state = t; continue }
      gsub (/"/, "", t)
      if (state == "OUTPUT" && (t == head || t ~ ("/" head "$"))) isout = 1
      if (state == "COMMAND" && t ~ /^\$\{CMAKE_CURRENT_SOURCE_DIR\}\//) in_[++ nin] = t
      if (state == "DEPENDS" || state == "MAIN_DEPENDENCY") dep[++ ndep] = t
    }
    if (! isout) return
    found = 1
    for (i = 1; i <= nin; i ++) {
      t = in_[i]
      sub (/^\$\{CMAKE_CURRENT_SOURCE_DIR\}\//, "", t)
      ok = 0
      for (j = 1; j <= ndep; j ++)
        if (dep[j] == t || dep[j] == in_[i]) ok = 1
      if (! ok) {
        deps = ""
        for (j = 1; j <= ndep; j ++) deps = deps (j > 1 ? " " : "") dep[j]
        print rel ":" first ": the command that generates " head " reads " t ", which is not among its DEPENDS (" deps ")"
        status = 1
      }
    }
  }
  /^[ \t]*#/ { next }
  ! on && /^[ \t]*add_custom_command[ \t]*\(/ { on = 1; text = ""; first = NR }
  on {
    text = text "\n" $0
    if ($0 ~ /\)[ \t]*$/) { on = 0; check () }
  }
  END {
    if (! found) { print "check.sh: " rel ": no add_custom_command() with OUTPUT " head > "/dev/stderr"; exit 77 }
    exit status
  }' "$tree/$rel"
