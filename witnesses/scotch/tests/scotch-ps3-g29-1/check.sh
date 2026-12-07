#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree> text <CMake file> <generated header>
#        check.sh <scotch tree> make <generated header>     (run in a scratch directory)
#
# metis.h and metisf.h are made by dummysizes from a template of
# src/libscotchmetis, and both libscotchmetisv3 and libscotchmetisv5 are
# built from them; esmumps.h is made for libesmumps and libptesmumps. A
# header that several targets are built from must be generated once.
#
#   text   reads the CMake file (src/libscotchmetis/CMakeLists.txt,
#          src/esmumps/CMakeLists.txt). CMake copies the rule of an
#          add_custom_command() into every target that lists its OUTPUT
#          among its sources, and its documentation asks, when there are
#          several, for one add_custom_target() that DEPENDS on the output
#          and an add_dependencies() of each of these targets on it.
#          Variables made with set() and foreach() loops are followed.
#   make   builds Scotch with CMake's "Unix Makefiles" generator, then,
#          three times: removes the header, runs "make -j4" and counts how
#          many times dummysizes ran on that header. It must run once.
#          To count, and to make the outcome the same at every run,
#          dummysizes is replaced after the build by a script of the same
#          date, which logs its arguments, waits one second and runs the
#          real program: a second make process that looks at the header
#          during that second sees it missing.
#          The sources are first copied, without what a Makefile build
#          left in them: CMake's include path has the source directory
#          before the directory of its own generated headers.
#
# exit 0: generated once; 1: several targets generate it on their own;
# 77: no cmake (make), or it cannot be decided here.

usage='usage: check.sh <scotch tree> text <CMake file> <generated header> | make <generated header>'
tree=${1:?$usage}
mode=${2:?$usage}

