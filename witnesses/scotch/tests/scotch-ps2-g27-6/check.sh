#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree>      (run in a scratch directory)
#
# The tests of Scotch exist twice: as targets of src/check/Makefile and as
# add_test() commands of src/check/CMakeLists.txt. This script takes the
# commands of the Makefile target check_prog_gmk (the graph generators,
# each piped into gtst) and checks that the CMake file runs each of them,
# with the same options.
#
# Both sides are reduced to "program arguments | program":
#   $(EXECS) $(SCOTCHBINDIR)/gmk_m2 -b1 -e 5 4 -g/dev/null | $(SCOTCHBINDIR)/gtst
#   add_test(NAME ... COMMAND ${BASH} -c "'$<TARGET_FILE:gmk_m2>' -b1 -e 5 4 -g${dev_null} | '$<TARGET_FILE:gtst>'")
#
# exit 0: fine; 1: a command of the Makefile is not run by CMake;
# 77: one of the two files, or the target, is not there.

tree=${1:?usage: check.sh <scotch tree>}
mkf=src/check/Makefile
cml=src/check/CMakeLists.txt

[ -f "$tree/$mkf" ] && [ -f "$tree/$cml" ] || { echo "check.sh: no $mkf or no $cml in $tree" >&2; exit 77; }

# The recipe of check_prog_gmk.
awk '
  /^check_prog_gmk[ \t]*:/ { on = 1; next }
  on && /^\t/              { print; next }
  on                       { exit }' "$tree/$mkf" |
  sed -e 's/^[ 	]*//' -e 's/\$(EXECS)[ 	]*//' -e 's|\$(SCOTCHBINDIR)/||g' -e 's/[ 	][ 	]*/ /g' -e 's/ *$//' > makefile.txt
[ -s makefile.txt ] || { echo "check.sh: $mkf has no target check_prog_gmk" >&2; exit 77; }

# The shell commands of the add_test() of the CMake file.
grep -E '^[ 	]*add_test[ 	]*\(.*COMMAND[ 	]+\$\{BASH\}[ 	]+-c[ 	]+"' "$tree/$cml" |
  sed -e 's/^.*COMMAND[ 	]*\${BASH}[ 	]*-c[ 	]*"//' -e 's/")[ 	]*$//' \
      -e "s/'\\\$<TARGET_FILE:\\([A-Za-z0-9_]*\\)>'/\\1/g" -e 's/\$<TARGET_FILE:\([A-Za-z0-9_]*\)>/\1/g' \
      -e 's|\${dev_null}|/dev/null|g' -e 's/[ 	][ 	]*/ /g' -e 's/ *$//' > cmake.txt

status=0
while IFS= read -r cmd; do
  grep -q -x -F -e "$cmd" cmake.txt && continue
  num=$(grep -n -F -e "$(printf '%s\n' "$cmd" | sed 's/ |.*//;s/^[^ ]* //')" "$tree/$mkf" | head -n 1 | cut -d: -f1)
  echo "$mkf:$num: \"$cmd\" is run by no add_test() of $cml"
  status=1
done < makefile.txt
exit $status
