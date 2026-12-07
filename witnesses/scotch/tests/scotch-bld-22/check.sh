#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> man    <page> <program>…
#        check.sh <scotch tree> manual <tex file> <section> <program>…
#        check.sh <scotch tree> once   <page>
#        check.sh <scotch tree> markup <page>
# (run in a scratch directory)
#
# man    : every option that the usage text of the programs lists ("<program>
#          -h") has an entry in the OPTIONS section of man/man1/<page>.1.txt,
#          the manual page of these programs.
# manual : the same for the option list of the section of the user's manual
#          which begins with "\subsubsection{\texttt{<section>}…" (or "{\tt
#          <section>}") in <tex file>.
# once   : no option has two entries in the OPTIONS section of the page.
# markup : the page, which is plain text for txt2man, holds no LaTeX command.
#
# An entry of the document "-xyz" stands for the option of the usage text
# the name of which begins it: the longest one in the same case, else the
# longest one whatever the case (the programs take their options in both
# cases), else the one with the same first letter (the "-o" entry of
# gout(1) for "-Oi", "-Om"…); then every option of several letters which
# begins with the letter of a documented option is documented ("-ro", "-rr"
# and "-rv" by one "-r" entry).
#
# exit 0: fine; 1: an option is not documented (or is twice, or a LaTeX
# command is in the page); 77: a file or a program is missing.

tree=${1:?usage: check.sh <scotch tree> man|manual|once|markup …}
mode=${2:?usage: check.sh <scotch tree> man|manual|once|markup …}
shift 2

# The entries of the OPTIONS section of a manual page: "line:name", the
# name without the escape characters that txt2man takes as font changes.
manentries () {
  awk '
    /^OPTIONS/              { inopt = 1; next }
    /^[A-Z][A-Z ]*$/        { inopt = 0 }
    inopt && /^  -[^ \t]/   { name = $1; gsub (/\033/, "", name); print NR ":" substr (name, 2) }' "$1"
}

