# SPDX-License-Identifier: MIT
# Copyright (c) 2026 c4ffein
# Part of hegel-c — see hegel/LICENSE for terms.
#
# tools/accounting (delaytop, getdelays, procacct): each test #includes
# one tool's .c from the checkout after acct_fake.h has replaced the
# netlink socket calls, fopen/access, printf and exit with in-memory
# fakes.  <linux/taskstats.h> comes from the checkout (shim/ forwards to
# it), everything else from the system headers.
REPO_ROOT ?= $(abspath ../../..)
KERNEL    ?= $(REPO_ROOT)/inspiration/targets/linux-fresh@v7.4-rc2
ACCT      := $(KERNEL)/tools/accounting
CC        ?= gcc
CFLAGS    ?= -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
             -fno-sanitize-recover=undefined \
             -Wno-unused-parameter -Wno-sign-compare -Wno-unused-function
CPPFLAGS  += -I$(CURDIR)/shim -I$(CURDIR) -I$(REPO_ROOT) -I$(ACCT) -D_GNU_SOURCE \
             -DACCT_KERNEL_TASKSTATS_H='"$(KERNEL)/include/uapi/linux/taskstats.h"'
LDLIBS     = $(REPO_ROOT)/build/libhegel_c.a -lpthread -lm -ldl
TESTS      = $(basename $(wildcard test_*.c))

all: $(TESTS)
%: %.c acct_fake.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDLIBS)
test: $(TESTS)
	@cd $(REPO_ROOT) && for t in $(TESTS); do \
	  echo "=== $$t"; ulimit -c 0; ASAN_OPTIONS=detect_leaks=0 timeout 600 $(CURDIR)/$$t; \
	  echo "exit $$?"; done
clean:
	rm -f $(TESTS)
.PHONY: all test clean
