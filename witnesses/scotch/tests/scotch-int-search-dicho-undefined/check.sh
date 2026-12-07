#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# A routine that src/libscotch/common.h declares exists in libscotch: a
# program that includes the header and calls the routine links. This script
# checks it for intSearchDicho(): as long as common.h of the tree declares
# it, it writes a program that calls it, and builds that program as
# src/check/Makefile builds an internal test (compiler and flags of
# src/Makefile.inc, "../libscotch/module.h", -lscotch -lscotcherr). The
# program is only linked, never run. A routine of common.h also has its
# renaming entry in module.h, as its neighbors intSort2asc1() and intGcd()
# have, so that libscotch does not export it under its bare name.
#
# usage: check.sh <scotch tree>
#   exit 0: intSearchDicho is not declared any longer, or it is declared,
#           renamed and defined
#   exit 1: it is declared, and not defined or not renamed
#   exit 77: the tree has no common.h, or the program cannot be compiled

tree=${1:?usage: check.sh <scotch tree>}
name=intSearchDicho
hdr=$tree/src/libscotch/common.h
mod=$tree/src/libscotch/module.h

for f in "$hdr" "$mod" "$tree/src/Makefile.inc"; do
  [ -f "$f" ] || { echo "check.sh: $f: no such file"; exit 77; }
done

decl=$(grep -n "[^A-Za-z0-9_]$name[[:space:]]*(" "$hdr")
if [ -z "$decl" ]; then
  echo "check.sh: common.h does not declare $name: nothing to link"
  exit 0
fi
echo "common.h:$decl"

cat > call.c <<END
#include "../libscotch/module.h"
#include "../libscotch/common.h"

INT                 (* funcptr) (const INT * const, const INT, const INT, const INT) = $name;

int
main (void)
{
  return ((funcptr != NULL) ? 0 : 1);
}
END
cat > call.mk <<'END'
include $(TREE)/src/Makefile.inc

call.o : call.c
	$(CCS) $(CFLAGS) -I$(TREE)/include -I$(TREE)/src/check -c call.c -o call.o

call : call.o
	$(CCS) call.o -o call -L$(TREE)/lib -lscotch -lscotcherr $(LDFLAGS)
END

if ! make -s -f call.mk TREE="$tree" call.o > compile.log 2>&1; then
  cat compile.log
  echo "check.sh: a program that takes the address of $name does not compile"
  exit 77
fi

undef=0
if ! make -s -f call.mk TREE="$tree" call > link.log 2>&1; then
  if grep -q "undefined reference to .*$name" link.log; then
    grep "undefined reference" link.log
    undef=1
  else
    cat link.log
    echo "check.sh: the program does not link, for another reason"
    exit 77
  fi
fi
noren=0
if grep -q "^#define[[:space:]][[:space:]]*intSort2asc1[[:space:]]" "$mod" &&
   ! grep -q "^#define[[:space:]][[:space:]]*$name[[:space:]]" "$mod"; then
  noren=1
fi

line=${decl%%:*}
if [ $undef = 1 ] && [ $noren = 1 ]; then
  echo "check.sh: common.h:$line declares $name, which libscotch does not define and module.h does not rename"
elif [ $undef = 1 ]; then
  echo "check.sh: common.h:$line declares $name, which libscotch does not define"
elif [ $noren = 1 ]; then
  echo "check.sh: module.h renames intSort2asc1 and the other routines of common.h, but has no entry for $name"
fi
[ $undef = 0 ] && [ $noren = 0 ]
