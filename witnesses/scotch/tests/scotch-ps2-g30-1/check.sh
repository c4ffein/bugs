#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <built scotch tree> <directory> <library> <source file>
#
# In a tree built with shared libraries (LIB = .so, AR = a compiler,
# ARFLAGS = -shared -o), asks make what it would run to make the library
# again after one of its source files has changed ("make -n -W <source
# file>": nothing is run, nothing is written). The command that links the
# library replaces the file: it must be given every object of the
# library, as make itself lists them (make -p), not only the object that
# was compiled again.
#
# exit 0: the link command names all the objects; 1: it leaves some out;
# 77: the tree builds archives, which "ar" updates in place, or the
# library is not up to date in it.

usage="usage: check.sh <scotch tree> <directory> <library> <source file>"
tree=${1:?$usage}
rel=${2:?$usage}
name=${3:?$usage}
srce=${4:?$usage}
dir=$tree/$rel

give_up () {
  echo "check.sh: $1" >&2
  [ -n "$2" ] && tail -n 5 "$2" >&2
  exit 77
}

command -v make >/dev/null 2>&1 || give_up "no make"
[ -f "$tree/src/Makefile.inc" ] || give_up "no $tree/src/Makefile.inc (the tree must be built)"
suff=$(sed -n 's/^LIB[ 	]*=[ 	]*//p' "$tree/src/Makefile.inc" | tail -n 1 | tr -d ' 	')
[ "$suff" != .a ] || give_up "the tree builds archives (LIB = .a): ar adds the new objects to the old ones"
targ=$name$suff
[ -f "$dir/$targ" ] && [ -f "$dir/$srce" ] || give_up "no $rel/$targ or no $rel/$srce (the tree must be built)"

make -C "$dir" -q "$targ" > make.log 2>&1 || give_up "$rel/$targ is not up to date in this tree" make.log

# The objects of the library, from the rules as make reads them.
make -C "$dir" -q -p "$targ" 2>/dev/null |
  awk -v targ="$targ" '$1 == targ ":" { for (i = 2; i <= NF; i ++) if ($i ~ /\.o$/) print $i; exit }' | sort -u > objects.lst
[ -s objects.lst ] || give_up "make -p shows no object for $targ"

# What make would run, and in it the command that writes the library.
make -C "$dir" -n -W "$srce" "$targ" > whatif.log 2>&1 || give_up "make -n -W $srce $targ fails:" whatif.log
link=$(awk -v targ="$targ" '
  $1 == "echo" || $1 ~ /^make/ { next }
  { hast = 0; haso = 0
    for (i = 1; i <= NF; i ++) { if ($i == targ) hast = 1; if ($i ~ /\.o$/) haso = 1 }
    if (hast && haso) { print; exit } }' whatif.log)
[ -n "$link" ] || give_up "make -n -W $srce $targ shows no command that links $targ:" whatif.log

printf '%s\n' "$link" | tr ' ' '\n' | grep '\.o$' | sort -u > linked.lst
total=$(wc -l < objects.lst | tr -d ' ')
left=$(comm -23 objects.lst linked.lst | wc -l | tr -d ' ')
line=$(grep -n "^$name\\\$(LIB)[ 	]*:" "$dir/Makefile" | head -n 1 | cut -d: -f1)
if [ "$left" -ne 0 ]; then
  case ${#link} in ? | ?? | 1??) ;; *) link="$(printf '%s' "$link" | cut -c1-150)..." ;; esac
  echo "$rel/Makefile${line:+:$line}: after $srce changes, $targ is made again by \"$link\": $left of its $total objects are left out of the new library"
  exit 1
fi
echo "$rel/Makefile${line:+:$line}: after $srce changes, $targ is linked again from its $total objects"
exit 0
