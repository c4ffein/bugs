#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> default-imbalance
#        check.sh <scotch tree> strategy-letter
# (run in a scratch directory)
#
# default-imbalance : the usage text of gpart (and gmap, the same source
#   file) gives the default value of its "-b" option, the load imbalance
#   tolerance. Giving "-b" with that value must then change nothing: the
#   strategy that gpart prints with "-vs" is the same with and without it.
# strategy-letter : gmap refuses a letter that is not one of its "-c"
#   option, and its message names the option that was given, "-c", not
#   "-C", which is another option (the execution context).
#
# exit 0: fine; 1: the usage text or the message is wrong; 77: the check
# cannot be made.

tree=${1:?usage: check.sh <scotch tree> default-imbalance|strategy-letter}
mode=${2:?usage: check.sh <scotch tree> default-imbalance|strategy-letter}
graf=$tree/src/check/data/bump.grf

[ -x "$tree/bin/gpart" ] && [ -x "$tree/bin/gmap" ] || { echo "check.sh: $tree/bin/gmap, gpart: not built"; exit 77; }
[ -f "$graf" ]                                      || { echo "check.sh: $graf: no such file"; exit 77; }

case $mode in
  default-imbalance)
    "$tree/bin/gpart" -h > usage.txt 2>&1
    line=$(grep -m 1 -E '^[[:space:]]+-b[^[:space:]]*[[:space:]]*:.*default' usage.txt)
    dflt=$(printf '%s\n' "$line" | sed -n 's/.*(default:[[:space:]]*\([0-9.eE+-]*\)).*/\1/p')
    if [ -z "$dflt" ]; then
      cat usage.txt
      echo "check.sh: \"gpart -h\" gives no default value for -b"
      exit 77
    fi
    "$tree/bin/gpart" 4 "$graf" /dev/null -vs > without.log 2>&1 &&
    "$tree/bin/gpart" 4 "$graf" /dev/null -vs "-b$dflt" > with.log 2>&1
    if [ $? -ne 0 ]; then
      tail -n 3 without.log with.log 2>/dev/null
      echo "check.sh: gpart fails"
      exit 77
    fi
    grep '^S[[:space:]]Strat=' without.log > without.txt
    grep '^S[[:space:]]Strat=' with.log    > with.txt
    if [ ! -s without.txt ] || [ ! -s with.txt ]; then
      echo "check.sh: \"gpart -vs\" prints no strategy"
      exit 77
    fi
    if cmp -s without.txt with.txt; then
      echo "gpart -h says \"default: $dflt\" for -b, and the strategy is the same with and without -b$dflt"
      exit 0
    fi
    used=$(grep -o 'bal=[0-9.eE+-]*' without.txt | sort -u | tr '\n' ' ')
    echo "gpart -h says \"default: $dflt\" for -b, but the strategy without -b is not that of -b$dflt: it has ${used% }"
    exit 1
    ;;
  strategy-letter)
    echo "cmplt 3" > cmplt3.tgt
    "$tree/bin/gmap" "$graf" cmplt3.tgt /dev/null -cZ > run.log 2>&1
    rc=$?
    mesg=$(grep -m 1 'ERROR' run.log | sed 's/^[^ ]*\/\(gmap: ERROR:\)/\1/')
    if [ $rc -eq 0 ] || [ -z "$mesg" ]; then
      tail -n 3 run.log
      echo "check.sh: \"gmap -cZ\" is not refused (status $rc)"
      exit 77
    fi
    case $mesg in
      *-C*)
        echo "\"gmap … -cZ\" says: $mesg"
        exit 1
        ;;
    esac
    echo "\"gmap … -cZ\" says: $mesg"
    exit 0
    ;;
  *)
    echo "check.sh: unknown mode \"$mode\""
    exit 77
    ;;
esac
