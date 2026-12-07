#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree>      (run in a scratch directory)
#
# The scheduled job "scotch_sonar" of .gitlab-ci.yml runs ci/analysis.sh
# with the token of the SonarQube server in the variable SONARQUBE_LOGIN,
# then keeps files as artifacts of the job, which every member of the
# project can download. This script runs ci/analysis.sh of the tree in a
# scratch project directory, with a made-up token and with programs that
# do nothing in place of gcovr, cppcheck and rats, then looks for the
# token in the files that the "artifacts: paths:" of the job name.
#
# exit 0: no archived file holds the token; 1: one does; 77: the job or
# the script cannot be read or run here.

tree=${1:?usage: check.sh <scotch tree>}
work=$(pwd)
yml=.gitlab-ci.yml
token=witness-sonar-token-4c1d9e

give_up () {
  echo "check.sh: $1" >&2
  [ -n "$2" ] && tail -n 10 "$2" >&2
  exit 77
}

[ -f "$tree/$yml" ] && [ -f "$tree/ci/analysis.sh" ] || give_up "no $yml or no ci/analysis.sh in $tree"

# The paths that the job archives, each with its line in the file.
awk '
  function indent (s) { match (s, /^[ \t]*/); return RLENGTH }
  /^[ \t]*(#|$)/ { next }
  /^scotch_sonar:/ { job = 1; found = 1; next }
  job && /^[^ \t]/ { job = 0 }
  ! job { next }
  art && indent ($0) <= artind { art = 0; paths = 0 }
  ! art && /^[ \t]+artifacts:[ \t]*$/ { art = 1; artind = indent ($0); next }
  ! art { next }
  paths && ! /^[ \t]*-[ \t]/ && indent ($0) <= pathind { paths = 0 }
  /^[ \t]+paths:[ \t]*$/ { paths = 1; pathind = indent ($0); next }
  paths && /^[ \t]*-[ \t]/ {
    item = $0
    sub (/^[ \t]*-[ \t]*/, "", item); sub (/[ \t]+$/, "", item); gsub (/["\047]/, "", item)
    print NR, item
  }
  END { if (! found) exit 3 }' "$tree/$yml" > paths.lst
[ $? -eq 0 ] || give_up "$yml has no scotch_sonar job"
grep -n 'ci/analysis\.sh' "$tree/$yml" > /dev/null || give_up "$yml does not run ci/analysis.sh"

# A project directory: the scripts of the tree, a few source files, and
# the compilation flags where analysis.sh reads them.
mkdir -p job/src/libscotch bin || give_up "cannot create $work/job"
cp -R "$tree/ci" job/ci && chmod -R u+w job || give_up "cannot copy $tree/ci"
cp "$tree/ci/Makefile.inc" job/src/Makefile.inc 2>/dev/null
echo 'int a;' > job/src/libscotch/a.c
echo 'extern int a;' > job/src/libscotch/a.h
for tool in gcovr cppcheck rats; do
  printf '#!/bin/sh\nexit 0\n' > bin/$tool
  chmod +x bin/$tool
done

(cd job && env PATH="$work/bin:$PATH" SONARQUBE_LOGIN="$token" CI_PIPELINE_SOURCE=schedule \
               CI_PROJECT_URL=https://gitlab.example/group/scotch CI_REPOSITORY_URL=https://gitlab.example/group/scotch.git \
               CI_PROJECT_NAMESPACE=group CI_COMMIT_REF_NAME=master sh ci/analysis.sh) > analysis.log 2>&1 ||
  give_up "ci/analysis.sh fails here:" analysis.log

status=0
while read line item; do
  # A path of the job is a file, a directory or a pattern.
  for file in $(cd job && grep -r -l -F -e "$token" -- $item 2>/dev/null); do
    where=$(grep -n -F -e "$token" "job/$file" | head -n 1 | sed "s/$token/<the token>/")
    echo "$yml:$line: the scotch_sonar job archives \"$item\": ${file#./} holds the value of SONARQUBE_LOGIN, written by ci/analysis.sh (line $where)"
    status=1
  done
done < paths.lst
[ $status -eq 0 ] && echo "$yml: none of the $(wc -l < paths.lst | tr -d ' ') paths that the scotch_sonar job archives holds the value of SONARQUBE_LOGIN after ci/analysis.sh"
exit $status
