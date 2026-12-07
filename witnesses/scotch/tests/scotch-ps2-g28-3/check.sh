#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> deco
#        check.sh <scotch tree> once <section>
# (run in a scratch directory)
#
# Both look at doc/src/scotch/s_p.tex, the chapter of the Scotch user's
# manual on the programs, in the section of one program ("\subsubsection{
# \texttt{<section>}…").
#
# deco : the section of amk_grf names decomposition-defined architecture
#        types as "deco~<n>". amk_grf writes one type by default and another
#        one with its "-2" option (the first two words of its output): the
#        section must name no other type.
# once : no option has two identical entries ("\iteme[\texttt{-x}…]") in
#        the option list of the section.
#
# exit 0: fine; 1: the manual is wrong; 77: a file or a program is missing.

tree=${1:?usage: check.sh <scotch tree> deco | once <section>}
mode=${2:?usage: check.sh <scotch tree> deco | once <section>}
rel=doc/src/scotch/s_p.tex

[ -f "$tree/$rel" ] || { echo "check.sh: no $tree/$rel"; exit 77; }

# The lines of a section, each with its number in the file: "number:text".
section () {
  awk -v sect="$1" '
    /^\\(sub)*section\{/ {
      title = $0
      sub (/^\\(sub)*section\{[{]?(\\texttt\{|\\tt )/, "", title)
      gsub (/\\_/, "_", title)
      insect = (index (title, sect "}") == 1)
      next
    }
    insect { print NR ":" $0 }' "$tree/$rel"
}

case $mode in
  deco)
    graf=$tree/src/check/data/m4x4.grf
    [ -x "$tree/bin/amk_grf" ] || { echo "check.sh: $tree/bin/amk_grf: not built"; exit 77; }
    [ -f "$graf" ]             || { echo "check.sh: $graf: no such file"; exit 77; }
    "$tree/bin/amk_grf" "$graf" plain.tgt > plain.log 2>&1 &&
    "$tree/bin/amk_grf" -2 "$graf" two.tgt > two.log 2>&1
    if [ $? -ne 0 ]; then
      tail -n 3 plain.log two.log 2>/dev/null
      echo "check.sh: amk_grf fails"
      exit 77
    fi
    dflt=$(tr -s ' \t\n' '\n\n\n' < plain.tgt | sed -n '1,2p' | tr '\n' ' ' | sed 's/ $//')
    with=$(tr -s ' \t\n' '\n\n\n' < two.tgt   | sed -n '1,2p' | tr '\n' ' ' | sed 's/ $//')
    case "$dflt|$with" in
      "deco "[0-9]*"|deco "[0-9]*) ;;
      *) echo "check.sh: amk_grf writes \"$dflt\" and \"$with\", not two \"deco\" architectures"; exit 77 ;;
    esac
    section amk_grf > section.txt
    [ -s section.txt ] || { echo "check.sh: $rel: no section \"amk_grf\""; exit 77; }
    grep -o -n 'deco~[0-9][0-9]*' section.txt > named.txt # "line of section.txt:deco~n"
    [ -s named.txt ] || { echo "check.sh: $rel: the section of amk_grf names no \"deco~<n>\" type"; exit 77; }
    status=0
    while IFS=: read -r num type; do
      case "deco ${type#deco~}" in
        "$dflt" | "$with") continue ;;
      esac
      line=$(sed -n "${num}p" section.txt | cut -d: -f1)
      echo "$rel:$line: the section of amk_grf names a \"$type\" architecture; amk_grf writes \"$dflt\", and \"$with\" with -2"
      status=1
    done < named.txt
    [ $status -eq 0 ] && echo "$rel: the section of amk_grf names the types that amk_grf writes, \"$dflt\" and \"$with\""
    exit $status
    ;;
  once)
    sect=${3:?usage: check.sh <scotch tree> once <section>}
    section "$sect" > section.txt
    [ -s section.txt ] || { echo "check.sh: $rel: no section \"$sect\""; exit 77; }
    grep -E '^[0-9]+:\\iteme\[[{]?(\\texttt\{|\{\\tt )-' section.txt > entries.txt
    [ -s entries.txt ] || { echo "check.sh: $rel: no option entry in the section \"$sect\""; exit 77; }
    awk -v rel="$rel" -v sect="$sect" '
      {
        num  = substr ($0, 1, index ($0, ":") - 1)
        text = substr ($0, index ($0, ":") + 1)
        if (text in first) {
          print rel ":" num ": the section of " sect " has a second entry " text " (the first one at line " first[text] ")"
          bad = 1
        }
        else
          first[text] = num
      }
      END {
        if (! bad) print rel ": the " NR " option entries of the section of " sect " are all different"
        exit bad
      }' entries.txt
    exit $?
    ;;
  *)
    echo "check.sh: unknown mode \"$mode\""
    exit 77
    ;;
esac
