# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# rivafb (drivers/video/fbdev/riva): riva_hw.c and nv_driver.c are
# #included from the checkout by riva_harness.h; shim/ stands in for the
# few kernel headers they need.  -fwrapv: the kernel builds with
# -fno-strict-overflow, so signed wrap is not UB there; the properties
# check the arithmetic's results instead.  UBSan aborts (no recover), so
# a division by zero or bad shift is a shrinkable failure.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
RIVA      := $(KERNEL)/drivers/video/fbdev/riva
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -fno-sanitize-recover=undefined -fwrapv \
             -Wno-unused-parameter -Wno-sign-compare -Wno-unused-function
CPPFLAGS  += -I$(CURDIR)/shim -I$(CURDIR) -I$(REPO_ROOT) -I$(RIVA) -D__KERNEL__=0 \
             -DRIVA_KERNEL_PCI_IDS='"$(KERNEL)/include/linux/pci_ids.h"'
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c riva_harness.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; ASAN_OPTIONS=detect_leaks=0 timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
