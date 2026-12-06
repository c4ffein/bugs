# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# arch/mips/sgi-ip22: each test #includes one kernel .c (ip22-gio.c,
# ip22-mc.c, ip22-nvram.c, ip22-eisa.c) through -iquote $(KERNEL).  All
# linux/*.h and generic asm/*.h it reaches are shims (shim/, first on the
# path, everything in shim/kshim.h); the SGI register layouts (asm/sgi/*.h,
# asm/gio_device.h) are the kernel's own, found last via -idirafter so the
# system's <asm/errno.h> etc. still win over the MIPS ones.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare
CPPFLAGS  += -I$(CURDIR)/shim -I$(REPO_ROOT) -iquote $(KERNEL) \
             -idirafter $(KERNEL)/arch/mips/include -D__KERNEL__=0
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c gio_sim.h shim/kshim.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
