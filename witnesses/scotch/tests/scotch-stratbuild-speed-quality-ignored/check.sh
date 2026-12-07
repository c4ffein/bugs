#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# The manual lists SCOTCH_STRATSPEED ("privilege speed over quality") and
# SCOTCH_STRATQUALITY ("privilege quality over speed") among the flags of
# every strategy building routine, next to SCOTCH_STRATDEFAULT ("no flags are
# set"). A routine that builds, with one of them, the very strategy that it
# builds with no flag either does not take the flag into account, or has it
# as its default behavior. This script passes when the flag changes the
# strategy, or when the manual says that it is the default:
#   - in the section on default strategies, a paragraph or the item of a
#     flag has the word "default", the word of the preference ("speed" for
#     mapping, "quality" for ordering) and the kind of strategy ("map" or
#     "part", "order");
#   - or the section of the routine has the word of the preference.
#
# Usage: check.sh tree test_strat_build_flag map|order

tree=$1
prog=$2
kind=$3

case "$kind" in
  map)   routine=stratGraphMapBuild;   flag=SCOTCH_STRATSPEED;   word=speed;   what="map|part" ;;
  order) routine=stratGraphOrderBuild; flag=SCOTCH_STRATQUALITY; word=quality; what="order" ;;
  *)     echo "usage: check.sh tree test_strat_build_flag map|order"; exit 2 ;;
esac

# Whether the flag changes the strategy. A library to try (a fix) is loaded
# into the test program only.
output=$(LD_PRELOAD="${WITNESS_PRELOAD:-}" "$prog" "$kind" 2>&1)
status=$?
if [ $status -eq 0 ]; then
  exit 0
fi
case "$output" in
  *"the strategy that it builds with no flag"*) ;;
  *) echo "$output"; echo "check.sh: test program failed"; exit 1 ;;
esac

manual=$tree/doc/src/scotch/s_l.tex
if [ ! -r "$manual" ]; then
  echo "check.sh: cannot read $manual"
  exit 77
fi

# Whether the manual says that the preference is the default one.
# Line breaking hints and escapes are removed, so that names read as in C.
if sed -e 's/\\lbt//g' -e 's/\\_/_/g' "$manual" | awk -v routine="$routine" -v word="$word" -v what="$what" '
  function flush () {                             # End of a paragraph or of an item
    low = tolower (block)
    if ((insect == 1) && (index (low, "default") > 0) && (index (low, word) > 0) && (low ~ what))
      found = 1
    block = ""
  }
  /\\(sub)*section/ {                             # Start of a section
    flush ()
    insect = (index ($0, "Using default strategy strings") > 0) ? 1 : (index ($0, "SCOTCH_" routine "}") > 0) ? 2 : 0
    next
  }
  (insect == 2) && (index (tolower ($0), word) > 0) { found = 1 }
  /^[ \t]*$/ || /\\iteme/ || /\\paragraph/ || /\\(begin|end)\{itemize\}/ { flush () }
  { block = block " " $0 }
  END { flush (); exit ((found == 1) ? 0 : 1) }'
then
  exit 0
fi

echo "check.sh: SCOTCH_$routine() builds with $flag the strategy that it builds with no flag, and the manual does not say that this preference is its default"
exit 1
