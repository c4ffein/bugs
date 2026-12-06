# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# lib/string.c of Linux v7.4-rc2, compiled straight from the checkout: every
# test includes the kernel file through common.h, which renames what it
# defines to k_<name> so libc and the ASan interceptors keep their own
# strlen / memcpy / ...  The KSRC_* macros are the kernel files that are
# included by path (the real include/ tree is not on the include path).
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
# lib/string.c is built with __NO_FORTIFY in the kernel; keep a distribution's
# default _FORTIFY_SOURCE from wrapping the libc functions the models use.
CPPFLAGS  += -U_FORTIFY_SOURCE
CPPFLAGS  += -DKSRC_STRING_C='"$(KERNEL)/lib/string.c"' \
             -DKSRC_CTYPE_C='"$(KERNEL)/lib/ctype.c"' \
             -DKSRC_WORDPART_H='"$(KERNEL)/include/linux/wordpart.h"' \
             -DKSRC_WAAT_GENERIC_H='"$(KERNEL)/include/asm-generic/word-at-a-time.h"' \
             -DKSRC_WAAT_X86_H='"$(KERNEL)/arch/x86/include/asm/word-at-a-time.h"'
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
