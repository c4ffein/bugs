#!/bin/sh
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
#
# Usage: file_tasks_fork.sh <tree> one-output|one-input|two-outputs|input-left-early|stdout-pending
#
# The trees are built with threads, which then (de)compress the files. This
# script compiles the three source files of the file handling routines of the
# tree without the thread macros, so that child processes do it, links them
# with test_common_file_tasks.c, and runs the case. It works in the current
# directory. A run that does not end within 5 seconds is a hang: exit 124.

tree=$1
mode=$2
dir=$(dirname "$0")
data="$tree/src/check/data/bump_b1.grf"

makevar () {
  sed -n "s/^$1[ 	]*=[ 	]*//p" "$tree/src/Makefile.inc"
}
CC=$(makevar CCS)
CFLAGS=$(makevar CFLAGS | sed 's/-DCOMMON_PTHREAD[A-Z_]*//g;s/-DSCOTCH_PTHREAD[A-Z_]*//g')
LDFLAGS=$(makevar LDFLAGS)

case "$CFLAGS" in
  *-DCOMMON_FILE_COMPRESS_GZ*) ;;
  *) echo "file_tasks_fork.sh: tree built without gzip compression"; exit 77 ;;
esac

for name in common_file common_file_compress common_file_decompress; do
  $CC $CFLAGS -I"$tree/src/libscotch" -c "$tree/src/libscotch/$name.c" -o "$name.o" || exit 2
done
$CC $CFLAGS -I"$tree/include" -I"$tree/src/check" "$dir/test_common_file_tasks.c" \
    common_file.o common_file_compress.o common_file_decompress.o -o test_common_file_tasks \
    -L"$tree/lib" -Wl,-rpath,"$tree/lib" -lscotch -lscotcherr $LDFLAGS || exit 2

run () {
  timeout -k 2 5 ./test_common_file_tasks "$@"
  o=$?
  if [ $o -eq 124 ] || [ $o -eq 137 ]; then
    echo "file_tasks_fork.sh: test_common_file_tasks $1 does not end"
    exit 124
  fi
  [ $o -eq 0 ] || exit $o
}

same () {                                         # Compressed file holds the data
  gzip -dc "$1" | cmp -s - "$data" || { echo "file_tasks_fork.sh: $1 does not hold the data"; exit 1; }
}

case "$mode" in
  one-output)
    run copy "$data" out1.gz
    same out1.gz
    ;;
  one-input)
    gzip -c "$data" > in.gz
    run copy in.gz out1.grf
    cmp -s out1.grf "$data" || { echo "file_tasks_fork.sh: out1.grf does not hold the data"; exit 1; }
    ;;
  two-outputs)
    run copy "$data" out1.gz out2.gz
    same out1.gz
    same out2.gz
    ;;
  input-left-early)
    gzip -c "$data" > in.gz
    run early in.gz out1.gz
    ;;
  stdout-pending)
    run stdout "$data" out1.gz out.txt
    same out1.gz
    ;;
  *)
    echo "usage: file_tasks_fork.sh <tree> one-output|one-input|two-outputs|input-left-early|stdout-pending"
    exit 2
    ;;
esac

exit 0