if [ "$mode" = text ]; then
  rel=${3:?$usage}
  head=${4:?$usage}
  [ -f "$tree/$rel" ] || { echo "check.sh: no $tree/$rel" >&2; exit 77; }
  awk -v head="$head" -v rel="$rel" '
    function keyword (t) {
      return (t ~ /^(OUTPUT|COMMAND|ARGS|DEPENDS|MAIN_DEPENDENCY|BYPRODUCTS|IMPLICIT_DEPENDS|WORKING_DIRECTORY|COMMENT|DEPFILE|JOB_POOL|VERBATIM|APPEND|USES_TERMINAL|COMMAND_EXPAND_LISTS|ALL|SOURCES)$/)
    }
    function ishead (t) {
      return (t == head || (length (t) > length (head) && substr (t, length (t) - length (head)) == "/" head))
    }
    # True when a word of the list s, or of a set() variable that it names, is the header.
    function hashead (s,   n, i, w, name) {
      n = split (s, w, " ")
      for (i = 1; i <= n; i ++) {
        if (ishead (w[i])) return 1
        if (w[i] ~ /^\$\{[A-Za-z_][A-Za-z0-9_]*\}$/) {
          name = substr (w[i], 3, length (w[i]) - 3)
          if ((name in list) && name != busy) { busy = name; if (hashead (list[name])) { busy = ""; return 1 } busy = "" }
        }
      }
      return 0
    }
    function block (text, first,   n, i, t, tok, cmd, state, name, words, deps, mult) {
      gsub (/"/, " ", text)
      n = split (text, tok, /[ \t\n();]+/)
      cmd = tok[2]; name = tok[3]
      if (cmd == "foreach")    { depth ++; loopvar[depth] = name; loopcnt[depth] = 0; for (i = 4; i <= n; i ++) if (tok[i] != "") loopcnt[depth] ++; return }
      if (cmd == "endforeach") { if (depth > 0) depth --; return }
      words = ""; deps = ""; state = ""
      for (i = 4; i <= n; i ++) {
        t = tok[i]
        if (t == "") continue
        if (cmd == "add_custom_target" && keyword (t)) { state = t; continue }
        if (state == "DEPENDS") deps = deps " " t
        words = words " " t
      }
      if (cmd == "set") { list[name] = words; return }
      if (cmd == "add_custom_command") return
      if (cmd == "add_custom_target")  { if (hashead (deps)) driver[name] = 1; return }
      if (cmd == "add_dependencies")   { waits[name] = waits[name] " " words; return }
      if (words ~ /^ (ALIAS|IMPORTED|INTERFACE)( |$)/) return        # add_library(), add_executable()
      if (! hashead (words)) return
      mult = 1
      for (i = 1; i <= depth; i ++) if (index (name, "${" loopvar[i] "}")) mult *= loopcnt[i]
      nuser ++; user[nuser] = name; userline[nuser] = first; usermult[nuser] = mult; total += mult
    }
    /^[ \t]*#/ { next }
    ! on && /^[ \t]*(set|foreach|endforeach|add_custom_command|add_custom_target|add_library|add_executable|add_dependencies)[ \t]*\(/ { on = 1; acc = ""; first = NR }
    on {
      acc = acc "\n" $0
      if ($0 ~ /\)[ \t]*$/) {
        on = 0
        if (acc ~ /^\n[ \t]*add_custom_command/) {               # The rule that makes the header
          t = acc; gsub (/"/, " ", t)
          if (t ~ ("OUTPUT[ \t\n]+[^ \t\n]*/" head "[ \t\n)]")) { rule = first }
        }
        block (acc, first)
      }
    }
    END {
      if (! rule) { print "check.sh: " rel ": no add_custom_command() with OUTPUT " head > "/dev/stderr"; exit 77 }
      if (total <= 1) exit 0
      bad = 0; names = ""
      for (u = 1; u <= nuser; u ++) {
        names = names (u > 1 ? ", " : "") user[u] (usermult[u] > 1 ? " x" usermult[u] : "")
        ok = 0
        n = split (waits[user[u]], w, " ")
        for (i = 1; i <= n; i ++) if (w[i] in driver) ok = 1
        if (! ok) { bad = 1; if (! where) where = userline[u] }
      }
      if (! bad) exit 0
      print rel ":" where ": " head " (custom command of line " rule ") is a source of " total " targets, " names ", which do not all wait, with add_dependencies(), for one custom target that generates it: each has the rule, and a parallel build runs it several times at once"
      exit 1
    }' "$tree/$rel"
  exit $?
fi

[ "$mode" = make ] || { echo "$usage" >&2; exit 77; }
head=${3:?$usage}
work=$(pwd)

command -v cmake >/dev/null 2>&1 || exit 77
[ -f "$tree/CMakeLists.txt" ] || { echo "check.sh: no $tree/CMakeLists.txt" >&2; exit 77; }

give_up () {
  echo "check.sh: $1" >&2
  [ -n "$2" ] && tail -n 25 "$2" >&2
  exit 77
}

mkdir source || give_up "cannot create $work/source"
(cd "$tree" && tar -cf - --exclude='*.o' --exclude='*.a' --exclude='*.so' --exclude='*.so.*' CMakeLists.txt cmake man src) |
  (cd source && tar -xf -) || give_up "cannot copy the sources of $tree"
chmod -R u+w source                               # The tree may be read-only
if [ -f source/src/Makefile.inc ]; then
  make -C source/src realclean > clean.log 2>&1
  rm -f source/src/Makefile.inc
fi

cmake -S source -B build -G "Unix Makefiles" -DBUILD_SHARED_LIBS=ON \
      -DBUILD_PTSCOTCH=OFF -DBUILD_LIBESMUMPS=OFF -DENABLE_TESTS=OFF > configure.log 2>&1 ||
  give_up "cmake does not configure the tree:" configure.log
make -C build -j2 > build.log 2>&1 ||
  give_up "the build fails:" build.log

made=$(find "$work/build" -name "$head" | head -n 1)
[ -n "$made" ] || give_up "the build made no $head" build.log
prog=$(find "$work/build" -type f -name dummysizes | head -n 1)
[ -n "$prog" ] || give_up "the build made no dummysizes" build.log

mv "$prog" "$prog.real" || give_up "cannot rename $prog"
cat > "$prog" <<END
#!/bin/sh
echo "\$*" >> "$work/runs.log"
sleep 1
exec "$prog.real" "\$@"
END
chmod +x "$prog"
touch -r "$prog.real" "$prog"

for round in 1 2 3; do
  rm -f "$made" runs.log
  make -C build -j4 > "round-$round.log" 2>&1 ||
    give_up "make fails once $head is removed:" "round-$round.log"
  runs=$(grep -c -e "/$head\$" runs.log 2>/dev/null)
  runs=${runs:-0}
  if [ "$runs" -gt 1 ]; then
    echo "make -j4, round $round: dummysizes ran $runs times on $head, from make processes that do not wait for each other"
    exit 1
  fi
  [ "$runs" -eq 1 ] || give_up "make -j4 did not generate $head again" "round-$round.log"
done
exit 0
