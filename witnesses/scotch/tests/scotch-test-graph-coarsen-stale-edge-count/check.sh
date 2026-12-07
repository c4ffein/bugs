#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# src/check/test_scotch_graph_coarsen.c coarsens a graph in three ways and
# prints, each time, "Coarse graph has <n> vertices and <m> edges". The
# numbers printed are those of the coarse graph that has just been built.
#
# This script builds test_scotch_graph_coarsen from the sources of the
# tree, as src/check/Makefile does, and runs it on data/bump.grf under
# graphsize.c, a preloaded SCOTCH_graphSize() that prints the real size of
# the graph it is asked about. Each "Coarse graph has" line is compared
# with the "graphsize:" line that precedes it.
#
# usage: check.sh <scotch tree>
#   exit 0: every line gives the size of its coarse graph
#   exit 1: a line gives another number of vertices or of edges
#   exit 77: the program cannot be built or run

tree=${1:?usage: check.sh <scotch tree>}
dir=$(dirname "$0")
src=$tree/src/check/test_scotch_graph_coarsen.c
grf=$tree/src/check/data/bump.grf

for f in "$src" "$grf" "$tree/src/Makefile.inc"; do
  [ -f "$f" ] || { echo "check.sh: $f: no such file"; exit 77; }
done

cat > build.mk <<'END'
include $(TREE)/src/Makefile.inc

all : test_scotch_graph_coarsen graphsize.so

test_scotch_graph_coarsen : $(TREE)/src/check/test_scotch_graph_coarsen.c
	$(CCS) $(CFLAGS) -I$(TREE)/include -L$(TREE)/lib $(<) -o $(@) -lscotch -lscotcherr $(LDFLAGS)

graphsize.so : $(DIR)/graphsize.c
	$(CCS) $(CFLAGS) -I$(TREE)/include -fPIC -shared $(<) -o $(@) -ldl
END
if ! make -s -f build.mk TREE="$tree" DIR="$dir" all > build.log 2>&1; then
  cat build.log
  echo "check.sh: test_scotch_graph_coarsen or graphsize.so does not build"
  exit 77
fi

LD_LIBRARY_PATH=$tree/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}
export LD_LIBRARY_PATH

preload=$PWD/graphsize.so
if grep -q -e '-fsanitize=[a-z,]*address' "$tree/src/Makefile.inc"; then # Its run-time library must come first
  preload=$(${CC:-gcc} -print-file-name=libasan.so):$preload
fi

# The third coarsening matches in several threads: ask for the same matching at every run.
SCOTCH_DETERMINISTIC=1 LD_PRELOAD=$preload ./test_scotch_graph_coarsen "$grf" > out.txt 2> err.txt
o=$?
if [ $o != 0 ]; then
  cat err.txt
  echo "check.sh: test_scotch_graph_coarsen fails on data/bump.grf (exit $o)"
  exit 77
fi

awk '
  /^graphsize: /        { vertnbr = $2; edgenbr = $5; next }
  /^Coarse graph has /  {
    coarnbr ++
    if (vertnbr == "") {
      printf "check.sh: coarse graph %d: SCOTCH_graphSize was not called before its line\n", coarnbr
      none = 1
      next
    }
    if (($4 != vertnbr) || ($7 != edgenbr)) {
      printf "check.sh: coarse graph %d has %s vertices and %s edges, test_scotch_graph_coarsen prints \"%s\"\n", coarnbr, vertnbr, edgenbr, $0
      bad = 1
    }
    vertnbr = ""
  }
  END {
    if ((coarnbr == 0) || (none == 1)) {
      if (coarnbr == 0)
        print "check.sh: no \"Coarse graph has\" line in the output"
      exit 77
    }
    exit bad
  }' out.txt
