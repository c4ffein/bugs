# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# arch/loongarch/mm, built for x86 userspace: each test #includes one
# kernel .c (cache.c, extable.c, mmap.c) from the checkout.  shim/ comes
# first and replaces every generic header those files include (all empty;
# definitions in shim/kbase.h + shim/prelude_*.h); the real loongarch
# asm/loongarch.h, asm/cpu-info.h, asm/pgtable-bits.h, asm/ptrace.h,
# asm/extable.h, asm/asm-extable.h are found next.  No tools/include.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare
CPPFLAGS  += -I$(CURDIR)/shim -I$(CURDIR) -I$(REPO_ROOT) \
             -I$(KERNEL)/arch/loongarch/include -I$(KERNEL) -D__KERNEL__=0
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
