#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> name-wle|liblzma-target|bzip2-target|cmake-e-cat
#
# Looks in the CMake files of the tree for one construct, and checks that
# every file that uses it requires at least the CMake version that
# introduced it. What a file requires is the highest of:
#   - cmake_minimum_required(VERSION x.y) in the top-level CMakeLists.txt;
#   - cmake_minimum_required(VERSION x.y), or
#       if(CMAKE_VERSION VERSION_LESS x.y)
#         message(FATAL_ERROR ...)
#     in the file itself or in the CMakeLists.txt of a directory above it.
#
# The versions, from the "New in version" notes of CMake's documentation:
#   get_filename_component, modes LAST_EXT and NAME_WLE     3.14
#   FindLibLZMA, imported target LibLZMA::LibLZMA           3.14
#   FindBZip2, imported target BZip2::BZip2                 3.12
#   cmake -E cat                                            3.18
#
# exit 0: fine; 1: a file uses the construct and requires an older CMake;
# 77: the tree has no CMake files.

tree=${1:?usage: check.sh <scotch tree> <construct>}
what=${2:?usage: check.sh <scotch tree> <construct>}

case $what in
  name-wle)       pattern='get_filename_component[ 	]*\(.*[ 	]NAME_WLE[ 	)]'; needs=3.14; name='get_filename_component(... NAME_WLE)' ;;
  liblzma-target) pattern='LibLZMA::LibLZMA';                                   needs=3.14; name='the imported target LibLZMA::LibLZMA' ;;
  bzip2-target)   pattern='BZip2::BZip2';                                       needs=3.12; name='the imported target BZip2::BZip2' ;;
  cmake-e-cat)    pattern='CMAKE_COMMAND\}["'\'']?[ 	]+-E[ 	]+cat([ 	]|$)';       needs=3.18; name='"cmake -E cat"' ;;
  *) echo "check.sh: unknown construct $what" >&2; exit 77 ;;
esac

[ -f "$tree/CMakeLists.txt" ] || { echo "check.sh: no $tree/CMakeLists.txt" >&2; exit 77; }
cd "$tree" || exit 77

# Prints the versions that the CMake file $1 asks for, one per line.
required () {
  awk '
    /^[ \t]*#/ { next }
    /cmake_minimum_required[ \t]*\([ \t]*VERSION[ \t]+[0-9]+\.[0-9]+/ {
      s = $0
      sub (/.*cmake_minimum_required[ \t]*\([ \t]*VERSION[ \t]+/, "", s)
      sub (/[^0-9.].*/, "", s)
      print s
    }
    guard && /message[ \t]*\([ \t]*FATAL_ERROR/ { print guard; guard = "" }
    /^[ \t]*(endif|else|elseif)[ \t]*\(/ { guard = "" }
    /^[ \t]*if[ \t]*\([ \t]*"?(\$\{)?CMAKE_VERSION\}?"?[ \t]+VERSION_LESS[ \t]+"?[0-9]+\.[0-9]+/ {
      s = $0
      sub (/.*VERSION_LESS[ \t]+"?/, "", s)
      sub (/[^0-9.].*/, "", s)
      guard = s
    }' "$1"
}

# Prints the highest of the versions read on standard input, 0.0 if none.
highest () {
  awk -F. '
    BEGIN { maj = 0; min = 0 }
    ($1 + 0 > maj) || ($1 + 0 == maj && $2 + 0 > min) { maj = $1 + 0; min = $2 + 0 }
    END { print maj "." min }'
}

# True when version $1 is lower than version $2.
lower () {
  [ "${1%%.*}" -lt "${2%%.*}" ] && return 0
  [ "${1%%.*}" -eq "${2%%.*}" ] && [ "$(echo "$1" | cut -d. -f2)" -lt "$(echo "$2" | cut -d. -f2)" ]
}

status=0
used=0
for file in $(find CMakeLists.txt cmake src -name CMakeLists.txt -o -name '*.cmake' -o -name '*.cmake.in' 2>/dev/null | sort); do
  lines=$(grep -v '^[ 	]*#' "$file" | grep -c -E -e "$pattern")
  [ "$lines" -gt 0 ] || continue
  used=1
  num=$(grep -n -E -e "$pattern" "$file" | head -n 1 | cut -d: -f1)
  # The file itself, then the CMakeLists.txt of each directory above it.
  asks=$( {
    required "$file"
    d=$(dirname "$file")
    while :; do
      [ -f "$d/CMakeLists.txt" ] && required "$d/CMakeLists.txt"
      [ "$d" = . ] && break
      d=$(dirname "$d")
    done
  } | highest)
  if lower "$asks" "$needs"; then
    echo "$file:$num: uses $name, which needs CMake $needs, while the build files require CMake $asks only"
    status=1
  fi
done

[ "$used" = 1 ] || echo "no CMake file uses $name"
exit $status
