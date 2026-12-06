# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# lib/math/cordic.c (Linux v7.4-rc2): each test includes the kernel file
# itself through common.h, so it is compiled with the sanitizers below.
# The two -D macros are the paths common.h and shim/linux/cordic.h include;
# nothing of the kernel is copied here.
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
             -DKERNEL_CORDIC_C='"$(KERNEL)/lib/math/cordic.c"' \
             -DKERNEL_CORDIC_H='"$(KERNEL)/include/linux/cordic.h"'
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
