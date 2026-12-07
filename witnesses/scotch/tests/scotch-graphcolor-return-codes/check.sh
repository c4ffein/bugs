#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# The header comment of SCOTCH_graphColor() in library_graph_color.c lists
# the values that the routine returns ("It returns: - 0 : ..."). This
# script reads that list from the tree, makes the routine succeed and makes
# it fail (once on the allocation of its context, once on the allocation of
# its work arrays, refused by a preloaded malloc()), and checks that the
# values documented are the values returned: every value returned is
# listed, and every value listed is returned. "!0" in the list stands for
# any non-zero value.
#
# usage: check.sh <scotch tree> <test program>
#   exit 0: the comment and the routine agree, 1: they do not,
#   77: the comment was not found, or the routine could not be made to fail

tree=${1:?usage: check.sh <scotch tree> <test program>}
test=${2:?usage: check.sh <scotch tree> <test program>}
dir=$(dirname "$0")
src=$tree/src/libscotch/library_graph_color.c

[ -f "$src" ] || { echo "check.sh: $src: no such file"; exit 77; }

# The values of the list of the comment that precedes the definition of the
# routine, one a line.
doc=$(awk '
  /^\/\*/                   { text = "" }
                            { text = text $0 "\n" }
  /^SCOTCH_graphColor[ \t]*\(/ { printf "%s", text; exit }' "$src" |
  sed -n 's/^\*\*[ \t]*-[ \t]*\([^ \t:]*\)[ \t]*:.*$/\1/p')
[ -n "$doc" ] || { echo "check.sh: no list of return values above SCOTCH_graphColor in $src"; exit 77; }

# The values returned.
${CC:-gcc} -O0 -g -fPIC -shared -o failmalloc.so "$dir/failmalloc.c" -ldl || exit 77

returned () {                                     # returned <function whose allocation fails, or nothing>
  if [ -n "$1" ]; then
    LD_PRELOAD=$PWD/failmalloc.so FAIL_IN=$1 "$test" fail 2> err.txt
  else
    "$test" 2> err.txt
  fi | sed -n 's/^SCOTCH_graphColor returned //p'
}

okval=$(returned "")
[ "$okval" = 0 ] || { cat err.txt; echo "check.sh: SCOTCH_graphColor did not succeed on a valid graph"; exit 1; }
ctxval=$(returned _SCOTCHcontextThreadInit2)
grep -q "failmalloc: failing" err.txt && [ -n "$ctxval" ] && [ "$ctxval" != 0 ] ||
  { cat err.txt; echo "check.sh: could not make the context allocation of SCOTCH_graphColor fail"; exit 77; }
memval=$(returned _SCOTCHmemAllocGroup)
grep -q "failmalloc: failing" err.txt && [ -n "$memval" ] && [ "$memval" != 0 ] ||
  { cat err.txt; echo "check.sh: could not make the work array allocation of SCOTCH_graphColor fail"; exit 77; }

echo "comment of SCOTCH_graphColor lists the return values:" $doc
echo "SCOTCH_graphColor returned: $okval on success, $ctxval without context, $memval without memory"

bad=0
for val in $okval $ctxval $memval; do             # Every value returned is listed
  found=0
  for d in $doc; do
    [ "$d" = "$val" ] && found=1
    [ "$d" = "!0" ] && [ "$val" != 0 ] && found=1
  done
  if [ $found = 0 ]; then
    echo "check.sh: SCOTCH_graphColor returned $val, which its comment does not list"
    bad=1
  fi
done
for d in $doc; do                                 # Every value listed is returned
  found=0
  for val in $okval $ctxval $memval; do
    [ "$d" = "$val" ] && found=1
    [ "$d" = "!0" ] && [ "$val" != 0 ] && found=1
  done
  if [ $found = 0 ]; then
    echo "check.sh: the comment of SCOTCH_graphColor lists the return value $d, which the routine returns neither on success ($okval) nor on error ($ctxval, $memval)"
    bad=1
  fi
done
exit $bad
