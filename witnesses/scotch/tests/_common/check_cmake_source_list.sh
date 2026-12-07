#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check_cmake_source_list.sh <scotch tree> <library> missing|foreign
#        (run in a scratch directory)
#
# A library of Scotch is described twice: by the object list of its
# Makefile and by the source list of its CMakeLists.txt. This script reads
# both for one library (libscotch, libptscotch, libesmumps) and checks one
# direction:
#
#   missing  every C file that the Makefile builds into the library is in
#            the CMake list. Otherwise the routines of that file are not
#            in a library built with CMake.
#   foreign  a C file that only CMake compiles into the library defines no
#            global symbol outside of the name space of the library
#            (SCOTCH_, _SCOTCH, scotchf, _ESMUMPS, esmumps...). The file
#            is compiled here with the definitions that src/CMakeLists.txt
#            always gives (-Drestrict=__restrict -DSCOTCH_RENAME) and its
#            symbols are read with nm.
#
# exit 0: fine; 1: a file is missing, or exports a foreign symbol; 77: a
# list cannot be read, or a file cannot be compiled here.

tree=${1:?usage: check_cmake_source_list.sh <scotch tree> <library> missing|foreign}
libr=${2:?usage: check_cmake_source_list.sh <scotch tree> <library> missing|foreign}
mode=${3:?usage: check_cmake_source_list.sh <scotch tree> <library> missing|foreign}

case $libr in
  libscotch)   sdir=src/libscotch; mvar=LIBSCOTCHDEPS;   cvar=SCOTCH_C_SOURCES ;;
  libptscotch) sdir=src/libscotch; mvar=LIBPTSCOTCHDEPS; cvar=PTSCOTCH_C_SOURCES ;;
  libesmumps)  sdir=src/esmumps;   mvar=LIBESMUMPSDEPS;  cvar=esmumps_src ;;
  *) echo "check_cmake_source_list.sh: unknown library $libr" >&2; exit 77 ;;
esac
mkf=$sdir/Makefile
cml=$sdir/CMakeLists.txt
for f in $mkf $cml; do
  [ -f "$tree/$f" ] || { echo "check_cmake_source_list.sh: no $tree/$f" >&2; exit 77; }
done

# The objects of the Makefile variable, as C file names: "name$(OBJ)" from
# the line "VAR = ..." to the first line that does not end with a backslash.
awk -v var="$mvar" '
  ! on && $0 ~ ("^" var "[ \t]*=") { on = 1 }
  on {
    line = $0
    while (match (line, /[A-Za-z0-9_]+\$\(OBJ\)/)) {
      name = substr (line, RSTART, RLENGTH - 6)
      print name ".c"
      line = substr (line, RSTART + RLENGTH)
    }
    if ($0 !~ /\\[ \t]*$/) exit
  }' "$tree/$mkf" | sort -u > make.lst

# The C files of the CMake list, with the line of each: the arguments of
# "set(VAR ...)" that end with ".c", without their directory.
awk -v var="$cvar" '
  { sub (/[ \t]*#.*$/, "") }
  ! on && $0 ~ ("^[ \t]*set[ \t]*\\([ \t]*" var "([ \t]|$)") { on = 1; sub (/^[ \t]*set[ \t]*\([ \t]*[A-Za-z0-9_]+/, "") }
  on {
    n = split ($0, tok, /[ \t()"]+/)
    for (i = 1; i <= n; i ++)
      if (tok[i] ~ /\.c$/) { name = tok[i]; sub (/^.*\//, "", name); print name, NR }
    if ($0 ~ /\)/) exit
  }' "$tree/$cml" | sort -u -k1,1 > cmake.lst

if [ ! -s make.lst ] || [ ! -s cmake.lst ]; then
  echo "check_cmake_source_list.sh: cannot read $mvar in $mkf or $cvar in $cml" >&2
  exit 77
fi
cut -d' ' -f1 cmake.lst > cmake.names

status=0
case $mode in
missing)
  files=$(comm -23 make.lst cmake.names | tr '\n' ' ')
  if [ -n "$files" ]; then
    echo "$cml: $cvar lacks ${files% }, which $mkf builds into $libr ($mvar)"
    status=1
  else
    echo "$cml: $cvar has the $(wc -l < make.lst | tr -d ' ') C files of $mvar"
  fi
  ;;
foreign)
  only=$(comm -13 make.lst cmake.names | tr '\n' ' ')
  for file in $only; do
    line=$(awk -v f="$file" '$1 == f { print $2 }' cmake.lst)
    [ -f "$tree/$sdir/$file" ] || continue        # A generated file
    if ! ${CC:-cc} -Drestrict=__restrict -DSCOTCH_RENAME -I"$tree/$sdir" -I"$tree/src/libscotch" -I"$tree/include" \
           -c "$tree/$sdir/$file" -o "${file%.c}.o" > "${file%.c}.log" 2>&1; then
      echo "check_cmake_source_list.sh: $sdir/$file, which only CMake compiles into $libr, does not compile here:" >&2
      tail -n 10 "${file%.c}.log" >&2
      exit 77
    fi
    syms=$(nm -g --defined-only "${file%.c}.o" | awk '{ print $NF }' |
             grep -v -E '^(_?SCOTCH|scotchf|SCOTCHF|_?ESMUMPS|esmumps)' | sort | tr '\n' ' ')
    if [ -n "$syms" ]; then
      echo "$cml:$line: $file, which $mkf does not build into $libr, is compiled into the CMake $libr and defines outside of its name space: $syms"
      status=1
    fi
  done
  [ $status -eq 0 ] && echo "$cml: no C file of $cvar that $mkf does not build defines a foreign symbol (files only in $cvar: ${only:-none})"
  ;;
*)
  echo "check_cmake_source_list.sh: unknown mode $mode" >&2
  exit 77
  ;;
esac
exit $status
