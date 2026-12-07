#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# The two synopses of SCOTCH_dmeshBuildAdm in the PT-Scotch user's guide
# describe the routine of the library: the C synopsis has the parameters of
# the definition in library_dmesh_build_adm.c, the Fortran synopsis those of
# the wrapper in library_dmesh_build_adm_f.c.
#
# Both lists are read from the tree. They must be as long, and an argument
# that the manual names like a parameter of the code (the code may add "ptr")
# must be at the same position on both sides.
#
# usage: check.sh <scotch tree> c|fortran
#        exit 0: they agree, 1: they do not, 77: one of the lists was not found

tree=${1:?usage: check.sh <scotch tree> c|fortran}
tex=$tree/doc/src/ptscotch/p_l.tex

# The names of the arguments of the synopsis of routine $2 in manual $1, one
# a line: the last cell of each row of the table that begins with "$2 (".
docargs () {
  awk -v name="$2" '
    ! on {
      row = $0
      gsub (/\\_/, "_", row)
      if (row ~ ("(^|[ \t])" name "[ \t]*\\([ \t]*&"))
        on = 1
    }
    on {
      row = $0
      if (row ~ /\\end\{tabular\}/) exit
      n = split (row, cell, "&")
      arg = cell[n]
      gsub (/\\\\|[,)]|[ \t]/, "", arg)
      gsub (/\\_/, "_", arg)
      if (n >= 3 && arg != "") print arg
    }' "$1"
}

# The names of the parameters of a list of C declarations read on the
# standard input: "type name, type name[n], ..." without its parentheses.
parnames () {
  awk '
    { text = text " " $0 }
    END {
      n = split (text, par, ",")
      for (i = 1; i <= n; i ++) {
        sub (/\[[0-9]*\][ \t]*$/, "", par[i])
        sub (/[ \t]+$/, "", par[i])
        sub (/^.*[ \t*]/, "", par[i])
        if (par[i] != "" && par[i] != "void") print par[i]
      }
    }'
}

# The parameters of the definition of C routine $2 in file $1: what is
# between "$2 (" at the beginning of a line and the next ")".
defargs () {
  awk -v name="$2" '
    ! on && $0 ~ ("^" name "[ \t]*\\(") { on = 1; sub (/^[^(]*\(/, "") }
    on {
      gsub (/\/\*[^*]*\*+([^\/*][^*]*\*+)*\//, "")
      if (i = index ($0, ")")) { print substr ($0, 1, i - 1); exit }
      print
    }' "$1" | parnames
}

# The parameters of the SCOTCH_FORTRAN wrapper $2 in file $1: the first
# parenthesized list after "NAME, name,".
wrapargs () {
  awk -v name="$2" '
    { sub (/\\$/, ""); text = text " " $0 }
    END {
      if (! match (text, "SCOTCH_FORTRAN *\\([ \t]*[A-Z0-9_]+[ \t]*,[ \t]*" name "[ \t]*,[ \t]*\\(")) exit
      text = substr (text, RSTART + RLENGTH)
      print substr (text, 1, index (text, ")") - 1)
    }' "$1" | parnames
}

case "$2" in
  c)       what=SCOTCH_dmeshBuildAdm
           src=$tree/src/libscotch/library_dmesh_build_adm.c
           [ -f "$src" ] || { echo "check.sh: $src: no such file"; exit 77; }
           defargs "$src" "$what" > code.txt ;;
  fortran) what=scotchfdmeshbuildadm
           src=$tree/src/libscotch/library_dmesh_build_adm_f.c
           [ -f "$src" ] || { echo "check.sh: $src: no such file"; exit 77; }
           wrapargs "$src" dmeshbuildadm > code.txt ;;
  *)       echo "usage: check.sh <scotch tree> c|fortran"; exit 2 ;;
esac
[ -f "$tex" ] || { echo "check.sh: $tex: no such file"; exit 77; }
docargs "$tex" "$what" > doc.txt
[ -s doc.txt ]  || { echo "check.sh: no synopsis of $what in $tex"; exit 77; }
[ -s code.txt ] || { echo "check.sh: no parameter list of $what in $src"; exit 77; }

awk -v name="$what" '
  NR == FNR { docnbr ++; doc[FNR] = $1; next }
            { codenbr ++; code[FNR] = $1; key = $1; sub (/ptr$/, "", key); pos[key] = FNR; pos[$1] = FNR }
  END {
    for (i = 1; i <= docnbr; i ++) {
      j = pos[doc[i]]
      if (j != "" && j != i)
        msg = msg sprintf ("%s: the manual has \"%s\" as argument %d, the code takes \"%s\" as argument %d\n", name, doc[i], i, code[j], j)
    }
    if (docnbr != codenbr)
      msg = msg sprintf ("%s: the manual lists %d arguments, the code takes %d\n", name, docnbr, codenbr)
    if (msg != "") {
      printf "  manual:"; for (i = 1; i <= docnbr; i ++) printf " %s", doc[i]; printf "\n"
      printf "  code:  "; for (i = 1; i <= codenbr; i ++) printf " %s", code[i]; printf "\n"
      printf "%s", msg
      exit 1
    }
  }' doc.txt code.txt
