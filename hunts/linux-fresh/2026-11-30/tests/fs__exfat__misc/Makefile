# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# fs/exfat/misc.c (Linux v7.4-rc2): each test includes the kernel file itself
# through common.h, so it is compiled with the sanitizers below.
#   -I$(KERNEL)/fs/exfat      "misc.c" (which finds exfat_raw.h / exfat_fs.h
#                             next to itself)
#   -I$(KERNEL)/kernel/time   "timeconv.c" (time64_to_tm)
#   gen/mktime64.inc          mktime64(), cut out of kernel/time/time.c at
#                             build time; a build artifact, never committed
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
# The kernel's dialect (gnu11, no strict aliasing, wrapping signed overflow)
# plus ASan and UBSan; UB ends the run.  No alignment check: x86 code.
CFLAGS    ?= -std=gnu11 -O1 -g -fno-omit-frame-pointer -fno-strict-aliasing -fwrapv \
             -fsanitize=address,undefined -fno-sanitize=alignment \
             -fno-sanitize-recover=undefined \
             -Wall -Wno-unused-parameter -Wno-unused-function -Wno-sign-compare
CPPFLAGS  += -I$(CURDIR)/shim -I$(CURDIR) -I$(REPO_ROOT) -I$(KERNEL)/tools/include \
             -I$(KERNEL)/fs/exfat -I$(KERNEL)/kernel/time
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))
GEN        = gen/mktime64.inc

all: $(TESTS)

# mktime64() only: from its definition line to the first closing brace in
# column 0.  The grep makes a silent mis-cut a build error.
$(GEN): $(KERNEL)/kernel/time/time.c
	mkdir -p gen
	sed -n '/^time64_t mktime64(/,/^}/p' $< > $@.tmp
	grep -q '^time64_t mktime64(' $@.tmp
	grep -q '^}' $@.tmp
	mv $@.tmp $@

%: %.c $(GEN) $(wildcard shim/*.h shim/*/*.h shim/*/*/*.h *.h)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
	rm -rf gen
.PHONY: all test clean
