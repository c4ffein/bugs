#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# Checks that the strategy parser that is shipped already generated, for the
# machines that have no bison or no flex (src/libscotch/last_resort/), was
# generated from the grammar and the lexical analyzer of the same tree
# (src/libscotch/parser_yy.y and parser_ll.l).
#
# usage: check.sh tree yy-prologue|ll-top|regenerate
#   yy-prologue : the C declarations at the top of the grammar (its "%{ ... %}"
#                 block), which bison copies as they are, are in the shipped
#                 parser_yy.c
#   ll-top      : the same for the "%top{ ... }" block of the lexical analyzer
#                 and the shipped parser_ll.c and parser_lh.h
#   regenerate  : bison and flex make the four shipped files again, "#line"
#                 directives aside (their numbering depends on how flex was
#                 built). Skipped (77) unless they are the versions that made
#                 the shipped files.
#
# It runs in the current directory and writes only there.

if [ $# -ne 2 ] ; then
  echo "usage: $0 tree yy-prologue|ll-top|regenerate" >&2
  exit 2
fi

srcdir="$1/src/libscotch"
lrsdir="$srcdir/last_resort"
for file in "$srcdir/parser_yy.y" "$srcdir/parser_ll.l" "$lrsdir/parser_yy.c" "$lrsdir/parser_ly.h" "$lrsdir/parser_ll.c" "$lrsdir/parser_lh.h" ; do
  if [ ! -f "$file" ] ; then
    echo "$0: no file $file" >&2
    exit 2
  fi
done

# block_in block_file generated_file : whether the lines of the block are in
# the generated file, in a row. Says which lines are not there at all.
block_in () {
  if [ ! -s "$1" ] ; then
    echo "$0: block not found in source file" >&2
    exit 2
  fi
  if awk 'NR == FNR { blktab[blknbr ++] = $0; next }
          { gentab[gennbr ++] = $0 }
          END {
            for (i = 0; i + blknbr <= gennbr; i ++) {
              for (j = 0; (j < blknbr) && (gentab[i + j] == blktab[j]); j ++) ;
              if (j == blknbr)
                exit 0
            }
            exit 1
          }' "$1" "$2" ; then
    return 0
  fi
  echo "ERROR: $2 was not generated from the source file of this tree; lines of the source that it lacks:"
  awk 'NR == FNR { gentab[$0] = 1; next }
       (! ($0 in gentab)) { print "  " $0 }' "$2" "$1" | head -8
  return 1
}

o=0
case "$2" in
  yy-prologue )
    awk '/^%\{/ { f = 1; next } /^%\}/ { f = 0 } (f == 1)' "$srcdir/parser_yy.y" > yy_prologue.txt
    block_in yy_prologue.txt "$lrsdir/parser_yy.c" || o=1
    ;;
  ll-top )
    awk '/^%top\{/ { f = 1; next } /^\}/ { f = 0 } (f == 1)' "$srcdir/parser_ll.l" > ll_top.txt
    block_in ll_top.txt "$lrsdir/parser_ll.c" || o=1
    block_in ll_top.txt "$lrsdir/parser_lh.h" || o=1
    ;;
  regenerate )
    command -v bison > /dev/null || { echo "no bison" ; exit 77 ; }
    command -v flex  > /dev/null || { echo "no flex"  ; exit 77 ; }
    bisonold=$(sed -n '1s/^.*GNU Bison \([0-9][0-9.]*[0-9]\).*$/\1/p' "$lrsdir/parser_yy.c")
    bisonnew=$(bison --version | sed -n '1s/^.* \([0-9][0-9.]*[0-9]\)$/\1/p')
    flexold=$(awk '/^#define YY_FLEX_(MAJOR|MINOR|SUBMINOR)_VERSION [0-9]+$/ { v = v s $3; s = "." } END { print v }' "$lrsdir/parser_ll.c")
    flexnew=$(flex --version | sed -n '1s/^flex \([0-9][0-9.]*[0-9]\).*$/\1/p')
    if [ "$bisonold" != "$bisonnew" ] || [ "$flexold" != "$flexnew" ] ; then
      echo "shipped files made by bison $bisonold and flex $flexold, this machine has bison $bisonnew and flex $flexnew"
      exit 77
    fi
    cp "$srcdir/parser_yy.y" "$srcdir/parser_ll.l" .
    bison "-p_SCOTCHyy" --defines="parser_ly.h" --output="parser_yy.c" parser_yy.y || exit 2 # As src/libscotch/Makefile does
    flex "-P_SCOTCHyy" "-oparser_ll.c" "--header-file=parser_lh.h" parser_ll.l || exit 2
    for file in parser_yy.c parser_ly.h parser_ll.c parser_lh.h ; do
      grep -v '^#line ' "$file"         > "$file.new"
      grep -v '^#line ' "$lrsdir/$file" > "$file.old"
      if ! cmp -s "$file.old" "$file.new" ; then
        echo "ERROR: last_resort/$file is not what is generated from the sources of this tree:"
        diff "$file.old" "$file.new" | grep '^[<>]' | head -6
        o=1
      fi
    done
    ;;
  * )
    echo "usage: $0 tree yy-prologue|ll-top|regenerate" >&2
    exit 2
    ;;
esac

exit $o
