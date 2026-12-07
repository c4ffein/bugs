#!/bin/sh
# usage: scan.sh prog args... ; prints k|rc|first ERROR|sanitizer summary|frames
FM=$(dirname "$0")/kit/common/failmalloc.so
export ASAN_OPTIONS=verify_asan_link_order=0:detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=0 SCOTCH_PTHREAD_NUMBER=1
total=$(FAIL_COUNT=1 LD_PRELOAD=$FM timeout 60 "$@" 2>&1 | sed -n 's/^FAILMALLOC calls=//p')
echo "total=$total"
for k in $(seq 1 $total); do
  out=$(FAIL_NTH=$k LD_PRELOAD=$FM timeout 60 "$@" 2>&1); rc=$?
  e=$(echo "$out" | grep -m1 "ERROR: [a-zA-Z]*:" | sed 's/.*ERROR: //')
  s=$(echo "$out" | grep -m1 -o "attempting free\|heap-buffer-overflow\|SEGV\|heap-use-after-free\|stack-overflow\|double-free\|LeakSanitizer\|runtime error.*")
  f=$(echo "$out" | grep -o "in _SCOTCH[A-Za-z0-9_]* [^ ]*\|in SCOTCH_[A-Za-z0-9_]* [^ ]*" | sed 's/in //; s#/[^ ]*/##' | head -3 | tr '\n' ';')
  echo "$k|$rc|$e|$s|$f"
done
