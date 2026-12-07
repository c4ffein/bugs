#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# SCOTCH_contextOptionParse() is a public routine of scotch.h. This script
# checks that it is offered to Fortran programs and described in the user's
# manual like the two other context option routines, and that the manual
# names the options as the header file does.
#
# Usage: check.sh tree fortran|manual-entry|manual-option-names
# Exit status: 0 when the check holds, 1 when it does not, 77 when it
# cannot be made here.

tree=$1
what=$2
dir=$(dirname "$0")
manual=$tree/doc/src/scotch/s_l.tex

makevar () {                                      # Value of a variable of Makefile.inc
  sed -n "s/^$1[[:space:]]*=[[:space:]]*//p" "$tree/src/Makefile.inc" | tail -1
}

case "$what" in
  fortran)                                        # A Fortran program that calls the routine links and runs
    fc=$(makevar FCS)
    if [ -z "$fc" ] || ! command -v $fc > /dev/null; then
      echo "check.sh: no Fortran compiler"
      exit 77
    fi
    $fc -I"$tree/include" "$dir/test_scotch_context_option_parse_f.f90" -o test_scotch_context_option_parse_f \
        -L"$tree/lib" -Wl,-rpath,"$tree/lib" -lscotch -lscotcherr $(makevar LDFLAGS) > build.log 2>&1
    if [ $? -ne 0 ]; then
      if grep -q 'undefined reference to .scotchfcontextoptionparse' build.log; then
        echo "check.sh: the library has no Fortran interface for SCOTCH_contextOptionParse():"
        grep -m 1 'undefined reference' build.log
        exit 1
      fi
      cat build.log
      echo "check.sh: cannot build the Fortran test program"
      exit 77
    fi
    ./test_scotch_context_option_parse_f || exit 1
    ;;
  manual-entry)                                   # The manual has a section for the routine, with both synopses
    [ -f "$manual" ] || { echo "check.sh: no $manual"; exit 77; }
    for text in '\subsubsection{\texttt{SCOTCH\_contextOptionParse}}' \
                'int SCOTCH\_contextOptionParse (' \
                'scotchfcontextoptionparse ('; do
      if ! grep -qF "$text" "$manual"; then
        printf '%s\n' "check.sh: the manual (doc/src/scotch/s_l.tex) does not have: $text"
        exit 1
      fi
    done
    ;;
  manual-option-names)                            # Every option name of the manual is one of scotch.h
    [ -f "$manual" ] || { echo "check.sh: no $manual"; exit 77; }
    names=$(sed -e 's/\\lbt *//g' -e 's/\\_/_/g' "$manual" | grep -o 'SCOTCH_OPTIONNUM[A-Z][A-Z]*}' | tr -d '}' | sort -u)
    if [ -z "$names" ]; then
      echo "check.sh: the manual names no context option"
      exit 77
    fi
    o=0
    for name in $names; do
      if ! grep -q "^#define $name[[:space:]]" "$tree/include/scotch.h"; then
        echo "check.sh: the manual (doc/src/scotch/s_l.tex) names the option $name, which scotch.h does not define"
        o=1
      fi
    done
    exit $o
    ;;
  *)
    echo "usage: check.sh tree fortran|manual-entry|manual-option-names"
    exit 2
    ;;
esac
exit 0
