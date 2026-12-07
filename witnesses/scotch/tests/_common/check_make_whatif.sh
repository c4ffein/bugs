#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check_make_whatif.sh <built scotch tree> <directory> rebuilt|kept <target> <source> <file> [<variable>=<value>...]
#
# Asks make, in one source directory of a tree that is built, whether
# <target> would be made again if <file> had just changed ("make -q -W
# <file> <target>": nothing is run, nothing is written). <source> is the
# C file that the target is compiled from; the variables are given to
# make as the Makefile of the directory gives them to itself.
#
#   rebuilt  <source> includes <file>: the target must be made again.
#   kept     <source> does not include <file>, which is another source
#            file: the target must not be made again.
#
# exit 0: make does what is expected; 1: it does not, because the
# dependency rule of the target is wrong; 77: the target is not up to
# date in this tree, or the premise about <file> does not hold.

usage="usage: check_make_whatif.sh <scotch tree> <directory> rebuilt|kept <target> <source> <file> [<variable>=<value>...]"
tree=${1:?$usage}
rel=${2:?$usage}
mode=${3:?$usage}
targ=${4:?$usage}
srce=${5:?$usage}
file=${6:?$usage}
shift 6
dir=$tree/$rel

command -v make >/dev/null 2>&1 || exit 77
for f in Makefile "$srce" "$file" "$targ"; do
  [ -f "$dir/$f" ] || { echo "check_make_whatif.sh: no $dir/$f (the tree must be built)" >&2; exit 77; }
done

# The premise: the source of the target includes the file, or does not.
if grep -q "^[ 	]*#[ 	]*include[ 	]*\"$file\"" "$dir/$srce"; then incl=1; else incl=0; fi
case $mode in
  rebuilt) [ $incl -eq 1 ] || { echo "check_make_whatif.sh: $rel/$srce does not include $file" >&2; exit 77; } ;;
  kept)    [ $incl -eq 0 ] || { echo "check_make_whatif.sh: $rel/$srce includes $file" >&2; exit 77; } ;;
  *)       echo "check_make_whatif.sh: unknown mode $mode" >&2; exit 77 ;;
esac

make -C "$dir" -q "$@" "$targ" > make.log 2>&1 ||
  { echo "check_make_whatif.sh: $rel/$targ is not up to date in this tree" >&2; tail -n 5 make.log >&2; exit 77; }

make -C "$dir" -q -W "$file" "$@" "$targ" > whatif.log 2>&1
case $? in
  0) again=0 ;;
  1) again=1 ;;
  *) echo "check_make_whatif.sh: make -q -W $file $targ fails:" >&2; tail -n 5 whatif.log >&2; exit 77 ;;
esac

# The rules of the Makefile that have the source as their first
# prerequisite, and the rule of the target if it is written with its
# name: "<line>:<target> : <first prerequisite>".
stem=${targ%.o}
rules=$(grep -n -E "^(${stem}(\\\$\\((OBJ|EXE)\\))?[ 	]*:|[A-Za-z0-9_\$()]+[ 	]*:[ 	]*$srce([ 	]|\$))" "$dir/Makefile" |
          sed -e 's/[ 	]*\\$//' -e 's/[ 	][ 	]*/ /g' | tr '\n' ';' | sed 's/;$//')

case $mode in
rebuilt)
  if [ $again -eq 0 ]; then
    echo "$rel/Makefile: $targ is not made again when $file, which $srce includes, changes (rule at line ${rules:-none})"
    exit 1
  fi
  echo "$rel/Makefile: $targ is made again when $file changes"
  ;;
kept)
  if [ $again -eq 1 ]; then
    echo "$rel/Makefile: $targ is made again when $file, which $srce does not include, changes (rule at line ${rules:-none})"
    exit 1
  fi
  echo "$rel/Makefile: $targ is not made again when $file changes"
  ;;
esac
exit 0
