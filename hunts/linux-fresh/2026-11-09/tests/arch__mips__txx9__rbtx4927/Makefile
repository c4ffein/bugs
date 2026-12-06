# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# arch/mips/txx9/rbtx4927: the tests #include the board's irq.c / setup.c
# straight from the kernel checkout.  shim/ (first) stands in for every
# linux/ header and for asm/io.h (a fake MMIO register file), asm/mipsregs.h,
# the mach <irq.h> and the PCIC header; the real TXx9 headers
# (asm/txx9/{generic,tx4927,tx4938,rbtx4927}.h, txx9irq.h, txx9pio.h,
# reboot.h) come from arch/mips/include, searched AFTER the system headers
# (-idirafter) so glibc never picks up a MIPS asm/ header.  CONFIG_PCI off.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare
CPPFLAGS  += -I$(CURDIR)/shim -I$(REPO_ROOT) -I$(KERNEL) \
             -idirafter $(KERNEL)/arch/mips/include \
             -D__KERNEL__=0 -DCONFIG_IRQ_MIPS_CPU=1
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
