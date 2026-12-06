# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# drivers/usb/renesas_usbhs: pipe.c and fifo.c are #included straight from
# the kernel checkout by usbhs_harness.h; every kernel header they reach is
# a stand-in in shim/ (tools/include is deliberately NOT on the path).
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
KSRC       = $(KERNEL)/drivers/usb/renesas_usbhs
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare
CPPFLAGS  += -I$(CURDIR)/shim -I$(REPO_ROOT) -I$(KSRC) -D__KERNEL__=0 \
             -DUSBHS_PUBLIC_H='"$(KERNEL)/include/linux/usb/renesas_usbhs.h"'
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c usbhs_harness.h $(wildcard shim/*.h shim/*/*.h shim/*/*/*.h)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
