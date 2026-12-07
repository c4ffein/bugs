#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# Every output file type that gout accepts after -O (the letters of the
# O_outList table of src/scotch/gout_o.c) is among the output types that its
# documentation lists for that option.
#
# usage: check.sh <scotch tree> man|txt|usage
#   man    the manual page, man/man1/gout.1
#   txt    the text it is made from with txt2man, man/man1/gout.1.txt
#   usage  the text of "gout -h", in src/scotch/gout_c.c
# exit 0: all are listed, 1: one is not, 77: a list could not be read

tree=${1:?usage: check.sh <scotch tree> man|txt|usage}
src=$tree/src/scotch/gout_o.c
[ -f "$src" ] || { echo "check.sh: $src: no such file"; exit 77; }

# The table: one "letter<TAB>O_OUTTYPE..." a line.
awk '
  /O_outList\[\] *=/ { on = 1 }
  on && match ($0, /\{ *O_OUTTYPE[A-Z0-9_]* *, *"[^"]*" *\}/) {
    item = substr ($0, RSTART, RLENGTH)
    type = item; sub (/^\{ */, "", type); sub (/ *,.*$/, "", type)
    sub (/^[^"]*"/, "", item); sub (/".*$/, "", item)
    print item "\t" type
  }
  on && /\} *;/ { exit }' "$src" > code.txt
[ -s code.txt ] || { echo "check.sh: no O_outList table in $src"; exit 77; }

case "$2" in
man)
  doc=man/man1/gout.1
  [ -f "$tree/$doc" ] || { echo "check.sh: $tree/$doc: no such file"; exit 77; }
  # An item is ".TP", ".B", then its tag; ".RS" and ".RE" open and close a
  # list within an item. The output types are the tags of the list within
  # the item of -o.
  awk '
    /^\.SH/ { opts = ($0 ~ /OPTIONS/); depth = 0; next }
    ! opts  { next }
    /^\.RS/ { depth ++; next }
    /^\.RE/ { depth --; next }
    /^\.B *$/ { tag = 1; next }
    tag {
      tag = 0
      gsub (/\\f[A-Z]|\033/, "")
      if (depth == 0) inopt = ($0 ~ /^-[oO]/)
      else if (depth == 1 && inopt) print $1
    }' "$tree/$doc" > doc.txt ;;
txt)
  doc=man/man1/gout.1.txt
  [ -f "$tree/$doc" ] || { echo "check.sh: $tree/$doc: no such file"; exit 77; }
  # The item of -o goes up to the next line that is indented like it. In
  # it, the output types are the lines "letter  Text" that are indented
  # like the first of them (their own parameters are further right).
  awk '
    /^[A-Z]/ { opts = /^OPTIONS/; inopt = 0; next }
    ! opts   { next }
    /^  -/   { inopt = /^  -[oO]/; col = 0; next }
    inopt && match ($0, /^ +[A-Za-z]  +[A-Z]/) {
      indent = $0; sub (/[^ ].*$/, "", indent)
      if (col == 0) col = length (indent)
      if (length (indent) == col) print $1
    }' "$tree/$doc" > doc.txt ;;
usage)
  doc=src/scotch/gout_c.c
  [ -f "$tree/$doc" ] || { echo "check.sh: $tree/$doc: no such file"; exit 77; }
  # The lines "  -O<letter>[{<arguments>}]  : ..." of the usage text.
  sed -n 's/^ *"  -[oO]\([A-Za-z]\)[^A-Za-z].*$/\1/p' "$tree/$doc" > doc.txt ;;
*)
  echo "usage: check.sh <scotch tree> man|txt|usage"; exit 2 ;;
esac
[ -s doc.txt ] || { echo "check.sh: no output type of option -o could be read in $tree/$doc"; exit 77; }

awk -F '\t' -v doc="$doc" '
  NR == FNR { listed[$1] = 1; list = list " " $1; next }
  ! ($1 in listed) {
    printf "%s: output type \"%s\" (%s in gout_o.c) is not among those of option -o:%s\n", doc, $1, $2, list
    bad = 1
  }
  END { exit bad }' doc.txt code.txt
