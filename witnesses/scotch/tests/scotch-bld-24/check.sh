#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> text <macro>...     (run in a scratch directory)
#        check.sh <scotch tree> cmake
#
# COMMON_RANDOM_FIXED_SEED, SCOTCH_DETERMINISTIC and, on FreeBSD,
# cpu_set_t=cpuset_t and __BSD_VISIBLE configure the build of Scotch
# itself. A program that links with the installed library through
# find_package(SCOTCH) must not be compiled with them.
#
#   text   reads src/libscotch/CMakeLists.txt: no
#          target_compile_definitions(scotch PUBLIC|INTERFACE ...) gives
#          one of the macros named, unless inside $<BUILD_INTERFACE:...>.
#          (The target scotch is exported by install(TARGETS ... EXPORT
#          scotchTargets) further down in the same file.)
#   cmake  configures the tree, for SCOTCH_DETERMINISTIC=FIXED_SEED then
#          FULL, and looks at INTERFACE_COMPILE_DEFINITIONS in the
#          scotchTargets.cmake that CMake writes for the installation.
#
# exit 0: fine; 1: an internal macro is exported; 77: cannot be decided here.

tree=${1:?usage: check.sh <scotch tree> text <macro>... | cmake}
mode=${2:?usage: check.sh <scotch tree> text <macro>... | cmake}
rel=src/libscotch/CMakeLists.txt

[ -f "$tree/$rel" ] || { echo "check.sh: no $tree/$rel" >&2; exit 77; }

case $mode in
text)
  shift 2
  [ $# -gt 0 ] || { echo "usage: check.sh <scotch tree> text <macro>..." >&2; exit 77; }
  awk -v macros="$*" -v rel="$rel" '
    function block (text, first,   n, i, j, t, tok, scope, name) {
      n = split (text, tok, /[ \t\n()]+/)                 # "", target_compile_definitions, target, ...
      if (tok[3] != "scotch") return
      scope = ""
      for (i = 4; i <= n; i ++) {
        t = tok[i]
        if (t == "") continue
        if (t == "PUBLIC" || t == "PRIVATE" || t == "INTERFACE") { scope = t; continue }
        if (scope == "PRIVATE") continue
        gsub (/"/, "", t)
        if (t ~ /^\$<BUILD_INTERFACE:[^<>]*>$/) continue
        name = t; sub (/^-D/, "", name); sub (/=.*$/, "", name)
        for (j = 1; j <= nm; j ++)
          if (name == m[j] || index (t, ":" m[j] ">") || index (t, ":" m[j] "=")) {
            print rel ":" first ": target_compile_definitions(scotch " scope " " t "): " m[j] " is exported to the users of the installed library"
            status = 1
          }
      }
    }
    BEGIN { nm = split (macros, m, " ") }
    /^[ \t]*#/ { next }
    ! on && /^[ \t]*target_compile_definitions[ \t]*\(/ { on = 1; acc = ""; first = NR }
    on {
      acc = acc "\n" $0
      if ($0 ~ /\)[ \t]*$/) { on = 0; block (acc, first) }
    }
    END { exit status }' "$tree/$rel"
  exit $?
  ;;
cmake)
  command -v cmake >/dev/null 2>&1 || exit 77
  status=0
  for level in FIXED_SEED FULL; do
    if ! cmake -S "$tree" -B "build-$level" -DSCOTCH_DETERMINISTIC=$level \
           -DBUILD_PTSCOTCH=OFF -DBUILD_LIBESMUMPS=OFF -DENABLE_TESTS=OFF > "configure-$level.log" 2>&1; then
      echo "check.sh: cmake does not configure the tree (SCOTCH_DETERMINISTIC=$level):" >&2
      tail -n 20 "configure-$level.log" >&2
      exit 77
    fi
    file=$(find "build-$level" -name scotchTargets.cmake | head -n 1)
    [ -n "$file" ] || { echo "check.sh: no scotchTargets.cmake under build-$level after configuring" >&2; exit 77; }
    defs=$(grep 'INTERFACE_COMPILE_DEFINITIONS' "$file" | grep -E 'COMMON_RANDOM_FIXED_SEED|SCOTCH_DETERMINISTIC|cpu_set_t|__BSD_VISIBLE')
    if [ -n "$defs" ]; then
      echo "scotchTargets.cmake, SCOTCH_DETERMINISTIC=$level: SCOTCH::scotch has" $defs
      status=1
    fi
  done
  exit $status
  ;;
*)
  echo "usage: check.sh <scotch tree> text <macro>... | cmake" >&2
  exit 77
  ;;
esac
