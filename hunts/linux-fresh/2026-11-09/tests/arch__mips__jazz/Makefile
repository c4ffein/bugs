# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# arch/mips/jazz: jazzdma.c is #included by jazz_harness.h; shim/ comes first
# on the include path and stands in for every kernel header it uses except
# asm/jazzdma.h, which shim/asm/jazzdma.h pulls from the checkout via -I$(KERNEL).
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare
CPPFLAGS  += -I$(CURDIR)/shim -I$(REPO_ROOT) -I$(KERNEL) -D__KERNEL__=0
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))
DEPS       = $(CURDIR)/jazz_harness.h $(wildcard $(CURDIR)/shim/*.h $(CURDIR)/shim/*/*.h)

all: $(TESTS)
%: %.c $(DEPS)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $@.c $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
