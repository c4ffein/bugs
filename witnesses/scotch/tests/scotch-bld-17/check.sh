#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# "make -j esmumps ptesmumps", as the continuous integration of Scotch runs
# it, must build libesmumps once: both targets of src/Makefile are made in
# src/esmumps, and two make processes that build the same objects and the
# same library there at the same time overwrite each other's files.
#
# This script runs "make -j4 esmumps ptesmumps" with the Makefiles and the
# sources of the tree, in a scratch copy of src/esmumps where nothing is
# built yet. Scotch and PT-Scotch are those of the tree, already built: the
# directories in which src/Makefile makes its "scotch" and "ptscotch" targets
# hold a Makefile that has nothing to do. The compiler and the librarian are
# run through a script that logs their command lines, and waits before a
# compilation so that the outcome is the same at every run: a second make
# process that looks for an object during that time does not find it.
#
# usage: check.sh <scotch tree>     (run in a scratch directory)
#
# exit 0: every source file compiled once and the library linked once;
# 1: some of it done twice; 77: it cannot be decided here.

tree=${1:?usage: check.sh <scotch tree>}
here=$(pwd)

makevar () {                                      # Value of a variable of Makefile.inc
  sed -n "s/^$1[[:space:]]*=[[:space:]]*//p" "$tree/src/Makefile.inc" | tail -1
}

for f in src/Makefile src/Makefile.inc src/esmumps/Makefile src/libscotch/module.h lib include; do
  [ -e "$tree/$f" ] || { echo "check.sh: no $tree/$f"; exit 77; }
done
cc=$(makevar CCS)
ar=$(makevar AR)
lib=$(makevar LIB)

# The copy: src/Makefile, src/Makefile.inc and the sources of src/esmumps.
# The headers and the libraries of the tree are reached by links, but for
# those of esmumps, which the "install" targets write.
mkdir -p t/src/esmumps t/src/libscotch t/src/scotch t/src/libscotchmetis t/include t/lib t/bin || exit 77
cp "$tree/src/Makefile" "$tree/src/Makefile.inc" t/src/
cp "$tree"/src/esmumps/*.c "$tree"/src/esmumps/*.h "$tree/src/esmumps/Makefile" t/src/esmumps/
chmod -R u+w t/src
for f in "$tree"/include/* "$tree"/lib/*; do
  case $(basename "$f") in
    *esmumps*) ;;
    *) ln -s "$f" "t/$(basename "$(dirname "$f")")/" ;;
  esac
done
for f in "$tree"/src/libscotch/*.h; do            # The headers that the sources of esmumps include
  ln -s "$f" t/src/libscotch/
done
for d in libscotch scotch libscotchmetis; do      # Already built
  printf 'scotch ptscotch install ptinstall :\n\t@true\n' > t/src/$d/Makefile
done

cat > logrun.sh << 'EOS'
#!/bin/sh
# Logs a command line, waits if it is a compilation, and runs it.
echo "$*" >> "$LOGRUN"
case " $* " in
  *" -c "*) sleep 0.3 ;;
esac
exec "$@"
EOS
chmod +x logrun.sh
: > commands.log

(cd t/src &&
 LOGRUN="$here/commands.log" make -j4 esmumps ptesmumps \
   CCS="$here/logrun.sh $cc" AR="$here/logrun.sh $ar") > make.log 2>&1
rc=$?

compiled=$(grep -c -- ' -c ' commands.log)
twice=$(grep -- ' -c ' commands.log | sed 's/.* -c \([^ ]*\) .*/\1/' | sort | uniq -d | tr '\n' ' ')
links=$(grep -c -- " libesmumps$lib " commands.log)
if [ "$compiled" -eq 0 ] || [ "$links" -eq 0 ]; then
  tail -n 20 make.log
  echo "check.sh: \"make -j4 esmumps ptesmumps\" built nothing (status $rc)"
  exit 77
fi
echo "check.sh: \"make -j4 esmumps ptesmumps\": status $rc, libesmumps$lib linked $links time(s), compiled twice: ${twice:-nothing}"
if [ "$links" -gt 1 ] || [ -n "$twice" ]; then
  [ $rc -ne 0 ] && grep -m 3 -e 'Error' -e 'undefined reference' -e 'file truncated' -e 'file not recognized' make.log
  exit 1
fi
if [ $rc -ne 0 ]; then
  tail -n 20 make.log
  echo "check.sh: \"make -j4 esmumps ptesmumps\" fails though it builds everything once"
  exit 77
fi
for f in t/lib/libesmumps$lib t/lib/libptesmumps$lib t/include/esmumps.h; do
  [ -f "$f" ] || { echo "check.sh: $f is not installed"; exit 1; }
done
exit 0
