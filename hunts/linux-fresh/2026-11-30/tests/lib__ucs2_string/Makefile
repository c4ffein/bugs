# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# lib/ucs2_string.c (Linux v7.4-rc2) under hegel-c property tests.
#
# Nothing of the kernel is copied here: common.h includes lib/ucs2_string.c
# from the checkout by absolute path (KERNEL_UCS2_STRING_C), and
# shim/linux/ucs2_string.h forwards to include/linux/ucs2_string.h the same
# way (KERNEL_UCS2_STRING_H), so the kernel code is built with the sanitizers.
# <linux/types.h> and <linux/stddef.h> come from the kernel's tools/include;
# shim/linux/module.h stands in for <linux/module.h>.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
# The kernel's dialect (gnu11, no strict aliasing, wrapping signed overflow)
# plus ASan and UBSan; UB ends the run.  No alignment check: x86 code.
CFLAGS    ?= -std=gnu11 -O1 -g -fno-omit-frame-pointer -fno-strict-aliasing -fwrapv \
             -fsanitize=address,undefined -fno-sanitize=alignment \
             -fno-sanitize-recover=undefined \
             -Wall -Wno-unused-parameter -Wno-unused-function -Wno-sign-compare
CPPFLAGS  += -I$(CURDIR)/shim -I$(CURDIR) -I$(REPO_ROOT) -I$(KERNEL)/tools/include
CPPFLAGS  += -DKERNEL_UCS2_STRING_C='"$(KERNEL)/lib/ucs2_string.c"' \
             -DKERNEL_UCS2_STRING_H='"$(KERNEL)/include/linux/ucs2_string.h"'
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c $(wildcard shim/*.h shim/*/*.h *.h)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
