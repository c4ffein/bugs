#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> makefile|cmake      (run in a scratch directory)
#
# Scotch is mostly used with 64-bit integers on 64-bit machines. This
# script looks for a job of the pipeline of .gitlab-ci.yml that builds it
# so, by running the scripts of ci/ as the jobs do, with nothing compiled:
#
#   makefile  the jobs of the 64-bit runners take their JOB_INT from the
#             matrix ".matrix_64". ci/env_makefile.sh is sourced with each
#             value: for one at least, the compilation flags that it
#             computes (JOBBUILDFLAGS) must have -DINTSIZE64.
#   cmake     ci/build_cmake.sh is run with the variables of each
#             "build_cmake*" job, with a cmake that only writes down its
#             arguments: one job at least must configure with INTSIZE=64.
#
# exit 0: there is such a job; 1: there is none; 77: no bash, or the
# pipeline cannot be read.

tree=${1:?usage: check.sh <scotch tree> makefile|cmake}
mode=${2:?usage: check.sh <scotch tree> makefile|cmake}
work=$(pwd)
yml=.gitlab-ci.yml

give_up () {
  echo "check.sh: $1" >&2
  [ -n "$2" ] && tail -n 10 "$2" >&2
  exit 77
}

command -v bash >/dev/null 2>&1 || give_up "no bash"
[ -f "$tree/$yml" ] || give_up "no $tree/$yml"

case $mode in
makefile)
  rel=ci/env_makefile.sh
  [ -f "$tree/$rel" ] || give_up "no $tree/$rel"
  # The values of JOB_INT in the matrix of the 64-bit runners.
  values=$(awk '
    /^[ \t]*(#|$)/ { next }
    /^\.matrix_64:/ { on = 1; next }
    on && /^[^ \t]/ { on = 0 }
    on && /JOB_INT:[ \t]*\[/ {
      list = $0
      sub (/^.*JOB_INT:[ \t]*\[/, "", list); sub (/\].*$/, "", list); gsub (/["\047 \t]/, "", list)
      n = split (list, val, ",")
      for (i = 1; i <= n; i ++) if (! (val[i] in seen)) { seen[val[i]] = 1; print val[i] }
    }' "$tree/$yml" | tr '\n' ' ')
  [ -n "$values" ] || give_up "$yml: no JOB_INT in .matrix_64"

  flags () {                                      # JOBBUILDFLAGS for a value of JOB_INT
    env JOB_INT="$1" JOB_THREAD=n JOB_DETERMINISTIC=n JOB_DEBUG=n JOB_RENAME=n \
        bash -c 'source "$1" > /dev/null 2>&1; printf "%s\n" "$JOBBUILDFLAGS"' bash "$tree/$rel"
  }
  ref=$(flags 32)
  [ -n "$ref" ] || give_up "$rel sets no JOBBUILDFLAGS for JOB_INT=32"
  told=
  for value in $values; do
    got=$(flags "$value")
    case " $got " in
      *" -DINTSIZE64 "*)
        echo "$yml: a job of the 64-bit runners has JOB_INT=$value, for which $rel gives \"$got\""
        exit 0 ;;
    esac
    same=
    [ "$got" = "$ref" ] && same=", the flags of JOB_INT=32"
    told="$told JOB_INT=$value gives \"$got\"$same;"
  done
  echo "$yml: no job of the 64-bit runners (.matrix_64) compiles with -DINTSIZE64: in $rel,${told%;}"
  exit 1
  ;;
cmake)
  rel=ci/build_cmake.sh
  [ -f "$tree/$rel" ] || give_up "no $tree/$rel"
  # "<job> <variable>=<value>" for each variable of each build_cmake* job.
  awk '
    function indent (s) { match (s, /^[ \t]*/); return RLENGTH }
    /^[ \t]*(#|$)/ { next }
    /^[^ \t]/ { job = ""; vars = 0 }
    /^build_cmake[A-Za-z0-9_]*:/ { job = $1; sub (/:.*$/, "", job); print job; next }
    job == "" { next }
    vars && indent ($0) <= varind { vars = 0 }
    /^[ \t]+variables:[ \t]*$/ { vars = 1; varind = indent ($0); next }
    vars {
      line = $0
      sub (/^[ \t]+/, "", line)
      key = line; sub (/:.*$/, "", key)
      val = line; sub (/^[^:]*:[ \t]*/, "", val); sub (/[ \t]+$/, "", val)
      if (val ~ /^".*"$/ || val ~ /^\047.*\047$/) val = substr (val, 2, length (val) - 2)
      print job, key "=" val
    }' "$tree/$yml" > jobs.lst
  jobs=$(awk 'NF == 1' jobs.lst | tr '\n' ' ')
  [ -n "$jobs" ] || give_up "$yml: no build_cmake job"

  mkdir bin tmp || give_up "cannot write in $work"
  printf '#!/bin/sh\nprintf "%%s\\n" "$*" >> "$CMAKE_LOG"\nexit 0\n' > bin/cmake
  printf '#!/bin/sh\nexit 0\n' > bin/make
  chmod +x bin/cmake bin/make

  ran=0
  line=
  for job in $jobs; do
    mkdir "$job" && cp -R "$tree/ci" "$job/ci" && chmod -R u+w "$job" || give_up "cannot copy $tree/ci"
    ln -s "$tree/src" "$job/src"                  # Read by the scripts, never written: cmake and make are not the real ones
    awk -v job="$job" '$1 == job && NF > 1 { sub (/^[^ ]+ /, ""); print }' jobs.lst > "$job.env"
    (cd "$job" &&
     while IFS= read -r var; do export "$var"; done < "../$job.env" &&
     PATH="$work/bin:$PATH" TMPDIR="$work/tmp" CMAKE_LOG="$work/$job.cmake" CI_PIPELINE_SOURCE=push bash ./ci/build_cmake.sh) < /dev/null > "$job.log" 2>&1
    [ -s "$job.cmake" ] || continue
    ran=$((ran + 1))
    line=$(head -n 1 "$job.cmake")
    if grep -q -E -e '-D ?INTSIZE(:[A-Z]+)?=64' "$job.cmake"; then
      echo "$yml: the job $job configures with \"cmake $line\""
      exit 0
    fi
  done
  [ $ran -gt 0 ] || give_up "$rel did not run cmake for any of the jobs $jobs:" "${jobs%% *}.log"
  echo "$yml: none of the CMake build jobs (${jobs% }) sets INTSIZE=64: $rel always configures with \"cmake $line\""
  exit 1
  ;;
*)
  give_up "unknown mode $mode"
  ;;
esac
