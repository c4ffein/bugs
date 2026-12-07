#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> man    man/man1/dgscat.1.txt|man/man1/dgscat.1
#        check.sh <scotch tree> manual doc/src/ptscotch/p_p.tex
# (run in a scratch directory)
#
# gscat, the sequential counterpart of dgscat, is documented with it: in
# the dgscat(1) manual page and in the "dgscat / gscat" section of the
# PT-Scotch user's manual. This script takes the synopsis of gscat from
# the document and runs it as written: nothing for "options", a graph of
# the tree for the input file, a name for the output files, 3 for a
# mandatory parameter. A command written after the synopsis of the
# document must work.
#
# exit 0: it does; 1: the document has no synopsis for gscat, or gscat
# refuses the command; 77: the check cannot be made.

tree=${1:?usage: check.sh <scotch tree> man|manual <file>}
mode=${2:?usage: check.sh <scotch tree> man|manual <file>}
rel=${3:?usage: check.sh <scotch tree> man|manual <file>}
graf=$tree/src/check/data/m4x4.grf

[ -f "$tree/$rel" ]      || { echo "check.sh: no $tree/$rel"; exit 77; }
[ -x "$tree/bin/gscat" ] || { echo "check.sh: $tree/bin/gscat: not built"; exit 77; }
[ -f "$graf" ]           || { echo "check.sh: $graf: no such file"; exit 77; }

# The synopsis of gscat as plain words, "line:gscat word…".
case $mode in
  man)                                            # The SYNOPSIS section, without the font changes of roff
    synop=$(awk '
      /^(\.SH )?SYNOPSIS/       { insyn = 1; next }
      /^(\.SH |[A-Z][A-Z ]*$)/  { insyn = 0 }
      insyn {
        line = $0
        gsub (/\\f[A-Z]/, "", line)
        sub (/^[ \t]+/, "", line)
        if (line ~ /^gscat([ \t]|$)/) { print NR ":" line; exit }
      }' "$tree/$rel")
    ;;
  manual)                                         # The synopsis lines of the "dgscat / gscat" section, without the LaTeX commands
    synop=$(awk '
      /^\\(sub)*section\{/  { insect = ($0 ~ /\{\\tt gscat\}|\\texttt\{gscat\}/); insyn = 0; next }
      insect && /^\\progsyn/ { insyn = 1; next }
      insect && /^\\prog/    { insyn = 0 }
      insect && insyn {
        line = $0
        if (line !~ /^(\{\\tt gscat\}|\\texttt\{gscat\})/) next
        gsub (/\\lb[to] ?/, "", line)             # Line break hints, with the space that ends the command
        gsub (/\\_/, "_", line)
        gsub (/\{\\(tt|it) /, "", line)
        gsub (/\\texttt\{/, "", line)
        gsub (/[{}]/, "", line)
        gsub (/\\\\/, "", line)
        gsub (/\\\//, "", line)
        print NR ":" line; exit
      }' "$tree/$rel")
    ;;
  *)
    echo "check.sh: unknown mode \"$mode\""
    exit 77
    ;;
esac

if [ -z "$synop" ]; then
  echo "$rel: no synopsis for gscat in the document that describes it"
  exit 1
fi
line=${synop%%:*}
text=${synop#*:}

# One argument per word of the synopsis.
set --
for word in ${text#gscat}; do
  name=$(printf '%s\n' "$word" | tr -d '[]')
  case $name in
    options)
      ;;
    igfile | input_graph_file)
      set -- "$@" "$graf" ;;
    ogfile | output_graph_file)
      set -- "$@" 'out-%r.grf' ;;
    *)
      case $word in
        \[*) echo "check.sh: $rel:$line: \"$text\": what is \"$word\"?"; exit 77 ;;
      esac
      set -- "$@" 3 ;;                            # A mandatory parameter
  esac
done

shown=$(printf '%s ' "$@" | sed -e "s|$graf|m4x4.grf|" -e 's/ $//')
"$tree/bin/gscat" "$@" > run.log 2>&1
rc=$?
if [ $rc -ne 0 ]; then
  said=$(grep -m 1 'ERROR: ' run.log | sed -e 's/^.*ERROR: //' -e "s|$graf|m4x4.grf|")
  echo "$rel:$line: \"$text\", but \"gscat $shown\" fails: $said"
  exit 1
fi
if [ ! -s out-0.grf ]; then
  echo "check.sh: \"gscat $shown\" exits with status 0 and writes no out-0.grf"
  exit 77
fi
echo "$rel:$line: \"$text\", and \"gscat $shown\" writes the parts"
exit 0
