#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree>
#
# kgraphCost () (src/libscotch/kgraph_cost.c) has a block that, in a band
# graph, sets the load target of the parts whose anchor is isolated to the
# load of the anchor. The block is guarded by the search for such an anchor:
#
#   for (domnnum = 0; domnnum < domnnbr; domnnum ++)
#     if (<degree of anchor domnnum> != 0)
#       continue;
#   if (domnnum != domnnbr) {
#     <the block>
#
# This search never leaves its loop before the end: domnnum is always equal
# to domnnbr after it and the block is never executed. This script looks at
# the source, without its comments nor its white space, and tells whether
# the block can be reached.
#
# exit 0: the block is no longer there (kgraphCost () does not handle
#         anchors apart), or the search can leave its loop when it finds
#         an isolated anchor;
#      1: the block is there and its search cannot leave the loop;
#      77: the code is written in another way, which this script does not
#         understand.

tree=${1:?usage: check.sh <scotch tree>}
file="$tree/src/libscotch/kgraph_cost.c"

[ -f "$file" ] || { echo "check.sh: no $file" >&2; exit 77; }

code=$(awk '
  {
    line = $0
    text = ""
    while (length (line) > 0) {
      if (comm) {                                 # Within a comment: look for its end
        i = index (line, "*/")
        if (i == 0)
          line = ""
        else {
          line = substr (line, i + 2)
          comm = 0
        }
      }
      else {
        i = index (line, "/*")
        if (i == 0) {
          text = text line
          line = ""
        }
        else {
          text = text substr (line, 1, i - 1)
          line = substr (line, i + 2)
          comm = 1
        }
      }
    }
    printf "%s", text
  }' "$file" | tr -d ' \t\r\n')

loop='for\(domnnum=0;domnnum<domnnbr;domnnum\+\+\)'
test='if\(domnnum!=domnnbr\)'

if ! printf '%s\n' "$code" | grep -q 'KGRAPHHASANCHORS'; then
  echo "check.sh: kgraphCost () does not handle anchors apart: the block is no longer there"
  exit 0
fi
if printf '%s\n' "$code" | grep -Eq "${loop}if\\([^;{}]*\\)continue;${test}"; then
  echo "check.sh: kgraph_cost.c: the search for an isolated anchor never leaves its loop (\"if (...) continue;\" is its whole body): the block after \"if (domnnum != domnnbr)\" cannot be reached" >&2
  exit 1
fi
if printf '%s\n' "$code" | grep -Eq "${loop}\\{?if\\([^;{}]*\\)break;\\}?${test}"; then
  echo "check.sh: the search for an isolated anchor leaves its loop when it finds one: the block can be reached"
  exit 0
fi

echo "check.sh: kgraph_cost.c: cannot find the search for an isolated anchor" >&2
exit 77
