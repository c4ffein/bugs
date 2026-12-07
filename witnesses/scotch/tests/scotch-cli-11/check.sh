#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> same <graph of base 0> <graph of base 1> <list>
#        check.sh <scotch tree> refuse <graph> <list>
#                                                  (run in a scratch directory)
#
# "amk_grf -l<list>" builds a decomposition-defined target architecture
# from the vertices of a source graph that a list file names: by their
# labels when the graph has vertex labels, by their numbers when it has
# none.
#
#   same   : the two graph files are the same labelled graph, written with
#            base 0 and with base 1, and the list holds labels of it. Both
#            architectures must be the same: as many domains, of the same
#            sizes and weights, at the same distances. Only the number
#            that names every domain is not compared: it is a vertex
#            number, which follows the base.
#   refuse : the list holds a number that is not a vertex of the graph,
#            which has no labels. amk_grf must refuse it: an error
#            message, a failure status.
#
# exit 0: as expected; 1: not; the status of amk_grf when a signal killed
# it; 77: amk_grf does not build the architecture of the graph of base 0.

tree=${1:?usage: check.sh <scotch tree> same|refuse files...}
mode=${2:?usage: check.sh <scotch tree> same|refuse files...}

[ -x "$tree/bin/amk_grf" ] || { echo "check.sh: no $tree/bin/amk_grf" >&2; exit 77; }

ulimit -c 0

# Runs amk_grf, shows what it says, and ends the script
# on what no run of it may do. Sets $status.

run () {                                          # run <log> <amk_grf arguments>
  log=$1; shift
  "$tree/bin/amk_grf" "$@" > "$log" 2>&1
  status=$?
  head -n 30 "$log"
  if grep -q 'runtime error:\|ERROR: AddressSanitizer' "$log"; then
    exit 1
  fi
  if [ $status -gt 128 ]; then
    echo "amk_grf $(basename "$1") -l$(basename "$list"): killed by signal $((status - 128))"
    exit $status
  fi
}

# The architecture file without the first number of its domain lines.

unnamed () {
  awk 'NR == 3 { domnnbr = $2 }
       (NR > 3) && (NR <= 3 + domnnbr) { $1 = "-" }
       { print }' "$1"
}

case $mode in
  same)
    graf0=${3:?no graph of base 0}; graf1=${4:?no graph of base 1}; list=${5:?no list}
    run base0.log "$graf0" base0.tgt "-l$list"
    if [ $status -ne 0 ] || [ "$(sed -n 1p base0.tgt)" != deco ]; then
      echo "check.sh: amk_grf builds no architecture from the graph of base 0 (status $status)" >&2
      exit 77
    fi
    run base1.log "$graf1" base1.tgt "-l$list"
    if [ $status -ne 0 ]; then
      echo "amk_grf $(basename "$graf1") -l$(basename "$list"): ends with status $status"
      exit 1
    fi
    unnamed base0.tgt > base0.txt
    unnamed base1.tgt > base1.txt
    if ! cmp -s base0.txt base1.txt; then
      diff base0.txt base1.txt | head -n 12
      echo "amk_grf -l$(basename "$list"): the architecture of $(basename "$graf1") is not the one of $(basename "$graf0"): its distances are $(tail -n +$(($(sed -n 3p base1.tgt | cut -f2) + 4)) base1.tgt | tr '\n\t' '  ' | cut -c1-60)"
      exit 1
    fi
    echo "amk_grf -l$(basename "$list"): same architecture from base 0 and from base 1, $(sed -n 3p base1.tgt | cut -f1) terminals"
    ;;
  refuse)
    graf=${3:?no graph}; list=${4:?no list}
    run refuse.log "$graf" refuse.tgt "-l$list"
    if [ $status -eq 0 ]; then
      echo "amk_grf $(basename "$graf") -l$(basename "$list"): the list ($(tr '\n' ' ' < "$list")) is accepted, status 0"
      exit 1
    fi
    if [ $status -ne 1 ] || ! grep -q 'amk_grf: ERROR: ' refuse.log; then
      echo "amk_grf $(basename "$graf") -l$(basename "$list"): ends with status $status, without an error message"
      exit 1
    fi
    ;;
  *)
    echo "check.sh: $mode: same or refuse" >&2
    exit 77
    ;;
esac
exit 0
