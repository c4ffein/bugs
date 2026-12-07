#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> freebsd | idxsize
#
# Two lines of src/CMakeLists.txt, read as CMake reads them (no cmake is
# needed).
#
#   freebsd  the if() that sets OS_IS_FREEBSD compares the name of the host
#            system with FreeBSD: its left operand is one reference to
#            CMAKE_HOST_SYSTEM_NAME, with nothing after its closing brace.
#            (With "${CMAKE_HOST_SYSTEM_NAME}}" the operand is "FreeBSD}".)
#   idxsize  an IDXSIZE that is neither 32 nor 64 is refused by a message
#            that speaks of the index size, not by the message of the
#            INTSIZE test above it ("Invalid integer size value").
#
# exit 0: the line is right; 1: it is not; 77: it cannot be found.

usage='usage: check.sh <scotch tree> freebsd | idxsize'
tree=${1:?$usage}
mode=${2:?$usage}
rel=src/CMakeLists.txt
[ -f "$tree/$rel" ] || { echo "check.sh: no $tree/$rel" >&2; exit 77; }

case $mode in
freebsd)
  # The condition of the if() whose body sets OS_IS_FREEBSD.
  awk -v rel="$rel" '
    /^[ \t]*#/ { next }
    /^[ \t]*if[ \t]*\(/ { cond = $0; line = NR }
    /^[ \t]*set[ \t]*\([ \t]*OS_IS_FREEBSD[ \t]+ON[ \t]*\)/ { found = 1; exit }
    END {
      if (! found || cond == "") { print "check.sh: no if() around set(OS_IS_FREEBSD ON) in " rel; exit 77 }
      sub (/^[ \t]*if[ \t]*\([ \t]*/, "", cond)
      n = split (cond, word, /[ \t]+/)
      left = word[1]
      gsub (/"/, "", left)
      if (word[2] != "MATCHES" || left !~ /CMAKE_HOST_SYSTEM_NAME/) {
        print "check.sh: " rel ":" line ": not the test that was expected: if(" cond; exit 77
      }
      if (left == "${CMAKE_HOST_SYSTEM_NAME}" || left == "CMAKE_HOST_SYSTEM_NAME")
        exit 0
      value = left
      sub (/\$\{CMAKE_HOST_SYSTEM_NAME\}/, "FreeBSD", value)
      print rel ":" line ": the FreeBSD test compares " left ", which is \"" value "\" on a FreeBSD host, not \"FreeBSD\""
      exit 1
    }' "$tree/$rel"
  exit $?
  ;;
idxsize)
  # The message(FATAL_ERROR ...) of the if(NOT IDXSIZE STREQUAL "") block.
  awk -v rel="$rel" '
    /^[ \t]*#/ { next }
    /^[ \t]*if[ \t]*\([ \t]*NOT[ \t]+IDXSIZE[ \t]+STREQUAL[ \t]+""[ \t]*\)/ { depth = 1; next }
    depth && /^[ \t]*if[ \t]*\(/ { depth ++ }
    depth && /^[ \t]*endif[ \t]*\(/ { depth -- }
    depth && /^[ \t]*message[ \t]*\([ \t]*FATAL_ERROR[ \t]/ {
      text = $0; line = NR
      sub (/^[ \t]*message[ \t]*\([ \t]*FATAL_ERROR[ \t]+"?/, "", text)
      sub (/"?[ \t]*\)[ \t]*$/, "", text)
      found = 1
      if (tolower (text) !~ /index|idxsize/) {
        print rel ":" line ": an invalid IDXSIZE is refused with \"" text "\": the message does not name the index size"
        status = 1
      }
    }
    END {
      if (! found) { print "check.sh: no message(FATAL_ERROR ...) in the IDXSIZE block of " rel; exit 77 }
      exit status
    }' "$tree/$rel"
  exit $?
  ;;
*)
  echo "$usage" >&2
  exit 77
  ;;
esac