case $mode in
  man)
    rel=man/man1/${1:?page}.1.txt
    what="OPTIONS section"
    shift
    [ -f "$tree/$rel" ] || { echo "check.sh: no $tree/$rel"; exit 77; }
    manentries "$tree/$rel" > entries.txt
    ;;
  manual)
    rel=${1:?tex file}
    sect=${2:?section}
    what="section \"$sect\""
    shift 2
    [ -f "$tree/$rel" ] || { echo "check.sh: no $tree/$rel"; exit 77; }
    # From the heading of the section to the next heading; the option
    # entries are the "\iteme[\texttt{-x}…]" lines.
    awk -v sect="$sect" '
      /^\\(sub)*section\{/ {
        title = $0
        sub (/^\\(sub)*section\{[{]?(\\texttt\{|\\tt )/, "", title)
        gsub (/\\_/, "_", title)
        insect = (index (title, sect "}") == 1)
        if (insect) found = NR
        next
      }
      insect && /^\\iteme\[[{]?(\\texttt\{|\{\\tt )-/ {
        name = $0
        sub (/^\\iteme\[[{]?(\\texttt\{|\{\\tt )-/, "", name)
        sub (/[}{\\].*$/, "", name)
        gsub (/[ \t]/, "", name)
        print NR ":" name
      }
      END { if (! found) exit 3 }' "$tree/$rel" > entries.txt
    if [ $? -eq 3 ]; then
      echo "check.sh: $rel: no section \"$sect\""
      exit 77
    fi
    ;;
  once)
    rel=man/man1/${1:?page}.1.txt
    [ -f "$tree/$rel" ] || { echo "check.sh: no $tree/$rel"; exit 77; }
    manentries "$tree/$rel" > entries.txt
    [ -s entries.txt ] || { echo "check.sh: $rel: no entry in the OPTIONS section"; exit 77; }
    awk -F: -v rel="$rel" '
      { name = substr ($0, length ($1) + 2) }
      name in first { print rel ":" $1 ": option -" name " has a second entry in the OPTIONS section (the first one at line " first[name] ")"; bad = 1; next }
      { first[name] = $1 }
      END { exit bad }' entries.txt
    exit $?
    ;;
  markup)
    rel=man/man1/${1:?page}.1.txt
    [ -f "$tree/$rel" ] || { echo "check.sh: no $tree/$rel"; exit 77; }
    found=$(grep -n -E '\\[A-Za-z]+\{' "$tree/$rel" | head -n 1)
    [ -z "$found" ] && exit 0
    printf '%s\n' "$rel:${found%%:*}: a LaTeX command in the text of the manual page: $(printf '%s\n' "${found#*:}" | sed 's/^ *//')"
    exit 1
    ;;
  *)
    echo "check.sh: unknown mode \"$mode\""
    exit 77
    ;;
esac

[ $# -ge 1 ] || { echo "check.sh: no program given"; exit 77; }

# The options of the usage texts: "name<TAB>program<TAB>line of the usage".
: > options.txt
for prog in "$@"; do
  [ -x "$tree/bin/$prog" ] || { echo "check.sh: $tree/bin/$prog: not built"; exit 77; }
  case $prog in
    dg*) mpirun --oversubscribe -np 1 "$tree/bin/$prog" -h > "usage_$prog.txt" 2>&1 ;; # The parallel programs need MPI_Init()
    *)   "$tree/bin/$prog" -h > "usage_$prog.txt" 2>&1 ;;
  esac
  awk -v prog="$prog" '
    /^[ \t]+-[^ \t]+[ \t]*:/ {
      line = $0
      sub (/^[ \t]+/, "", line)
      name = substr ($1, 2)
      sub (/<[^>]*>$/, "", name)
      sub (/:$/, "", name)
      print name "\t" prog "\t" line
    }' "usage_$prog.txt" > "options_$prog.txt"
  if [ ! -s "options_$prog.txt" ]; then
    echo "check.sh: \"$prog -h\" lists no option"
    exit 77
  fi
  cat "options_$prog.txt" >> options.txt
done

awk -F'\t' -v rel="$rel" -v what="$what" -v progs="$*" '
  function best (name,    pass, u, found) {       # Option of the usage texts that an entry of the document stands for
    for (pass = 1; pass <= 3; pass ++) {
      found = ""
      for (u in usage) {
        if (((pass == 1) && (index (name, u) == 1)) ||
            ((pass == 2) && (index (tolower (name), tolower (u)) == 1)) ||
            ((pass == 3) && (tolower (substr (name, 1, 1)) == tolower (substr (u, 1, 1))))) {
          if (length (u) > length (found))
            found = u
        }
      }
      if (found != "")
        return (found)
    }
    return ("")
  }
  NR == FNR {                                     # options.txt
    if (! ($1 in usage)) { usage[$1] = $3; prog[$1] = $2; order[++ nbr] = $1 }
    next
  }
  {                                               # entries.txt, "line:name"
    name = substr ($0, index ($0, ":") + 1)
    u = best (name)
    if (u != "")
      done[u] = 1
  }
  END {
    for (m in done) {
      for (u in usage) {
        if ((length (u) > 1) && (tolower (substr (u, 1, 1)) == tolower (substr (m, 1, 1))))
          also[u] = 1
      }
    }
    for (i = 1; i <= nbr; i ++) {
      u = order[i]
      if (! (u in done) && ! (u in also)) {
        print rel ": " what " has no entry for this option of " prog[u] ": " usage[u]
        bad ++
      }
    }
    if (bad)
      print rel ": " bad " of the " nbr " options that \"" progs " -h\" list" (progs ~ / / ? "" : "s") " " (bad > 1 ? "are" : "is") " not in the " what
    else
      print rel ": the " nbr " options that \"" progs " -h\" list" (progs ~ / / ? "" : "s") " are in the " what
    exit (bad ? 1 : 0)
  }' options.txt entries.txt
