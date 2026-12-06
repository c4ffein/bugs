# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# drivers/fwctl/main.c, #included from the checkout by h24_fwctl.h on top of
# the shim/ stand-ins.  The kernel's own include/ and root come AFTER the
# system headers (-idirafter): <linux/fwctl.h> and <uapi/fwctl/fwctl.h> are
# the real ones, <linux/types.h> / <linux/ioctl.h> the system uapi ones, and
# every other kernel header main.c needs is a shim (shim/ comes first).
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -Wno-unused-parameter -Wno-sign-compare -Wno-unused-function -Wno-format
CPPFLAGS  += -I$(CURDIR)/shim -I$(REPO_ROOT) -idirafter $(KERNEL) -idirafter $(KERNEL)/include \
             -D_GNU_SOURCE
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c h24_fwctl.h shim/h24_kshim.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; timeout 600 $(CURDIR)/$$t; echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
