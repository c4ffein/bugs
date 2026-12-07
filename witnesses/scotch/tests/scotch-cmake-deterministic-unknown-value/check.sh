#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> text              (run in a scratch directory)
#        check.sh <scotch tree> cmake <value>
#
# SCOTCH_DETERMINISTIC is NONE, FIXED_SEED (the default) or FULL. A value
# that is none of the three (a typing mistake) must not give, without a
# word, a library whose random generator is seeded by the clock.
#
#   text   reads src/libscotch/CMakeLists.txt: in the if()/elseif()/else()
#          chain that compares SCOTCH_DETERMINISTIC with STREQUAL, the
#          else() branch, taken for any other value, has a
#          message(FATAL_ERROR|SEND_ERROR|WARNING ...). Also fine: such a
#          message about SCOTCH_DETERMINISTIC anywhere before, in that
#          file or in the top-level CMakeLists.txt.
#   cmake  configures the tree with -DSCOTCH_DETERMINISTIC=<value>: CMake
#          must stop or warn about the value, or not report "Determinism:
#          none" (a value in another case may as well be accepted).
#
# exit 0: fine; 1: the value is silently taken for NONE; 77: cannot be
# decided here.

tree=${1:?usage: check.sh <scotch tree> text | cmake <value>}
mode=${2:?usage: check.sh <scotch tree> text | cmake <value>}
rel=src/libscotch/CMakeLists.txt

[ -f "$tree/$rel" ] && [ -f "$tree/CMakeLists.txt" ] || { echo "check.sh: no $rel or no CMakeLists.txt in $tree" >&2; exit 77; }

case $mode in
text)
  # A message of rejection that names the variable, anywhere.
  for f in CMakeLists.txt $rel; do
    if grep -v '^[ 	]*#' "$tree/$f" | grep -E 'message[ 	]*\([ 	]*(FATAL_ERROR|SEND_ERROR|WARNING)' | grep -q 'SCOTCH_DETERMINISTIC'; then
      exit 0
    fi
  done
  awk -v rel="$rel" '
    /^[ \t]*#/ { next }
    # The chain: an if() on SCOTCH_DETERMINISTIC ... STREQUAL, to its endif().
    ! chain && /^[ \t]*if[ \t]*\(.*SCOTCH_DETERMINISTIC.*STREQUAL/ { chain = 1; depth = 1; found = 1; branch = "if"; next }
    ! chain { next }
    /^[ \t]*if[ \t]*\(/ { depth ++; next }
    /^[ \t]*endif[ \t]*\(/ {
      if (-- depth == 0) { chain = 0; if (! haselse) { silent = 1; where = NR } }
      next
    }
    depth == 1 && /^[ \t]*elseif[ \t]*\(/ { branch = "elseif"; next }
    depth == 1 && /^[ \t]*else[ \t]*\(/   { branch = "else"; haselse = 1; where = NR; next }
    branch == "else" && /message[ \t]*\([ \t]*(FATAL_ERROR|SEND_ERROR|WARNING)/ { told = 1 }
    END {
      if (! found) { print "check.sh: " rel ": no if() chain on SCOTCH_DETERMINISTIC" > "/dev/stderr"; exit 77 }
      if (haselse && told) exit 0
      if (haselse)
        print rel ":" where ": else() takes any value of SCOTCH_DETERMINISTIC that is not tested above, without an error or a warning: a misspelt value silently builds as NONE"
      else
        print rel ":" where ": the tests on SCOTCH_DETERMINISTIC have no else(): a misspelt value silently builds as NONE"
      exit 1
    }' "$tree/$rel"
  exit $?
  ;;
cmake)
  value=${3:?usage: check.sh <scotch tree> cmake <value>}
  command -v cmake >/dev/null 2>&1 || exit 77
  # The tree must configure with a value that it knows.
  if ! cmake -S "$tree" -B build-ref -DSCOTCH_DETERMINISTIC=FIXED_SEED \
         -DBUILD_PTSCOTCH=OFF -DBUILD_LIBESMUMPS=OFF -DENABLE_TESTS=OFF > configure-ref.log 2>&1; then
    echo "check.sh: cmake does not configure the tree with SCOTCH_DETERMINISTIC=FIXED_SEED:" >&2
    tail -n 25 configure-ref.log >&2
    exit 77
  fi
  if ! cmake -S "$tree" -B build -DSCOTCH_DETERMINISTIC="$value" \
         -DBUILD_PTSCOTCH=OFF -DBUILD_LIBESMUMPS=OFF -DENABLE_TESTS=OFF > configure.log 2>&1; then
    exit 0                                        # Refused
  fi
  # Accepted: with a warning about it, or as something else than NONE.
  if grep -A 6 'CMake Warning' configure.log | grep -q -e 'SCOTCH_DETERMINISTIC' -e "$value"; then
    exit 0
  fi
  line=$(grep 'Determinism:' configure.log | head -n 1)
  case $line in
    *[Nn]one*)
      echo "cmake -DSCOTCH_DETERMINISTIC=$value configures without an error or a warning and reports \"${line#-- }\""
      exit 1 ;;
    "")
      echo "check.sh: cmake -DSCOTCH_DETERMINISTIC=$value: no \"Determinism:\" line in the output" >&2
      exit 77 ;;
  esac
  exit 0
  ;;
*)
  echo "usage: check.sh <scotch tree> text | cmake <value>" >&2
  exit 77
  ;;
esac
