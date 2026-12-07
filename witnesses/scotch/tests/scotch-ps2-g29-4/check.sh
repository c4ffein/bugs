#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <built scotch tree> <name suffix>     (run in a scratch directory)
#
# A build with a name suffix (SCOTCH_NAME_SUFFIX) makes the Fortran test
# program src/check/test_scotch_mesh_build_f from its template with
# "dummysizes -s<suffix>", and links it with a library whose Fortran
# routines all carry the suffix. This script does the two halves without
# building a whole suffixed library:
#
#   - it generates scotchf.h and the program with the dummysizes of the
#     tree, compiles the program with the Fortran compiler and reads the
#     Scotch routines that the object calls (nm -u);
#   - it compiles the files of the Fortran interface of libscotch that
#     hold these routines with the definitions of a suffixed build
#     (-DSCOTCH_RENAME_ALL -DSCOTCH_NAME_SUFFIX=<suffix>) and reads the
#     names that they define.
#
# Every routine that the program calls must be defined: otherwise the
# program does not link. The same is first done without a suffix, which
# must work.
#
# exit 0: the program calls the suffixed routines; 1: it calls names that
# a suffixed library does not have; 77: no Fortran compiler, the tree is
# not built, or the check without a suffix does not hold.

tree=${1:?usage: check.sh <scotch tree> <name suffix>}
suff=${2:?usage: check.sh <scotch tree> <name suffix>}
rel=src/check/test_scotch_mesh_build_f.f90.in
lib=$tree/src/libscotch
dummy=$lib/dummysizes
fc=${FC:-gfortran}

give_up () {
  echo "check.sh: $1" >&2
  [ -n "$2" ] && tail -n 10 "$2" >&2
  exit 77
}

command -v "$fc" >/dev/null 2>&1 || give_up "no Fortran compiler ($fc)"
[ -f "$tree/$rel" ] || give_up "no $tree/$rel"
[ -x "$dummy" ] || give_up "no $dummy (the tree must be built)"

# undefined <suffix> <directory>: sets $calls to the Scotch routines that
# the program calls, $files to the interface files that hold them, and
# $undef to the calls that these files, compiled with the suffix, do not
# define.
undefined () {
  mkdir "$2" || give_up "cannot create $2"
  "$dummy" "-s$1" "$lib/library_f.h" "$2/scotchf.h" > "$2/dummysizes.log" 2>&1 &&
    "$dummy" "-s$1" "$tree/$rel" "$2/test_scotch_mesh_build_f.f90" >> "$2/dummysizes.log" 2>&1 ||
    give_up "dummysizes -s$1 fails:" "$2/dummysizes.log"
  (cd "$2" && "$fc" -I. -c test_scotch_mesh_build_f.f90 -o test_scotch_mesh_build_f.o) > "$2/fc.log" 2>&1 ||
    give_up "$fc does not compile the program generated with -s$1:" "$2/fc.log"
  calls=$(nm -u "$2/test_scotch_mesh_build_f.o" | awk '{ print $NF }' | grep -i '^scotchf' | sort -u | tr '\n' ' ')
  [ -n "$calls" ] || give_up "the program calls no Scotch routine"

  files=
  for call in $calls; do                          # scotchfmeshinit_sfx_ -> meshinit
    name=$(printf '%s\n' "$call" | sed -e 's/_*$//' -e "s/$1\$//" -e 's/^[Ss][Cc][Oo][Tt][Cc][Hh][Ff]//' | tr 'A-Z' 'a-z')
    file=$(grep -l -w "$name" "$lib"/library_*_f.c 2>/dev/null | head -n 1)
    [ -n "$file" ] || give_up "no file of the Fortran interface holds the routine $name ($call)"
    case " $files " in *" $file "*) ;; *) files="$files $file" ;; esac
  done
  defs=
  for file in $files; do
    objt=$2/$(basename "$file" .c).o
    ${CC:-cc} -Drestrict=__restrict -DSCOTCH_RENAME ${1:+-DSCOTCH_RENAME_ALL -DSCOTCH_NAME_SUFFIX=$1} \
              -I"$lib" -I"$tree/include" -c "$file" -o "$objt" > "$2/cc.log" 2>&1 ||
      give_up "$(basename "$file") does not compile with the suffix \"$1\":" "$2/cc.log"
    defs="$defs $(nm -g --defined-only "$objt" | awk '{ print $NF }' | tr '\n' ' ')"
  done
  undef=
  for call in $calls; do
    case " $defs " in *" $call "*) ;; *) undef="$undef $call" ;; esac
  done
  undef=${undef# }
}

undefined "" plain
[ -z "$undef" ] || give_up "without a suffix, the program already calls routines that the interface does not define: $undef"

undefined "$suff" suffixed
names=$(for file in $files; do basename "$file"; done | tr '\n' ' ')
if [ -n "$undef" ]; then
  echo "$rel: generated with dummysizes -s$suff, the program calls $undef, which a library built with SCOTCH_NAME_SUFFIX=$suff does not define (${names% } then defines $(for call in $undef; do printf '%s ' "${call%_}${suff}_"; done | sed 's/ $//')): the program does not link"
  exit 1
fi
echo "$rel: generated with dummysizes -s$suff, the program calls ${calls% }, which ${names% } defines in a build with SCOTCH_NAME_SUFFIX=$suff"
exit 0
