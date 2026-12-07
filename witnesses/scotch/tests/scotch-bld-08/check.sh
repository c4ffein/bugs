#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <built scotch tree> <name of a CMake test>     (run in a scratch directory)
#
# Runs the command of one add_test() of src/check/CMakeLists.txt as ctest
# would, without CMake: the text given to "${BASH} -c" is taken from the
# file and its CMake variables are replaced (the mpirun of this machine,
# the programs of the tree, "cmp" for "cmake -E compare_files").
#
# The command is run twice in the same directory, as two runs of ctest in
# one build directory are:
#   1. with the programs of the tree: it must succeed, and leaves its
#      output files;
#   2. with programs that print an error and exit with status 1 in place
#      of dgscat and dggath: it must fail.
#
# exit 0: the test fails when its programs fail; 1: it succeeds; 77: no
# bash or mpirun, no such test, or the first run fails.

tree=${1:?usage: check.sh <scotch tree> <name of a CMake test>}
name=${2:?usage: check.sh <scotch tree> <name of a CMake test>}
work=$(pwd)
rel=src/check/CMakeLists.txt

give_up () {
  echo "check.sh: $1" >&2
  [ -n "$2" ] && tail -n 10 "$2" >&2
  exit 77
}

command -v bash >/dev/null 2>&1 || give_up "no bash"
mpirun=$(command -v mpirun) || give_up "no mpirun"
[ -f "$tree/$rel" ] || give_up "no $tree/$rel"
for prog in dgscat dggath; do
  [ -x "$tree/bin/$prog" ] || give_up "no $tree/bin/$prog (the tree must be built)"
done

# The line of the test, then the text between -c " and "): a backslash at
# the end of a line of a quoted argument continues it.
awk -v name="$name" '
  ! on && $0 ~ ("^[ \t]*add_test[ \t]*\\([ \t]*NAME[ \t]+" name "[ \t]") { on = 1; print NR > "line.txt" }
  on {
    line = $0
    last = (line ~ /"[ \t]*\)[ \t]*$/)
    sub (/\\$/, "", line)
    text = text line
    if (last) exit
  }
  END {
    if (! on || text !~ /\$\{BASH\}[ \t]+-c[ \t]+"/) exit 3
    sub (/^.*\$\{BASH\}[ \t]+-c[ \t]+"/, "", text)
    sub (/"[ \t]*\)[ \t]*$/, "", text)
    print text
  }' "$tree/$rel" > command.txt || give_up "$rel: no test $name run by \${BASH} -c"
line=$(cat line.txt)

mkdir tools stubs run || give_up "cannot write in $work"
cat > tools/cmake <<'END'
#!/bin/sh
# cmake -E compare_files <file> <file>, and nothing else.
[ "$1" = -E ] && [ "$2" = compare_files ] || { echo "the cmake of the test only knows -E compare_files" >&2; exit 2; }
shift 2
while [ $# -gt 2 ]; do shift; done
exec cmp -s "$1" "$2"
END
for prog in dgscat dggath; do
  printf '#!/bin/sh\necho "%s: ERROR: the program of the test fails" >&2\nexit 1\n' $prog > stubs/$prog
done
chmod +x tools/cmake stubs/dgscat stubs/dggath

# filled <directory of the programs>: the command, CMake variables replaced.
filled () {
  sed -e "s#\${MPIEXEC_EXECUTABLE}#$mpirun#g" -e 's#${MPIEXEC_PREFLAGS}#--oversubscribe#g' -e 's#${MPIEXEC_NUMPROC_FLAG}#-np#g' \
      -e "s#\$<TARGET_FILE:\([A-Za-z0-9_]*\)>#$1/\1#g" -e "s#\${CMAKE_COMMAND}#$work/tools/cmake#g" \
      -e "s#\${dat}#$tree/src/check/data#g" command.txt
}
filled "$tree/bin" > first.sh
filled "$work/stubs" > second.sh
if grep -q -e '\${' -e '\$<' first.sh; then
  give_up "$rel:$line: the command of $name has a CMake variable that this script does not know:" first.sh
fi

(cd run && bash "$work/first.sh") < /dev/null > first.log 2>&1 ||
  give_up "$rel:$line: the command of $name fails with the programs of the tree:" first.log

(cd run && bash "$work/second.sh") < /dev/null > second.log 2>&1
stat=$?
grep -q 'the program of the test fails' second.log || give_up "$rel:$line: the second run did not run the failing programs:" second.log
if [ $stat -eq 0 ]; then
  echo "$rel:$line: test $name succeeds when dgscat and dggath both exit with status 1, in a directory where it was run before: its last command compares the output file of the earlier run"
  exit 1
fi
echo "$rel:$line: test $name fails (status $stat) when dgscat and dggath fail"
exit 0
