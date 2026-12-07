#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# usage: check.sh <scotch tree>      (run in a scratch directory)
#
# Builds Scotch with CMake and -DSCOTCH_NAME_SUFFIX=_sfx, installs it in
# the working directory and configures consumer/CMakeLists.txt, which
# calls find_package(SCOTCH CONFIG REQUIRED), against that installation.
# The installed SCOTCHConfig.cmake must only include files that were
# installed with it.
#
# The sources are first copied, without what a Makefile build left in
# them: CMake's include path has the source directory before the
# directory of its own generated headers.
#
# exit 0: find_package(SCOTCH) works; 1: it fails on a file that
# SCOTCHConfig.cmake includes and that is not installed; 77: no cmake, or
# the build itself does not get that far.

tree=${1:?usage: check.sh <scotch tree>}
dir=$(dirname "$0")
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

cmake -S source -B build -G "Unix Makefiles" -DCMAKE_INSTALL_PREFIX="$work/install" -DBUILD_SHARED_LIBS=ON \
      -DSCOTCH_NAME_SUFFIX=_sfx -DBUILD_PTSCOTCH=OFF -DENABLE_TESTS=OFF > configure.log 2>&1 ||
  give_up "cmake does not configure the tree with a name suffix:" configure.log
cmake --build build -- -j2 > build.log 2>&1 ||
  give_up "the suffixed build fails:" build.log
cmake --build build --target install > install.log 2>&1 ||
  give_up "the installation fails:" install.log

config=$(find install -name SCOTCHConfig.cmake | head -n 1)
[ -n "$config" ] || give_up "no SCOTCHConfig.cmake was installed" install.log

if cmake -S "$dir/consumer" -B consumer-build -DCMAKE_PREFIX_PATH="$work/install" > consumer.log 2>&1; then
  exit 0
fi

# The files that find_package() could not include, and whether they are there.
missing=$(grep -A 3 'include could not find requested file' consumer.log | grep -o '[A-Za-z0-9_]*Targets\.cmake' | sort -u)
if [ -n "$missing" ]; then
  for file in $missing; do
    [ -f "$(dirname "$config")/$file" ] ||
      echo "find_package(SCOTCH) fails: the installed SCOTCHConfig.cmake includes $file, which a build with SCOTCH_NAME_SUFFIX does not install"
  done
  exit 1
fi
give_up "find_package(SCOTCH) fails for another reason:" consumer.log
