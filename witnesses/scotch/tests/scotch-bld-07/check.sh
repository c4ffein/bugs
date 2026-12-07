#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree>      (run in a scratch directory)
#
# ci/build_makefile.sh is the script of the build jobs of the Makefile
# pipeline: when the compilation fails, the script must fail, or the job
# is reported as a success. This script runs it twice in a scratch project
# directory (the ci/ directory of the tree, an empty src/Makefile), with a
# "make" of its own first in the PATH: one that succeeds, then one that
# prints an error and exits with status 2, as make does when a compilation
# fails.
#
# exit 0: the script fails when make fails; 1: it succeeds; 77: no bash,
# or the script already fails when make succeeds.

tree=${1:?usage: check.sh <scotch tree>}
work=$(pwd)
rel=ci/build_makefile.sh

command -v bash >/dev/null 2>&1 || { echo "check.sh: no bash" >&2; exit 77; }
[ -f "$tree/$rel" ] || { echo "check.sh: no $tree/$rel" >&2; exit 77; }

# build <directory> <exit status of make>: runs the script, prints its status.
build () {
  mkdir -p "$1/job/src" "$1/bin" &&
    cp -R "$tree/ci" "$1/job/ci" && chmod -R u+w "$1/job" || return 99
  printf 'all :\n' > "$1/job/src/Makefile"
  printf '#!/bin/sh\necho "make: *** [Makefile:1: scotch] Error $MAKE_STATUS (the make of the test)"\nexit $MAKE_STATUS\n' > "$1/bin/make"
  [ "$2" -eq 0 ] && printf '#!/bin/sh\necho "make: built (the make of the test)"\nexit 0\n' > "$1/bin/make"
  chmod +x "$1/bin/make"
  (cd "$1/job" && env PATH="$work/$1/bin:$PATH" MAKE_STATUS="$2" CI_PIPELINE_SOURCE=push \
                      JOB_INT=32 JOB_THREAD=n JOB_DETERMINISTIC=n JOB_DEBUG=n JOB_RENAME=n bash ./ci/build_makefile.sh) > "$1/build.log" 2>&1
  echo $?
}

good=$(build good 0)
if [ "$good" != 0 ]; then
  echo "check.sh: $rel exits with status $good when make succeeds:" >&2
  tail -n 10 good/build.log >&2
  exit 77
fi
grep -q 'the make of the test' good/build.log || { echo "check.sh: $rel did not run make" >&2; exit 77; }

bad=$(build bad 2)
grep -q 'the make of the test' bad/build.log || { echo "check.sh: $rel did not run make" >&2; exit 77; }
if [ "$bad" = 0 ]; then
  pipe=$(grep -n 'make.*|' "$tree/$rel" | head -n 1 | cut -d: -f1)
  echo "$rel${pipe:+:$pipe}: make exits with status 2 and the script exits with status 0: the build job succeeds on a failed build"
  exit 1
fi
echo "$rel: make exits with status 2 and the script exits with status $bad"
exit 0
