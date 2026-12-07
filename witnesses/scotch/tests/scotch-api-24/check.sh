#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> scotch|ptscotch <routine>    (run in a scratch directory)
#
# The user's manuals (doc/src/scotch/s_l.tex, doc/src/ptscotch/p_l.tex) give
# a Fortran synopsis, "scotchf<routine> (", for many routines of the
# library. While a manual gives one, a Fortran program that calls the
# routine must link: a one-line C program that refers to the name a Fortran
# compiler produces (lower case, one underscore appended) is linked with the
# library, as src/check/Makefile links a test. It is never run.
#
# exit 0: the name is defined, or the manual no longer documents the
# routine; 1: the manual documents it and the library does not define it;
# 77: the tree has no manual source, or cannot link a program at all.

tree=${1:?usage: check.sh <scotch tree> scotch|ptscotch <routine>}
name=scotchf${3:?usage: check.sh <scotch tree> scotch|ptscotch <routine>}
case $2 in
  scotch)   manual=$tree/doc/src/scotch/s_l.tex;   ccvar=CCS; libs="-lscotch -lscotcherr" ;;
  ptscotch) manual=$tree/doc/src/ptscotch/p_l.tex; ccvar=CCP; libs="-lptscotch -lscotch -lptscotcherr" ;;
  *) echo "check.sh: library is scotch or ptscotch" >&2; exit 2 ;;
esac

[ -f "$manual" ] || { echo "check.sh: no $manual" >&2; exit 77; }
line=$(grep -n "^$name (" "$manual" | head -n 1 | cut -d: -f1)
[ -n "$line" ] || { echo "$(basename "$manual") has no synopsis of $name any more"; exit 0; }

var () {
  sed -n "s/^$1[ 	]*=[ 	]*//p" "$tree/src/Makefile.inc" | head -n 1
}
cc=$(var $ccvar)
[ -n "$cc" ] || { echo "check.sh: no $ccvar in $tree/src/Makefile.inc" >&2; exit 77; }

link () {                                         # link <symbol>: a program that refers to it
  printf 'void %s (void);\nint main (void) { %s (); return (0); }\n' "$1" "$1" > "ref_$1.c"
  $cc $(var CFLAGS) -L"$tree/lib" -Wl,-rpath,"$tree/lib" "ref_$1.c" -o "ref_$1" $libs $(var LDFLAGS) > "ref_$1.log" 2>&1
}

# A Fortran routine that every release has: when it does not link either,
# the fault is with the tree or the compiler, not with the routine.
if ! link scotchfstratinit_; then
  echo "check.sh: cannot link a program that calls scotchfstratinit:" >&2
  cat ref_scotchfstratinit_.log >&2
  exit 77
fi

if ! link "${name}_"; then
  if grep -q "undefined reference to .${name}_'" "ref_${name}_.log"; then
    echo "$(basename "$manual"):$line documents $name, and lib$2 does not define it"
    exit 1
  fi
  echo "check.sh: the program does not link, for another reason:" >&2
  cat "ref_${name}_.log" >&2
  exit 77
fi
echo "$(basename "$manual"):$line documents $name, and lib$2 defines it"
exit 0
