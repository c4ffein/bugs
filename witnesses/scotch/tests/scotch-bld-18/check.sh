#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> <target>      (run in a scratch directory)
#
# <target> is a test target that src/check/Makefile defines, such as
# check_prog_mcv. Every command that "make <target>" runs must be among the
# commands that "make check" runs: a test target that "make check" does not
# reach, by its list of targets or as the prerequisite of one of them, is a
# test that nobody runs.
#
# Both lists of commands are those of "make -n", asked in a directory of
# symbolic links to the tree: nothing is built, nothing is run, nothing is
# written in the tree.
#
# exit 0: "make check" runs the commands of the target; 1: it does not;
# 77: the Makefile has no such target, or "make -n" fails.

tree=${1:?usage: check.sh <scotch tree> <target>}
target=${2:?usage: check.sh <scotch tree> <target>}
rel=src/check/Makefile

[ -f "$tree/$rel" ]             || { echo "check.sh: no $tree/$rel"; exit 77; }
[ -f "$tree/src/Makefile.inc" ] || { echo "check.sh: no $tree/src/Makefile.inc"; exit 77; }
command -v make >/dev/null 2>&1 || { echo "check.sh: no make"; exit 77; }

mkdir -p farm/src/check || exit 77
for d in bin lib include tgt; do
  ln -s "$tree/$d" "farm/$d"
done
ln -s "$tree/src/Makefile.inc" "$tree/src/libscotch" farm/src/
for f in "$tree"/src/check/*; do
  ln -s "$f" farm/src/check/
done

if ! (cd farm/src/check && make -n "$target") > target.txt 2> target.err; then
  tail -n 3 target.err
  echo "check.sh: $rel: \"make -n $target\" fails"
  exit 77
fi
if ! (cd farm/src/check && make -n check) > check.txt 2> check.err; then
  tail -n 3 check.err
  echo "check.sh: $rel: \"make -n check\" fails"
  exit 77
fi

# The commands of the target, without what make says of itself.
grep -v -e '^make\(\[[0-9]*\]\)\{0,1\}: ' target.txt | sed '/^[[:space:]]*$/d' > wanted.txt
if [ ! -s wanted.txt ]; then
  echo "check.sh: $rel: \"make -n $target\" runs nothing"
  exit 77
fi

grep -v -F -x -f check.txt wanted.txt > missing.txt
if [ -s missing.txt ]; then
  num=$(grep -n -e "^$target[[:space:]]*:" "$tree/$rel" | head -n 1 | cut -d: -f1)
  echo "$(wc -l < missing.txt | tr -d ' ') of the $(wc -l < wanted.txt | tr -d ' ') commands of $target are not run by \"make check\", the first one:"
  head -n 1 missing.txt | cut -c1-160
  echo "$rel:$num: \"make check\" does not run $target"
  exit 1
fi
echo "$rel: \"make check\" runs the $(wc -l < wanted.txt | tr -d ' ') commands of $target"
exit 0
