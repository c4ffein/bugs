#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> <template>      (run in a scratch directory)
#
# <template> is a file of src/Make.inc/. Every "-D<MACRO>" of it must name
# a macro that some source file of src/ tests in a preprocessor condition
# (#if, #ifdef, #ifndef, #elif): a template that defines another name
# selects nothing, and the build silently lacks what its author asked for.
#
# Left out: the macros given a value (-Dcpu_set_t=cpuset_t), which replace
# text, and the names that begin with an underscore, which belong to the
# system (-D__BSD_VISIBLE, -D_ALL_SOURCE).
#
# exit 0: fine; 1: the template defines a macro that nothing tests;
# 77: no such template.

tree=${1:?usage: check.sh <scotch tree> <template>}
name=${2:?usage: check.sh <scotch tree> <template>}
rel=src/Make.inc/$name

[ -f "$tree/$rel" ] || { echo "check.sh: no $tree/$rel" >&2; exit 77; }

# Every identifier of a preprocessor condition of the sources.
find "$tree/src" \( -name '*.c' -o -name '*.h' -o -name '*.l' -o -name '*.y' \) -print | xargs awk '
  /^[ \t]*#[ \t]*(if|ifdef|ifndef|elif)([ \t(]|$)/ || more {
    line = $0
    more = (line ~ /\\$/)
    gsub (/\/\*.*\*\//, " ", line)
    gsub (/[^A-Za-z0-9_]+/, "\n", line)
    print line
  }' | sort -u > tested.txt

status=0
for macro in $(grep -v '^[ 	]*#' "$tree/$rel" | grep -o -E -e '-D[A-Za-z_][A-Za-z0-9_]*(=[^ 	]*)?' | sed 's/^-D//' | sort -u); do
  case $macro in *=* | _*) continue ;; esac
  grep -q -x -e "$macro" tested.txt && continue
  num=$(grep -n -e "-D$macro\\([^A-Za-z0-9_]\\|\$\\)" "$tree/$rel" | grep -v '^[0-9]*:[ 	]*#' | head -n 1 | cut -d: -f1)
  echo "$rel:$num: defines $macro, which no source file of src/ tests"
  status=1
done
exit $status
