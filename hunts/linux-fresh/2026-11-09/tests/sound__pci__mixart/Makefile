# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# sound/pci/mixart: the kernel .c files are #included straight from the tree
# (found through -I$(KERNEL)/sound/pci/mixart) against shim/kshim.h, which
# every shim/linux/*.h and shim/sound/*.h stand-in includes.  No tools/include.
# -fno-sanitize-recover: a UBSan report must fail the case.  alignment and
# signed-overflow checks are off as in the kernel's own UBSAN defaults
# (-fno-strict-overflow kernel build; packed structs on x86).
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -fno-sanitize-recover=all -fno-sanitize=alignment,signed-integer-overflow \
             -fwrapv -fno-strict-aliasing \
             -Wno-unused-parameter -Wno-sign-compare -Wno-unused-variable \
             -Wno-unused-but-set-variable -Wno-unused-function -Wno-pointer-arith
CPPFLAGS  += -I$(CURDIR)/shim -I$(REPO_ROOT) -D__KERNEL__=0 \
             -I$(CURDIR) -I$(KERNEL)/sound/pci/mixart
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
$(TESTS): core_sim.h shim/kshim.h
%: %.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
